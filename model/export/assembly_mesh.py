"""Pack CAD tessellation for the offline assembly renderer."""

import base64
import gzip

import numpy as np


def pack_meshes(parts, labels, motion_for, tolerance):
    meshes = []
    binary = bytearray()
    for name, shape in parts.items():
        vertices, faces = shape.tessellate(*tolerance)
        points = np.array([(vertex.x, vertex.y, vertex.z) for vertex in vertices])
        faces = np.asarray(faces)
        triangles = points[faces]
        normal = np.cross(triangles[:, 1] - triangles[:, 0], triangles[:, 2] - triangles[:, 0])
        vertex_normal = np.zeros_like(points)
        for corner in range(3):
            np.add.at(vertex_normal, faces[:, corner], normal)
        vertex_normal /= np.maximum(np.linalg.norm(vertex_normal, axis=1)[:, None], 1e-10)
        # 0.01 mm quantization retains fit details and keeps the single file portable.
        packed = np.empty(len(points), dtype=[('positions', '<i2', 3), ('normals', 'i1', 3), ('padding', 'u1')])
        quantized = np.round(points * 100)
        if np.abs(quantized).max() > np.iinfo(np.int16).max:
            raise ValueError(f'{name} lies outside the viewer coordinate range')
        packed['positions'] = quantized.astype('<i2')
        packed['normals'] = np.round(vertex_normal * 127).astype('i1')
        packed['padding'] = 0
        motion = motion_for(name)
        indices = faces.astype('<u2' if len(points) < 65536 else '<u4')
        meshes.append(dict(name=name, label=labels[name], offset=len(binary), vertices=len(points),
                           count=indices.size, indexSize=indices.itemsize, ratio=motion['ratio'],
                           center=motion['center'], bounds=[*points.min(axis=0), *points.max(axis=0)]))
        binary.extend(packed.tobytes())
        binary.extend(indices.tobytes())
        binary.extend(b'\x00' * (-len(binary) % 4))
    return dict(meshes=meshes, binary=base64.b64encode(gzip.compress(binary, mtime=0)).decode('ascii'))

