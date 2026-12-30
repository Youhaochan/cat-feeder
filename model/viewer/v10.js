'use strict';

const byId = id => document.getElementById(id);
const data = JSON.parse(byId('geometry').textContent);
const buttons = [...document.querySelectorAll('[data-view]')];
const spin = byId('spin');
const hints = {
  full: '拖拽旋转 · 滚轮缩放 · 点击查看零件名',
  drive: '原电机通过联轴器直连主轴，上下拨轮同步转动',
  bowl: '拖动滑块查看双挂耳如何脱开，拖模型可查看挂轨侧面',
  explode: '点击查看零件名 · 滚轮缩放 · 按住 Shift 拖动平移',
  wash: '桶先旋开再上提，上下拨轮和内胆从顶部取出，滑道向前抽出',
};
const coverParts = new Set(['shell', 'hopper', 'lid', 'hopper_latch', 'knob', 'knob_screw']);
let mode = 'full';
let selected = '';
let degrees = 0;
let frame = null;
let previous = null;
let model;

function visible(mesh) {
  if (mesh.variant && mesh.variant !== byId('variant').value) return false;
  if (mode === 'bowl') return ['shell', 'chute', 'bowl'].includes(mesh.name);
  if (mode === 'drive') return !coverParts.has(mesh.name);
  if (mode === 'wash') return mesh.name === 'shell' || mesh.wash.some(Boolean);
  return true;
}

function reset() {
  if (mode === 'bowl') {
    model?.reset(data.meshes.filter(mesh => mesh.name === 'bowl'), [.32, .18], 1.5);
    return;
  }
  if (mode === 'explode') {
    model?.reset(data.meshes.filter(visible), [Math.PI / 9, Math.PI / 9], 1.05);
    return;
  }
  const view = mode === 'drive' ? [.98, .68] : [.90, .45];
  model?.reset(data.meshes.filter(visible), view, 1.17);
}

function stop() {
  if (frame !== null) cancelAnimationFrame(frame);
  frame = previous = null;
  spin.setAttribute('aria-pressed', 'false');
  spin.textContent = '转动拨轮';
}

function animate(now) {
  if (previous !== null) degrees = (degrees + Math.min(now - previous, 100) * .045) % 360;
  previous = now;
  model.draw();
  frame = requestAnimationFrame(animate);
}

function setMode(view) {
  stop();
  mode = view;
  byId('explosion').hidden = mode !== 'explode';
  byId('release').hidden = mode !== 'bowl';
  byId('travel').value = 0;
  degrees = 0;
  selected = '';
  for (const button of buttons) button.setAttribute('aria-pressed', String(mode === button.dataset.view));
  spin.disabled = mode !== 'drive';
  byId('notice').textContent = hints[mode];
  reset();
}

function showUnavailable(error) {
  console.error(error);
  byId('fallback').hidden = false;
  byId('notice').textContent = '3D 预览加载失败。下方可打开剖视图和分解图。';
}

async function loadModel(software = false) {
  let canvas = byId('model');
  if (software) {
    // A canvas that has held a WebGL context cannot also hold a 2D context.
    const replacement = canvas.cloneNode();
    canvas.replaceWith(replacement);
    canvas = replacement;
  }
  model = await createAssemblyCanvas(canvas, data.meshes, data.binary, {
    visible, reset, angle: () => degrees,
    displacement(mesh) {
      if (mode === 'explode') {
        const fraction = byId('progress').valueAsNumber / 100;
        return mesh.explode.map(value => value * fraction);
      }
      if (mode === 'bowl' && mesh.name === 'bowl') {
        const travel = Number(byId('travel').value);
        return [Math.max(0, travel - 30) * .65, 0, Math.min(1, travel / 30) * data.bowlLift];
      }
      return mode === 'wash' ? mesh.wash : [0, 0, 0];
    },
    color: mesh => mesh.name === selected ? [.83, .54, .19] : mesh.color,
    select(name) {
      selected = name;
      byId('notice').textContent = data.meshes.find(mesh => mesh.name === name)?.label || hints[mode];
      model.draw();
    },
    lost() {
      stop();
      for (const button of [...buttons, spin, byId('reset')]) button.disabled = true;
      loadModel(true).catch(showUnavailable);
    },
  }, software ? createAssemblyCanvas2D : undefined);
  setMode(mode);
  for (const button of buttons) button.disabled = false;
  byId('reset').disabled = false;
  byId('fallback').hidden = true;
}

async function start() {
  byId('progress').addEventListener('input', event => {
    byId('readout').textContent = event.target.value + '%';
    model?.draw();
  });
  byId('travel').addEventListener('input', () => model?.draw());
  byId('variant').addEventListener('change', () => setMode(['wash', 'explode'].includes(mode) ? mode : 'drive'));
  for (const button of buttons) button.addEventListener('click', () => setMode(button.dataset.view));
  byId('reset').addEventListener('click', reset);
  spin.addEventListener('click', () => {
    if (frame !== null) {
      stop();
      return;
    }
    spin.setAttribute('aria-pressed', 'true');
    spin.textContent = '暂停拨轮';
    frame = requestAnimationFrame(animate);
  });
  try {
    await loadModel();
  } catch (error) {
    console.warn(error);
    await loadModel(true);
  }
}

start().catch(showUnavailable);
