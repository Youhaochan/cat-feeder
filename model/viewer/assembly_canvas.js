'use strict';

function base64Bytes(value) {
  const text = atob(value);
  return Uint8Array.from(text, char => char.charCodeAt(0));
}

function createAssemblyWebGL(canvas, meshes, geometry) {
  const gl = canvas.getContext('webgl2', {antialias: true, preserveDrawingBuffer: true});
  if (!gl) throw new Error('WebGL 2 unavailable');
  const vertexSource = `#version 300 es
    in vec3 position, normal;
    uniform vec3 center, offset, right, up, eye;
    uniform vec2 axis, clip;
    uniform float phase;
    out vec3 faceNormal;
    void main() {
      float c = cos(phase), s = sin(phase);
      mat2 spin = mat2(c, s, -s, c);
      vec3 point = position * .01;
      point.xy = spin * (point.xy - axis) + axis;
      faceNormal = vec3(spin * normal.xy, normal.z);
      point += offset - center;
      gl_Position = vec4(dot(point, right) / clip.x, dot(point, up) / clip.y, -dot(point, eye) / 3000., 1.);
    }`;
  const fragmentSource = `#version 300 es
    precision highp float;
    in vec3 faceNormal;
    uniform vec3 surface, right, up, eye;
    uniform bool flatColor;
    out vec4 pixel;
    void main() {
      vec3 light = normalize(eye * .64 + up * .7 - right * .48);
      float shade = .55 + .45 * max(0., dot(normalize(faceNormal), light));
      pixel = vec4(flatColor ? surface : surface * shade, 1.);
    }`;
  function shader(type, source) {
    const object = gl.createShader(type);
    gl.shaderSource(object, source);
    gl.compileShader(object);
    if (!gl.getShaderParameter(object, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(object));
    return object;
  }
  const program = gl.createProgram();
  gl.attachShader(program, shader(gl.VERTEX_SHADER, vertexSource));
  gl.attachShader(program, shader(gl.FRAGMENT_SHADER, fragmentSource));
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));
  gl.useProgram(program);
  const uniforms = Object.fromEntries(['center', 'offset', 'right', 'up', 'eye', 'axis', 'clip', 'phase', 'surface', 'flatColor']
    .map(name => [name, gl.getUniformLocation(program, name)]));
  const position = gl.getAttribLocation(program, 'position');
  const normal = gl.getAttribLocation(program, 'normal');
  gl.enable(gl.DEPTH_TEST);
  const arrays = meshes.map(mesh => {
    const vao = gl.createVertexArray();
    gl.bindVertexArray(vao);
    const positions = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, positions);
    gl.bufferData(gl.ARRAY_BUFFER, new Uint8Array(geometry, mesh.offset, mesh.vertices * 10), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(position);
    gl.vertexAttribPointer(position, 3, gl.SHORT, false, 10, 0);
    gl.enableVertexAttribArray(normal);
    gl.vertexAttribPointer(normal, 3, gl.BYTE, true, 10, 6);
    const indices = gl.createBuffer();
    gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, indices);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, new Uint8Array(geometry, mesh.offset + mesh.vertices * 10, mesh.count * mesh.indexSize), gl.STATIC_DRAW);
    return vao;
  });
  gl.bindVertexArray(null);
  function draw({width, height, axes, target, scale}, view, pick) {
    gl.viewport(0, 0, width, height);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    for (const [key, vector] of Object.entries(axes)) gl.uniform3fv(uniforms[key], vector);
    gl.uniform3fv(uniforms.center, target);
    gl.uniform2f(uniforms.clip, scale * width / height, scale);
    gl.uniform1i(uniforms.flatColor, Number(pick));
    for (const [index, mesh] of meshes.entries()) {
      if (!view.visible(mesh)) continue;
      // Use two spaced channels so all of the hardware can be selected too.
      const id = index + 1;
      gl.uniform3fv(uniforms.surface, pick ? [(id % 50) * 5 / 255, 1, Math.floor(id / 50) * 5 / 255] : view.color(mesh));
      gl.uniform3fv(uniforms.offset, view.displacement(mesh));
      gl.uniform2fv(uniforms.axis, mesh.center);
      gl.uniform1f(uniforms.phase, view.angle() * mesh.ratio * Math.PI / 180);
      gl.bindVertexArray(arrays[index]);
      gl.drawElements(gl.TRIANGLES, mesh.count, mesh.indexSize === 2 ? gl.UNSIGNED_SHORT : gl.UNSIGNED_INT, 0);
    }
  }
  return {
    draw,
    pick(x, y) {
      const rgba = new Uint8Array(4);
      gl.readPixels(x, canvas.height - 1 - y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, rgba);
      return rgba[1] === 255 && rgba[0] % 5 === 0 && rgba[2] % 5 === 0
        ? meshes[rgba[2] / 5 * 50 + rgba[0] / 5 - 1] : null;
    },
    glError() { return gl.getError(); },
  };
}

