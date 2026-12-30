import hashlib
import base64
import json
from pathlib import Path

import cadquery as cq
import numpy as np
from cad.frame import _cyl

SOURCE = Path(__file__).resolve().parents[1] / "viewer"

def mesh_audit(path):
    data=path.read_bytes();n=int.from_bytes(data[80:84],'little')
    dtype=np.dtype([('normal','<f4',(3,)),('v','<f4',(3,3)),('attr','<u2')])
    if len(data)!=84+50*n:
        raise RuntimeError(f'{path}: invalid binary STL')
    tri=np.frombuffer(data,dtype=dtype,offset=84,count=n)['v'].astype(float)
    vertices,inv=np.unique(tri.reshape(-1,3),axis=0,return_inverse=True)
    faces=inv.reshape(-1,3)
    edges=np.concatenate([faces[:,[0,1]],faces[:,[1,2]],faces[:,[2,0]]])
    _,ei,count=np.unique(np.sort(edges,axis=1),axis=0,return_inverse=True,return_counts=True)
    balance=np.bincount(ei,weights=np.where(edges[:,0]<edges[:,1],1,-1))
    areas=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)/2
    bad=int((count!=2).sum())+int(((count==2)&(balance!=0)).sum())+int((areas<1e-10).sum())
    if bad or not np.isfinite(vertices).all():
        raise RuntimeError(f'{path}: nonmanifold/orientation/degenerate error')
    # Each mesh must have a single vertex-connected component as well.
    parent=np.arange(len(vertices))
    def find(i):
        while parent[i]!=i:
            parent[i]=parent[parent[i]];i=parent[i]
        return i
    for a,b in edges:
        a,b=find(a),find(b)
        if a!=b:parent[b]=a
    components=len({find(i) for i in range(len(vertices))})
    if components!=1:raise RuntimeError(f'{path}: {components} mesh components')
    volume=np.einsum('ij,ij->i',tri[:,0],np.cross(tri[:,1],tri[:,2])).sum()/6
    if volume<=0:raise RuntimeError(f'{path}: negative/empty volume')
    return dict(triangles=n, boundary_or_nonmanifold_edges=int((count!=2).sum()),
                inconsistent_edges=int(((count==2)&(balance!=0)).sum()),
                degenerate_triangles=int((areas<1e-10).sum()), components=components,
                bounds_min_mm=vertices.min(axis=0).tolist(),
                bounds_max_mm=vertices.max(axis=0).tolist(),
                sha256=hashlib.sha256(data).hexdigest())

def print_prep(shape, axis=None, angle=0):
    if axis is not None and angle:
        shape = shape.rotate((0,0,0),axis,angle)
    bb = shape.BoundingBox()
    return shape.translate((-(bb.xmin+bb.xmax)/2,
                            -(bb.ymin+bb.ymax)/2,-bb.zmin))

def screw(seat, length, direction=(0, 0, -1), *, countersunk=False):
    body = _cyl(1.5, -length, 0, 0, 0)
    if countersunk:
        head = cq.Solid.makeCone(1.5, 3, 1.5, cq.Vector(0, 0, -1.5))
    else:
        head = _cyl(2.75, 0, 3, 0, 0)
    body = body.fuse(head).clean()
    if direction == (0, 0, 1):
        body = body.rotate((0, 0, 0), (1, 0, 0), 180)
    elif direction == (-1, 0, 0):
        body = body.rotate((0, 0, 0), (0, 1, 0), 90)
    return body.translate(seat)


def write_viewer(at, data, *, fields=None):
    html = (SOURCE / "guide.html").read_text(encoding="utf-8")
    style = (SOURCE / "guide.css").read_text(encoding="utf-8")
    script = "\n".join((SOURCE / name).read_text(encoding="utf-8")
                       for name in ("assembly_canvas.js", "assembly_canvas_2d.js", "guide.js"))
    values = fields
    for key, value in values.items():
        html = html.replace(f"@@{key}@@", value)
    html = html.replace("@@STYLE@@", style).replace("@@APP@@", script)
    html = html.replace("@@DATA@@", json.dumps(data, ensure_ascii=False, separators=(",", ":")))
    html = html.replace("@@FALLBACK@@", base64.b64encode((at / values["EXPLODED_IMAGE"]).read_bytes()).decode("ascii"))
    (at / "assembly_guide.html").write_text(html, encoding="utf-8")
    print(at / "assembly_guide.html", flush=True)
