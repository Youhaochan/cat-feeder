"""Create orthographic V10 review images without a display server."""

from math import cos, radians, sin

import numpy as np
from PIL import Image


def render(parts, path, color_for, *, azim, elev, size=(1080, 900)):
    azim, elev = radians(azim), radians(elev)
    eye = np.array([cos(azim) * cos(elev), sin(azim) * cos(elev), sin(elev)])
    right = np.array([-sin(azim), cos(azim), 0.])
    up = np.cross(eye, right)
    light = eye + .7 * up - .55 * right
    light /= np.linalg.norm(light)
    projection = np.stack((right, -up, eye), axis=1)
    meshes = []
    for name, shape in parts.items():
        vertices, faces = shape.tessellate(.13, .19)
        vertices = np.asarray([pt.toTuple() for pt in vertices])
        faces = np.asarray(faces)
        triangles = vertices[faces]
        face_normals = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
        normals = np.zeros_like(vertices)
        for corner in range(3):
            np.add.at(normals, faces[:, corner], face_normals)
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
        rgb = np.array(list(bytes.fromhex(color_for(name)[1:])))
        shaded = (.60 + .40 * np.clip(normals @ light, 0, 1))[:, None] * rgb
        meshes.append((vertices @ projection, faces, shaded))

    box_min = np.min([points.min(axis=0) for points, _, _ in meshes], axis=0)[:2]
    box_max = np.max([points.max(axis=0) for points, _, _ in meshes], axis=0)[:2]
    width, height = (value * 2 for value in size)
    scale = .89 * min(np.array([width, height]) / np.maximum(box_max - box_min, 1))
    offset = np.array([width, height]) / 2 - (box_min + box_max) * scale / 2
    image = np.full((height, width, 3), [246, 244, 238], dtype=np.uint8)
    depth = np.full((height, width), -np.inf, dtype=np.float32)
    for points, faces, colors in meshes:
        points[:, :2] = points[:, :2] * scale + offset
        for indices in faces:
            triangle = points[indices]
            x0, y0 = np.maximum(np.floor(triangle.min(axis=0)[:2]).astype(int), 0)
            x1, y1 = np.minimum(np.ceil(triangle.max(axis=0)[:2]).astype(int) + 1, (width, height))
            a, b, c = triangle
            ab, ac = b - a, c - a
            determinant = ab[0] * ac[1] - ab[1] * ac[0]
            if abs(determinant) < 1e-8:
                continue
            rows, cols = np.ogrid[y0:y1, x0:x1]
            x, y = cols + .5 - a[0], rows + .5 - a[1]
            u = (x * ac[1] - y * ac[0]) / determinant
            v = (ab[0] * y - ab[1] * x) / determinant
            z = a[2] + u * ab[2] + v * ac[2]
            screen = depth[y0:y1, x0:x1]
            visible = (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (z > screen)
            if visible.any():
                screen[visible] = z[visible]
                ca, cb, cc = colors[indices]
                image[y0:y1, x0:x1][visible] = ca + u[visible, None] * (cb - ca) + v[visible, None] * (cc - ca)
    Image.fromarray(image).resize(size, Image.Resampling.LANCZOS).save(path)
