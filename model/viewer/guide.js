'use strict';

const byId = id => document.getElementById(id);
const data = JSON.parse(byId('payload').textContent);
const {meshes, steps, screws, bom} = data;
const titles = {explode: '整机爆炸图', step: '分步装配', full: '完整装配',
  motion: data.motionTitle ?? '上下翼片转动'};
const hiddenParts = new Set();
const lifts = {};
let mode = 'explode';
let step = 1;
let progress = 100;
let angle = 0;
let selected = '';
let animation = 0;
let sliderFrame = 0;
let model;

function visible(mesh) {
  if (hiddenParts.has(mesh.name)) return false;
  if (mode === 'motion') return mesh.motion;
  const group = mesh.layout[0];
  return mode !== 'step' || group === step || (group < step && byId('context').checked);
}

function displacement(mesh) {
  const [group, local, full] = mesh.layout;
  if (mode === 'motion' && lifts[mesh.name]) return [0, 0, lifts[mesh.name]];
  if (mode === 'explode') return full.map(value => value * progress / 100);
  if (mode === 'step' && group === step) {
    const fraction = 1 - progress / 100;
    return local.map(value => value * fraction);
  }
  return [0, 0, 0];
}

function color(mesh) {
  if (mesh.name === selected) return [.19, .51, 1];
  if (mode === 'step' && mesh.layout[0] < step) return mesh.color.map(value => .47 * value + .49);
  return mesh.color;
}

function selectPart(name) {
  const mesh = meshes.find(item => item.name === name && visible(item));
  selected = mesh?.name || '';
  byId('parts').value = selected;
  byId('focus').disabled = !mesh || !model;
  byId('hide-part').disabled = !mesh || !model;
  model?.draw();
}

function refreshParts() {
  const options = meshes.filter(visible).sort((a, b) => a.layout[0] - b.layout[0]);
  byId('parts').replaceChildren(new Option('选择可见零件', ''),
    ...options.map(mesh => new Option(mesh.label, mesh.name)));
  selectPart(selected);
}

function refreshHiddenParts() {
  const hidden = meshes.filter(mesh => hiddenParts.has(mesh.name));
  byId('hidden-parts').replaceChildren(...hidden.map(mesh => new Option(mesh.label, mesh.name)));
  byId('hidden-row').hidden = hidden.length === 0;
  refreshParts();
}

function resetCamera() {
  const items = meshes.filter(mesh => visible(mesh) && (mode !== 'step' || mesh.layout[0] === step));
  const orientation = mode === 'motion' ? (data.motionCamera ?? [.4, 1.1])
    : mode === 'explode' ? (data.explodeCamera ?? [.56, .22]) : [.56, .44];
  model?.reset(items, orientation, 1.14);
}

function sync() {
  byId('view-label').textContent = mode === 'step' ? `${step}. ${steps[step - 1][0]}` : titles[mode];
  byId('progress').value = mode === 'motion' ? angle : progress;
  syncReadout();
  syncPlay();
  model?.draw();
}

function syncReadout() {
  byId('readout').textContent = mode === 'motion' ? `${Math.round(angle)}°` : `${Math.round(progress)}%`;
}

function syncPlay() {
  byId('play').textContent = animation ? '暂停' : mode === 'motion' ? '播放一圈' : mode === 'step' ? '播放本步' : '播放装配';
}

function stop() {
  if (animation) cancelAnimationFrame(animation);
  animation = 0;
  syncPlay();
}

function showInstruction() {
  for (const button of byId('steps').children) {
    if (Number(button.dataset.step) === step) button.setAttribute('aria-current', 'step');
    else button.removeAttribute('aria-current');
  }
  const [title, directions, note] = steps[step - 1];
  const hardware = screws.filter(([group]) => group === step);
  byId('guide-detail').innerHTML = `
    <h3>${step}. ${title}</h3><ol>${directions.map(text => `<li>${text}</li>`).join('')}</ol>
    <p class="open-note">${note}</p>
    <p class="open-note">${hardware.map(([, part, size, qty]) => `${part} ${size} ×${qty}`).join(' · ')}</p>`;
}

function setMode(next, number = step) {
  stop();
  mode = next;
  step = number;
  angle = 0;
  progress = mode === 'step' ? 0 : 100;
  selected = '';
  const isMotion = mode === 'motion';
  for (const button of document.querySelectorAll('[data-mode]'))
    button.setAttribute('aria-pressed', String(button.dataset.mode === mode));
  byId('range-row').hidden = mode === 'full';
  byId('lift-controls').hidden = !isMotion || !data.floatTravel;
  byId('play').hidden = mode === 'full';
  byId('context-row').hidden = mode !== 'step';
  byId('range-label').textContent = isMotion ? '主轴角度' : mode === 'step' ? '装配进度' : '爆炸间距';
  byId('progress').max = isMotion ? 360 : 100;
  showInstruction();
  refreshParts();
  resetCamera();
  sync();
}

function play() {
  if (!model) return;
  if (animation) return stop();
  if (mode === 'step' && progress === 100) progress = 0;
  if (mode === 'explode' && progress === 0) progress = 100;
  const start = performance.now();
  const initial = mode === 'motion' ? angle : progress;
  const duration = mode === 'motion' ? 6500 : 4300;
  function frame(now) {
    const t = Math.min(1, (now - start) / duration);
    if (mode === 'motion') angle = (initial + t * 360) % 360;
    else progress = mode === 'step' ? initial + (100 - initial) * t : initial * (1 - t);
    animation = t < 1 ? requestAnimationFrame(frame) : 0;
    sync();
    if (t === 1 && mode !== 'motion') resetCamera();
  }
  animation = requestAnimationFrame(frame);
  sync();
}