async function createAssemblyCanvas(canvas, meshes, binary, view, createRenderer = createAssemblyWebGL) {
  const binaryStream = new Blob([base64Bytes(binary)]).stream().pipeThrough(new DecompressionStream('gzip'));
  const geometry = await new Response(binaryStream).arrayBuffer();
  const renderer = createRenderer(canvas, meshes, geometry);
  let yaw = .67;
  let elevation = .36;
  let scale = 380;
  let target = [35, 0, 220];
  function cameraAxes() {
    const cy = Math.cos(yaw), sy = Math.sin(yaw);
    const ce = Math.cos(elevation), se = Math.sin(elevation);
    return {right: [cy, sy, 0], up: [-sy * se, cy * se, ce], eye: [sy * ce, -cy * ce, se]};
  }
  const dot = (point, vector) => point.reduce((sum, value, index) => sum + value * vector[index], 0);
  function meshBounds(mesh) {
    const [x0, y0, z0, x1, y1, z1] = mesh.bounds;
    const [dx, dy, dz] = view.displacement(mesh);
    const [cx, cy] = mesh.center;
    const phase = view.angle() * mesh.ratio * Math.PI / 180;
    const c = Math.cos(phase), s = Math.sin(phase);
    return [x0, x1].flatMap(x => [y0, y1].flatMap(y => [z0, z1].map(z =>
      [cx + c * (x - cx) - s * (y - cy) + dx, cy + s * (x - cx) + c * (y - cy) + dy, z + dz])));
  }
  function fit(items, padding) {
    const points = items.flatMap(meshBounds);
    if (!points.length) return;
    const axes = cameraAxes();
    const projected = Object.values(axes).map(vector => points.map(point => dot(point, vector)));
    const bounds = projected.map(points => [Math.min(...points), Math.max(...points)]);
    const mids = bounds.map(([min, max]) => (min + max) / 2);
    target = [0, 0, 0].map((_, index) => dot(Object.values(axes).map(vector => vector[index]), mids));
    const aspect = canvas.clientWidth / Math.max(1, canvas.clientHeight);
    scale = Math.max(9, padding * Math.max((bounds[0][1] - bounds[0][0]) / (2 * aspect), (bounds[1][1] - bounds[1][0]) / 2));
    draw();
  }
  function draw(pick = false) {
    if (!canvas.clientWidth || !canvas.clientHeight) return;
    const pixelRatio = Math.min(window.devicePixelRatio || 1, renderer.maxPixelRatio ?? 2);
    const width = Math.round(canvas.clientWidth * pixelRatio), height = Math.round(canvas.clientHeight * pixelRatio);
    if (canvas.width !== width || canvas.height !== height) {
      canvas.width = width;
      canvas.height = height;
    }
    renderer.draw({width, height, axes: cameraAxes(), target, scale}, view, pick);
  }
  function zoom(factor) {
    scale = Math.max(5, Math.min(1600, scale * factor));
    draw();
  }

  const pointers = new Map();
  let dragged = false;
  function pan(dx, dy) {
    const {right, up} = cameraAxes();
    const unit = 2 * scale / canvas.clientHeight;
    target = target.map((value, index) => value + unit * (-dx * right[index] + dy * up[index]));
  }
  function rotate(dx, dy) {
    yaw -= dx * .008;
    elevation = Math.max(-1.53, Math.min(1.55, elevation + dy * .008));
  }
  canvas.addEventListener('pointerdown', event => {
    if (pointers.size === 0) dragged = false;
    pointers.set(event.pointerId, {x: event.clientX, y: event.clientY, button: event.button});
    canvas.setPointerCapture(event.pointerId);
    if (pointers.size > 1) dragged = true;
  });
  canvas.addEventListener('pointermove', event => {
    const before = pointers.get(event.pointerId);
    if (!before) return;
    const x = event.clientX, y = event.clientY;
    const dx = x - before.x, dy = y - before.y;
    if (Math.abs(dx) + Math.abs(dy) > 1) dragged = true;
    const other = [...pointers.entries()].find(([id]) => id !== event.pointerId)?.[1];
    if (other) {
      const d0 = Math.hypot(before.x - other.x, before.y - other.y);
      const d1 = Math.hypot(x - other.x, y - other.y);
      pan(dx / 2, dy / 2);
      if (d0 > 0 && d1 > 0) zoom(d0 / d1);
    } else if (before.button !== 0 || event.shiftKey) pan(dx, dy);
    else rotate(dx, dy);
    pointers.set(event.pointerId, {...before, x, y});
    draw();
  });
  canvas.addEventListener('pointerup', event => {
    pointers.delete(event.pointerId);
    if (dragged || event.button !== 0 || pointers.size) return;
    const box = canvas.getBoundingClientRect();
    const x = Math.floor((event.clientX - box.left) * canvas.width / box.width);
    const y = Math.floor((event.clientY - box.top) * canvas.height / box.height);
    if (x < 0 || y < 0 || x >= canvas.width || y >= canvas.height) return;
    draw(true);
    view.select(renderer.pick(x, y)?.name || '');
  });
  canvas.addEventListener('pointercancel', event => pointers.delete(event.pointerId));
  canvas.addEventListener('lostpointercapture', event => pointers.delete(event.pointerId));
  canvas.addEventListener('wheel', event => {
    event.preventDefault();
    const units = [1, 18, canvas.clientHeight][event.deltaMode] || 1;
    zoom(Math.exp(event.deltaY * units * .001));
  }, {passive: false});
  canvas.addEventListener('contextmenu', event => event.preventDefault());
  canvas.addEventListener('dblclick', view.reset);
  canvas.addEventListener('keydown', event => {
    const movement = {ArrowLeft: [-16, 0], ArrowRight: [16, 0], ArrowUp: [0, 16], ArrowDown: [0, -16]}[event.key];
    if (movement) {
      if (event.shiftKey) pan(...movement);
      else rotate(...movement);
      draw();
    } else if (event.key === 'Home') view.reset();
    else if (event.key === '+' || event.key === '=') zoom(.82);
    else if (event.key === '-') zoom(1.22);
    else return;
    event.preventDefault();
  });
  let previousAspect = canvas.clientWidth / canvas.clientHeight;
  const observer = new ResizeObserver(() => {
    const aspect = canvas.clientWidth / canvas.clientHeight;
    if (aspect > 0 && previousAspect > 0 && aspect < previousAspect) scale *= previousAspect / aspect;
    previousAspect = aspect;
    draw();
  });
  observer.observe(canvas);
  canvas.addEventListener('webglcontextlost', event => {
    event.preventDefault();
    observer.disconnect();
    view.lost();
  });
  canvas.addEventListener('webglcontextrestored', () => {
    if (canvas.isConnected) location.reload();
  }, {once: true});
  return {
    draw, zoom,
    focus(mesh) { fit([mesh], 1.65); },
    reset(items, orientation, padding) {
      [yaw, elevation] = orientation;
      fit(items, padding);
    },
    get camera() { return {yaw, elevation, scale}; },
    glError() { return renderer.glError?.(); },
  };
}
