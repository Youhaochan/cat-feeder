'use strict';

function createAssemblyCanvas2D(canvas, meshes, geometry) {
  const context = canvas.getContext('2d');
  if (!context) throw new Error('Canvas 2D unavailable');
  const bytes = new DataView(geometry);
  const packed = meshes.map(mesh => {
    const vertexBytes = mesh.vertices * 10;
    const indexOffset = mesh.offset + vertexBytes;
    const indices = mesh.indexSize === 2 ? new Uint16Array(geometry, indexOffset, mesh.count) :
      Uint32Array.from({length: mesh.count}, (_, index) => bytes.getUint32(indexOffset + index * 4, true));
    return {
      positions: new Int16Array(geometry, mesh.offset, vertexBytes / 2),
      normals: new Int8Array(geometry, mesh.offset, vertexBytes),
      indices,
      projected: new Float64Array(mesh.vertices * 4),
    };
  });
  let image, depth, picked;

  function draw({width, height, axes: {right, up, eye}, target, scale}, view, pick) {
    if (pick) return;
    if (!image || image.width !== width || image.height !== height) {
      image = context.createImageData(width, height);
      depth = new Float32Array(width * height);
      picked = new Uint16Array(width * height);
    }
    const pixels = image.data;
    pixels.fill(0);
    depth.fill(-Infinity);
    picked.fill(0);
    const unit = height / (2 * scale);
    const light = eye.map((value, axis) => value * .64 + up[axis] * .7 - right[axis] * .48);
    const lightScale = .45 / (127 * Math.hypot(...light));

    for (const [index, mesh] of meshes.entries()) {
      if (!view.visible(mesh)) continue;
      const {positions, normals, indices, projected} = packed[index];
      const [dx, dy, dz] = view.displacement(mesh);
      const [cx, cy] = mesh.center;
      const phase = view.angle() * mesh.ratio * Math.PI / 180;
      const c = Math.cos(phase), s = Math.sin(phase);
      const lx = c * light[0] + s * light[1], ly = -s * light[0] + c * light[1];
      const xOffset = cx + dx - target[0], yOffset = cy + dy - target[1], zOffset = dz - target[2];
      for (let vertex = 0; vertex < mesh.vertices; vertex++) {
        const source = vertex * 5, dest = vertex * 4, normal = vertex * 10 + 6;
        const x = positions[source] * .01 - cx;
        const y = positions[source + 1] * .01 - cy;
        const z = positions[source + 2] * .01 + zOffset;
        const rx = c * x - s * y + xOffset, ry = s * x + c * y + yOffset;
        projected[dest] = width / 2 + unit * (rx * right[0] + ry * right[1]);
        projected[dest + 1] = height / 2 - unit * (rx * up[0] + ry * up[1] + z * up[2]);
        projected[dest + 2] = rx * eye[0] + ry * eye[1] + z * eye[2];
        projected[dest + 3] = .55 + lightScale * Math.max(0,
          normals[normal] * lx + normals[normal + 1] * ly + normals[normal + 2] * light[2]);
      }

      const [red, green, blue] = view.color(mesh).map(channel => channel * 255);
      for (let triangle = 0; triangle < indices.length; triangle += 3) {
        const a = indices[triangle] * 4, b = indices[triangle + 1] * 4, c = indices[triangle + 2] * 4;
        const ax = projected[a], ay = projected[a + 1];
        const bx = projected[b], by = projected[b + 1];
        const cx = projected[c], cy = projected[c + 1];
        const area = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
        if (Math.abs(area) < 1e-8) continue;
        const left = Math.max(0, Math.ceil(Math.min(ax, bx, cx) - .5));
        const right = Math.min(width - 1, Math.floor(Math.max(ax, bx, cx) - .5));
        const top = Math.max(0, Math.ceil(Math.min(ay, by, cy) - .5));
        const bottom = Math.min(height - 1, Math.floor(Math.max(ay, by, cy) - .5));
        if (left > right || top > bottom) continue;
        // Interpolate depth and lighting with the barycentric weights at each pixel center.
        const aStep = (by - cy) / area, bStep = (cy - ay) / area;
        const aRow = (cx - bx) / area, bRow = (ax - cx) / area;
        for (let y = top; y <= bottom; y++) {
          let wa = aStep * (left + .5 - cx) + aRow * (y + .5 - cy);
          let wb = bStep * (left + .5 - cx) + bRow * (y + .5 - cy);
          for (let x = left; x <= right; x++, wa += aStep, wb += bStep) {
            const wc = 1 - wa - wb;
            if (wa < -1e-9 || wb < -1e-9 || wc < -1e-9) continue;
            const z = wa * projected[a + 2] + wb * projected[b + 2] + wc * projected[c + 2];
            const pixel = y * width + x;
            if (z <= depth[pixel]) continue;
            depth[pixel] = z;
            picked[pixel] = index + 1;
            const shade = wa * projected[a + 3] + wb * projected[b + 3] + wc * projected[c + 3];
            const color = pixel * 4;
            pixels[color] = red * shade;
            pixels[color + 1] = green * shade;
            pixels[color + 2] = blue * shade;
            pixels[color + 3] = 255;
          }
        }
      }
    }
    context.putImageData(image, 0, 0);
  }

  return {
    maxPixelRatio: 1,
    draw,
    pick(x, y) { return meshes[picked?.[y * canvas.width + x] - 1]; },
  };
}