function showBom(group) {
  for (const button of document.querySelectorAll('[data-bom]'))
    button.setAttribute('aria-pressed', String(button.dataset.bom === group));
  const table = byId('bom-table');
  table.replaceChildren();
  const header = table.createTHead().insertRow();
  for (const label of ['物料', '规格', '数量', '位置或文件']) {
    const cell = document.createElement('th');
    cell.scope = 'col';
    cell.textContent = label;
    header.append(cell);
  }
  const body = table.createTBody();
  for (const [category, name, size, quantity, unit, reference] of bom) {
    if (category !== group) continue;
    const row = body.insertRow();
    for (const content of [name, size, `${quantity} ${unit}`]) row.insertCell().textContent = content;
    const cell = row.insertCell();
    if (reference.endsWith('.stl')) {
      const link = document.createElement('a');
      link.href = reference;
      link.textContent = reference.split('/').at(-1);
      cell.append(link);
    } else cell.textContent = reference;
  }
}

byId('model-summary').textContent = data.summary ?? `共 ${meshes.length} 个装配对象，含 30 件打印结构、轴承、传动、五金、电子模块及猫碗。`;
document.querySelector('[data-mode="motion"]').textContent = titles.motion;
byId('csv-download').href = `data:text/csv;base64,${data.csv}`;
for (const [group, label, , qty, , file] of bom) {
  if (group !== '重打') continue;
  const link = document.createElement('a');
  link.href = file;
  link.textContent = `${label} ×${qty}`;
  byId('reprint-links').append(link);
}
byId('steps').innerHTML = steps.map(([title], index) =>
  `<button type="button" data-step="${index + 1}"><b>${index + 1}</b><span>${title}</span></button>`).join('');
for (const button of byId('steps').children) button.onclick = () => setMode('step', Number(button.dataset.step));
for (const button of document.querySelectorAll('[data-mode]')) button.onclick = () => setMode(button.dataset.mode);
for (const button of document.querySelectorAll('[data-bom]')) button.onclick = () => showBom(button.dataset.bom);
byId('parts').onchange = event => selectPart(event.target.value);
byId('context').onchange = refreshParts;
byId('focus').onclick = () => model?.focus(meshes.find(mesh => mesh.name === selected));
byId('hide-part').onclick = () => {
  if (!selected) return;
  hiddenParts.add(selected);
  refreshHiddenParts();
};
byId('restore-part').onclick = () => {
  hiddenParts.delete(byId('hidden-parts').value);
  refreshHiddenParts();
};
byId('restore-all').onclick = () => {
  hiddenParts.clear();
  refreshHiddenParts();
};
byId('zoom-in').onclick = () => model?.zoom(.82);
byId('zoom-out').onclick = () => model?.zoom(1.22);
byId('reset').onclick = resetCamera;
byId('play').onclick = play;
byId('progress').oninput = event => {
  const value = event.currentTarget.valueAsNumber;
  if (animation) stop();
  if (mode === 'motion') angle = value;
  else progress = value;
  syncReadout();
  if (sliderFrame) return;
  sliderFrame = requestAnimationFrame(() => {
    sliderFrame = 0;
    model?.draw();
  });
};
for (const control of document.querySelectorAll('[data-lift]')) {
  control.max = data.floatTravel ?? 0;
  control.oninput = () => {
    lifts[control.dataset.lift] = control.valueAsNumber;
    document.querySelector(`output[for="${control.id}"]`).textContent = control.valueAsNumber.toFixed(1) + ' mm';
    model?.draw();
  };
}

showBom('重打');
setMode(data.initialMode ?? 'explode');
async function loadGuide(software = false) {
  let canvas = byId('model');
  if (software) {
    const replacement = canvas.cloneNode();
    canvas.replaceWith(replacement);
    canvas = replacement;
  }
  const viewer = await createAssemblyCanvas(canvas, meshes, data.binary, {
    visible, displacement, color, select: selectPart, reset: resetCamera, angle: () => angle,
    lost: () => {
      stop();
      loadGuide(true).catch(showFallback);
    },
  }, software ? createAssemblyCanvas2D : undefined);
  model = viewer;
  byId('fallback').hidden = true;
  resetCamera();
  document.documentElement.dataset.viewerReady = 'true';
  window.V10_ASSEMBLY = {
    get state() { return {mode, step, progress, angle, selected, hidden: [...hiddenParts],
      visible: meshes.filter(visible).length, lifts: {...lifts}}; },
    glError: viewer.glError,
  };
}

loadGuide().catch(() => loadGuide(true)).catch(showFallback);

function showFallback() {
  stop();
  byId('fallback').hidden = false;
  byId('fallback-status').textContent = '3D 无法显示。可使用整机爆炸图、安装步骤和清单。';
  byId('lift-controls').hidden = true;
  for (const id of ['progress', 'play', 'zoom-in', 'zoom-out', 'reset', 'parts', 'focus',
    'hide-part', 'hidden-parts', 'restore-part', 'restore-all']) byId(id).disabled = true;
}
