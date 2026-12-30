import math
import cadquery as cq
from . import params as P

CX, CY = 35.0, 0.0

def _box(x0, x1, y0, y1, z0, z1):
    return cq.Solid.makeBox(
        abs(x1 - x0), abs(y1 - y0), abs(z1 - z0),
        cq.Vector(min(x0, x1), min(y0, y1), min(z0, z1)),
    )


def _cyl(r, z0, z1, x=0.0, y=0.0):
    return cq.Solid.makeCylinder(
        r, abs(z1 - z0), cq.Vector(x, y, min(z0, z1)), cq.Vector(0, 0, 1)
    )


def make_bowl():
    r_top = P.BOWL_OUTER_TOP_D_MM / 2          # 75
    r_bot = P.BOWL_OUTER_BOTTOM_D_MM / 2       # 56
    h = P.BOWL_HEIGHT_MM                       # 45
    foot_r = P.BOWL_FOOT_D_MM / 2              # 52
    foot_in = foot_r - 4.0                     # 48
    foot_h = P.BOWL_FOOT_H_MM                  # 3
    floor = P.BOWL_FLOOR_MM                    # 5

    r_in_bot_outer = r_bot + (r_top - r_bot) * floor / (h - foot_h)
    r_in_bot = r_in_bot_outer - P.BOWL_WALL_BOTTOM_MM
    r_in_top = r_top - P.BOWL_WALL_TOP_MM

    pts = [
        (0.0, foot_h),
        (foot_in, foot_h),
        (foot_in, 0.0),
        (foot_r, 0.0),
        (foot_r, foot_h),
        (r_bot, foot_h),
        (r_top, h),
        (r_in_top, h),
        (r_in_bot, foot_h + floor),
        (0.0, foot_h + floor),
    ]
    profile = cq.Workplane("XZ").moveTo(*pts[0])
    for p in pts[1:]:
        profile = profile.lineTo(*p)
    profile = profile.close()

    # 在 XZ 工作平面内，局部 +Y 对应全局 +Z；绕局部 Y 轴旋转得到竖直碗体。
    body = profile.revolve(360, (0, 0, 0), (0, 1, 0))
    body = body.translate((P.BOWL_CENTER_X_MM, P.BOWL_CENTER_Y_MM, 0))
    return body.clean()

def polar(r,angle):
    a=math.radians(angle)
    return CX+r*math.cos(a),CY+r*math.sin(a)


def sector_wire(r0,r1,a0,a1,z):
    p0,p1,pm,p2,p3,pi=[polar(r,a) for r,a in
        ((r0,a0),(r1,a0),(r1,(a0+a1)/2),(r1,a1),(r0,a1),(r0,(a0+a1)/2))]
    return (cq.Workplane("XY").workplane(offset=z).moveTo(*p0).lineTo(*p1)
            .threePointArc(pm,p2).lineTo(*p3).threePointArc(pi,p0).close().val())


def sector(r0,r1,a0,a1,z0,z1):
    return cq.Solid.extrudeLinear(sector_wire(r0,r1,a0,a1,z0),[],cq.Vector(0,0,z1-z0))

def rounded_box(x0, x1, y0, y1, z0, z1, radius, axis="Z"):
    solid = _box(x0, x1, y0, y1, z0, z1)
    return cq.Workplane(obj=solid).edges("|" + axis).fillet(radius).val()
