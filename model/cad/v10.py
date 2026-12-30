"""V10 coaxial two-stage feeder. Dimensions are in millimetres, bowl side is +X."""

from dataclasses import dataclass
from math import cos, radians, sin

import cadquery as cq

from . import frame, params as P, hardware as H
from .frame import rounded_box

VERSION = "V10 旋扣直驱喂食器"
box, cyl, vec = frame._box, frame._cyl, cq.Vector

BASE_BACK, BASE_FRONT, BASE_HALF = -112, 83, 82
MOTOR_FACE = 73.0
DRIVE_SHIFT = MOTOR_FACE - H.MOTOR_FACE_X
MOTOR_TIP = H.MOTOR_FACE_X + H.SHAFT_TOTAL + DRIVE_SHIFT
COUPLER_TOP = H.COUPLING_X1 + DRIVE_SHIFT
COUPLER_BORE_DEPTH = H.COUPLING_LENGTH / 2  # Vendor nominal, verify actual step
SHAFT_INSERTION = 9.0
SHAFT_START = COUPLER_TOP - SHAFT_INSERTION
BASE_TOP, SCREW_SEAT = 7.3, 3.3
TAP_R = 1.25
INSERT_PILOT_R = 2.25
END_FLOAT = .20
LOWER_BEARING, UPPER_BEARING = 109.0, 118.0
DECK, LINER_BOTTOM, FLOOR = 149.0, 130.0, 133.5
SEP_BOTTOM, SEP_TOP = 154.0, 160.0
LOWER_BASE, UPPER_BASE = 134.65, 161.2
SHAFT_TOP, KNOB_BASE = 174.0, 174.25
LOWER_D, UPPER_D = (5.7, 3.8), (4.6, 3.0)
D_CLEARANCE = .22
KNOB_SEAT = KNOB_BASE + 2.4
LINER_R, UPPER_R = 55.5, 30.0
LOWER_TIP, UPPER_TIP = 53.8, UPPER_R - 1.7
INTAKE = (11.5, UPPER_R - 1, 156, 216)
OUTLET = (36, 53.5, -18, 18)
UNLOCK, COLLAR_TOP = 24.0, 167.0
LUGS = ((35, 7), (151, 10), (271, 7))
LATCH_ANGLE, LATCH_R, LATCH_LIFT = 46.0, 71.9, 5.25
HOPPER_RIM = 254.0
JACK_Y, JACK_Z = -48, 36
JACK_HOLE_R = 5.0  # Ø10 mounting neck
JACK_NECK_R, JACK_FLANGE_R = 4.9, 6.7
JACK_HEX_FLATS = 12.0
BOWL_X = 163.0
BOWL_LIFT = 3.8
BOWL_RAILS = (-35, 35)
CHUTE_EXIT_X, CHUTE_EXIT_Z, CHUTE_HALF = 112.0, 53.0, 26.6
CHUTE_KEY_X, CHUTE_KEY_Y = 78, 35
CAGE_FEET = ((-16, -22), (-16, 22), (16, -22), (16, 22))
SHELL_FEET = ((-82, -70), (-82, 70), (66, -70), (66, 70))
KEEPER_POINTS = ((0, -16), (0, 16))
PCB_LOCATORS = ((-96, -29.2), (-96, 29.2), (-28, -29.2), (-28, 29.2))


@dataclass(frozen=True)
class Part:
    label: str
    color: str
    axis: tuple | None = None
    angle: float = 0
    notes: str = ""


PRINTED = {
    "shaft": Part("双段 D 形打印主轴", "#7d8c8f", (0, 1, 0), -90, "侧放，支撑轴颈，清理后试配，顶端攻 M3"),
    "outer_spacer": Part("轴承外圈隔套", "#838e91", notes="平放，检查厚度 2 mm"),
    "inner_spacer": Part("轴承内圈隔套", "#838e91", notes="平放，与外圈隔套配对等高"),
    "retainer": Part("联轴器止退套", "#646f72", notes="平放，检查轴向游隙"),
    "shell": Part("一体机座外壳", "#e7e4d9", (1, 0, 0), 180, "顶面朝下，支撑出粮窗、碗挂轨及旋扣顶唇，底部四孔攻 M3"),
    "base": Part("电机和电控共用底板", "#434d4c"),
    "drive_cage": Part("同轴电机与双轴承支架", "#576762", notes="支撑电机横板与轴承底台，清理轴承座，脚底热熔四颗 Ø5×6，顶部两孔攻 M3"),
    "bearing_keeper": Part("轴承外圈压板", "#455553"),
    "hopper": Part("环形斜坡粮桶", "#c9d4bd", (1, 0, 0), 180, "桶口朝下，支撑外侧卡耳"),
    "lid": Part("粮桶顶盖", "#344d43", (1, 0, 0), 180),
    "hopper_latch": Part("旋扣提拉止退销", "#c48142", (0, 1, 0), 90, "销杆沿层面打印"),
    "liner": Part("可提洗下腔内胆", "#e0cfa7", notes="支撑顶部承重法兰下沿"),
    "separator": Part("带后侧层间口的扫粮圆盘", "#89a9a0"),
    "upper_rotor": Part("常规上层四弧片拨轮", "#488777"),
    "lower_rotor": Part("常规下层四弧片拨轮", "#356e65", notes="中部短止抬柱朝上"),
    "knob": Part("拨轮手拧帽", "#344d43", notes="圆柱头沉孔朝上"),
    "chute": Part("带前盖的低位滑道", "#527f70", (1, 0, 0), 90, "侧躺打印，支撑前盖两侧和滑面"),
    "chute_key": Part("滑道提拉止退销", "#c48142", (0, 1, 0), 90, "销杆沿层面打印"),
    "bowl": Part("双挂耳 Ø150 猫碗", "#445450", notes="碗底朝下，支撑两侧挂耳"),
}

REFERENCE = {
    "dc_jack": ("DC 5.5×2.1 面板母座", "#363e44"),
    "jack_nut": ("电源座配套锁紧螺母", "#a0aaab"),
    "motor": ("原 V7 Ø25 减速电机", "#576172"),
    "coupling": ("原 Ø4→Ø8 直联联轴器", "#9eacad"),
    "bearing_lower": ("下 608ZZ", "#727d80"),
    "bearing_upper": ("上 608ZZ", "#727d80"),
    "pcb_reference": ("原 60×80 mm 洞洞板", "#496b50"),
    "esp32_s3_reference": ("原 ESP32-S3 主控", "#45586f"),
    "buck_reference": ("原降压模块", "#495f77"),
    "driver_reference": ("原电机驱动板", "#586983"),
}
ROTATING = {"shaft", "upper_rotor", "lower_rotor", "knob", "coupling",
            "retainer", "inner_spacer", "knob_screw"}


def ring(inner, outer, z0, z1):
    return cyl(outer, z0, z1).cut(cyl(inner, z0 - .1, z1 + .1))


def radial(radius, angle):
    angle = radians(angle)
    return radius * cos(angle), radius * sin(angle)


def rotate(shape, angle):
    return shape.rotate((0, 0, 0), (0, 0, 1), angle)


def sector(r0, r1, a0, a1, z0, z1):
    return frame.sector(r0, r1, a0, a1, z0, z1).translate((-frame.CX, 0, 0))


def revolve(profile):
    return cq.Workplane("XZ").polyline(profile).close().revolve(360, (0, 0), (0, 1)).val()


def envelope(z0, z1, inset=0):
    return rounded_box(BASE_BACK + inset, BASE_FRONT - inset, -BASE_HALF + inset,
                       BASE_HALF - inset, z0, z1, 17 - inset)


SNAP_X = (-76, 48)


def snap_arm(x, side):
    # 2 mm cantilever, flared root, flat catch and sloped insertion face.
    profile = [(74.5, 3.8), (78.3, 3.8), (78.3, 23.25), (80, 23.25),
               (80, 24.2), (78.3, 27), (76.3, 27), (76.3, 6)]
    wire = cq.Wire.makePolygon([vec(x - 6, side*y, z) for y, z in profile], close=True)
    return cq.Solid.extrudeLinear(wire, [], vec(12, 0, 0))


def make_shell(*, snap=False):
    # The horizontal drive variant still uses the original screw mounts.
    shell = envelope(0, 151).cut(envelope(-.2, 146, 3.2))
    shell = shell.cut(cyl(60.15, 145.7, 151.2), cyl(63.65, DECK, 151.2))
    shell = shell.fuse(ring(66.27, 79, 150.8, COLLAR_TOP))
    if snap:
        # Return walls tie the short splash guard to both chute rails.
        shell = shell.fuse(box(31.3, 33.3, -32, 32, 99, 130),
                           box(31.3, 56, 30, 32, 99, 146.5),
                           box(31.3, 56, -32, -30, 99, 146.5))
        for side in (-1, 1):
            # Vertical ribs also stop the base at the seated height.
            for x in (-90, -14, 62):
                shell = shell.fuse(box(x - .9, x + .9, *sorted((74*side, 79*side)), 4, 146.5))
            for x in SNAP_X:
                shell = shell.cut(box(x - 6.5, x + 6.5, *sorted((78*side, 83*side)), 23, 27.5))
    else:
        shell = shell.fuse(box(30, 33.3, -79.1, 79.1, 4.3, 145.9))
    shell = shell.cut(cyl(60.15, 129.7, 151.1), cyl(63.65, DECK, 151.25),
                      sector(62.9, 66.3, 88, 104, DECK, 156.5))
    for angle, span in LUGS:
        shell = shell.cut(sector(65.8, 73.3, angle - span - .55, angle + UNLOCK + span + .65,
                                 154.8, 159.65),
                          sector(65.8, 73.3, angle + UNLOCK - span - .85,
                                 angle + UNLOCK + span + .85, 159.05, COLLAR_TOP + .15))
    # The asymmetric entry pattern keys the rotation.
    shell = shell.cut(cyl(1.8, 154.81, COLLAR_TOP + .1, *radial(LATCH_R, LATCH_ANGLE)))
    shell = shell.cut(rounded_box(BASE_FRONT - 10, BASE_FRONT + .2, -39, 39, 47, 143,
                                  4, "X"))
    for side in (-1, 1):
        y0, y1 = sorted((side * 29.35, side * 45))
        rail = box(53, BASE_FRONT - .2, y0, y1, 99, 110)
        brace = box(75, BASE_FRONT - .2, *sorted((side * 38.7, side * 50)), 92, 118)
        shell = shell.fuse(rail, brace)
        low, high = sorted((side * 26.9, side * 38.5))
        shell = shell.cut(box(55, BASE_FRONT + .2, low, high, 103, 110.3))
    shell = shell.cut(cyl(1.8, 99.8, 151.2, CHUTE_KEY_X, CHUTE_KEY_Y))
    for x, y in (() if snap else SHELL_FEET):
        boss = cyl(5.5, BASE_TOP, 18, x, y)
        wall_y = 79.3 if y > 0 else -79.3
        tie = box(x - 4, x + 4, min(y, wall_y), max(y, wall_y), BASE_TOP + .2, 18)
        shell = shell.fuse(boss, tie).cut(cyl(TAP_R, BASE_TOP - .1, 16, x, y))
    for y in BOWL_RAILS:
        shelf = box(82.5, 95, y - 8, y + 8, 15, 21)
        lip = box(91, 95, y - 8, y + 8, 20, 24.5)
        guides = [box(82.5, 95, y + offset, y + offset + 2.6, 20, 27)
                  for offset in (-8, 5.4)]
        shell = shell.fuse(shelf, lip, *guides)
    return shell.cut(jack_cylinder(JACK_HOLE_R, -.2, 3.5)).clean()


def jack_cylinder(radius, start, end):
    return cq.Solid.makeCylinder(radius, end - start, vec(BASE_BACK + start, JACK_Y, JACK_Z),
                                 vec(1, 0, 0))


def make_dc_jack():
    body = jack_cylinder(JACK_FLANGE_R, -2.5, 0).fuse(jack_cylinder(JACK_NECK_R, -.1, 11))
    socket = body.cut(jack_cylinder(2.85, -2.6, 8))
    return socket.fuse(jack_cylinder(1.0, -1.8, 8.1)).clean()


def make_jack_nut():
    # Circumdiameter for a hex nut ground to JACK_HEX_FLATS across the flats.
    nut = (cq.Workplane("YZ", origin=(BASE_BACK + 3.2, JACK_Y, JACK_Z))
           .polygon(6, 2 * JACK_HEX_FLATS / 3 ** .5).extrude(2.5).val())
    return nut.cut(jack_cylinder(JACK_NECK_R + .1, 3, 6))


def make_bowl():
    bowl = frame.make_bowl().val().translate((BOWL_X - P.BOWL_CENTER_X_MM, 0, 0))
    # Trim the bridges inside the wall so the inside of the bowl stays smooth.
    inner = cq.Solid.makeCone(54, 73, 42, vec(BOWL_X, 0, 3))
    for y in BOWL_RAILS:
        bridge = box(84, 115, y - 5, y + 5, 25, 31).cut(inner)
        hook = rounded_box(84, 90.5, y - 5, y + 5, 21.4, 26, .8)
        bowl = bowl.fuse(bridge, hook)
    return bowl.clean()


def make_base(*, snap=False):
    plate = envelope(0, 4, 3.45)
    # Raised pads preserve 4 mm under each head without thickening the whole base.
    if snap:
        plate = plate.fuse(*(snap_arm(x, side) for x in SNAP_X for side in (-1, 1)))
    for x, y in (CAGE_FEET if snap else SHELL_FEET + CAGE_FEET):
        plate = plate.fuse(cyl(5.1, 3.9, BASE_TOP, x, y))
        plate = plate.cut(cyl(1.7, -.1, BASE_TOP + .1, x, y), cyl(3.2, -.1, SCREW_SEAT, x, y))
    for x, y in PCB_LOCATORS:
        rest = cyl(3.1, 3.8, 15, x, y)
        outer_y = y + (2.8 if y > 0 else -2.8)
        plate = plate.fuse(rest, cyl(1.75, 3.8, 17.25, x, outer_y))
    # Floor slots for a cable tie over the board and two rear-side cable loops.
    for x, y in ((-64, -34.5), (-64, 34.5), (-102, -15), (-102, 15)):
        plate = plate.cut(box(x - 3, x + 3, y - 1.4, y + 1.4, -.1, 4.05))
    return plate.clean()


def make_drive_cage(*, side_nuts=False):
    cradle = box(-20, 20, -26, 26, MOTOR_FACE, MOTOR_FACE + 3.3)
    cradle = cradle.cut(cyl(4, MOTOR_FACE - .1, MOTOR_FACE + 3.4))
    for sign in (-1, 1):
        y0, y1 = sorted((sign * 17, sign * 26))
        cradle = cradle.fuse(box(-21, 21, y0, y1, BASE_TOP, 111.5))
        cradle = cradle.cut(cyl(1.65, MOTOR_FACE - .1, MOTOR_FACE + 3.4, 0, sign * 8.5))
    cradle = cradle.fuse(rounded_box(-17, 17, -22, 22, 108, 125, 3))
    cradle = cradle.cut(cyl(11.1, LOWER_BEARING, 125.1), cyl(6.2, 107.9, 109.1))
    for x, y in CAGE_FEET:
        if side_nuts:
            side = 1 if y > 0 else -1
            slot = box(x - 2.95, x + 2.95, *sorted((y - side * 3.5, side * 26.2)),
                       BASE_TOP + 2.5, BASE_TOP + 5.2)
            cradle = cradle.cut(slot, cyl(1.7, BASE_TOP - .1, BASE_TOP + 7.5, x, y))
        else:
            cradle = cradle.cut(cyl(INSERT_PILOT_R, BASE_TOP - .1, BASE_TOP + 6.5, x, y),
                                  cyl(2.6, BASE_TOP - .1, BASE_TOP + .5, x, y))
    for x, y in KEEPER_POINTS:
        cradle = cradle.cut(cyl(TAP_R, 116, 125.1, x, y))
    return cradle.clean()


def make_bearing_keeper():
    keeper = rounded_box(-16.8, 16.8, -21.8, 21.8, 125, 128.1, 3)
    keeper = keeper.cut(cyl(9.7, 124.8, 128.3))
    for x, y in KEEPER_POINTS:
        pocket = cq.Solid.makeCone(1.58, 3.2, 1.62, vec(x, y, 126.53))
        keeper = keeper.cut(cyl(1.65, 124.85, 128.3, x, y), pocket)
    return keeper.clean()


def make_hopper():
    # Open underside keeps the longer cone hollow and preserves the bayonet seat.
    barrel = revolve([(UPPER_R, 160.2), (71, 208), (71, HOPPER_RIM),
                     (74.4, HOPPER_RIM), (74.4, 185), (65.85, 170), (65.85, 154.4),
                     (63.7, 154.4), (63.7, 158.8), (57.05, 158.8), (57.05, 162),
                     (62.4, 162), (62.4, 171), (71, 186), (71, 202.5),
                     (UPPER_R + 4.7, 160.2)])
    for angle, span in LUGS:
        barrel = barrel.fuse(sector(65.45, 72.7, angle - span, angle + span, 155.15, 159.25))
    return barrel.clean()


def make_lid():
    lip = ring(67.6, 70.5, HOPPER_RIM - 5, HOPPER_RIM + .2)
    roof = cyl(77, HOPPER_RIM, HOPPER_RIM + 3.2)
    return roof.fuse(lip).clean()


def make_hopper_latch():
    x, y = radial(LATCH_R, LATCH_ANGLE)
    lever = rotate(rounded_box(70.5, 81.1, -2.1, 2.1, 167, 170.5, 1.7), LATCH_ANGLE)
    return cyl(1.55, 155.1, 167.25, x, y).fuse(lever).clean()


def make_liner():
    tray = cyl(59.7, LINER_BOTTOM, 158.8).fuse(cyl(63.25, DECK, 158.8),
                                             sector(62.85, 66, 89, 103, DECK, 154.1))
    opening = cq.Solid.makeLoft([frame.sector_wire(35.9, 54.3, -18.5, 18.5, LINER_BOTTOM - .1),
                                 frame.sector_wire(*OUTLET, FLOOR + .1)], True)
    tray = tray.cut(cyl(LINER_R, FLOOR, 154.1), cyl(57, SEP_BOTTOM, 159),
                   opening.translate((-frame.CX, 0, 0)),
                   cyl(7.12, LINER_BOTTOM - .1, FLOOR + .1),
                   sector(56.7, 58.65, 82, 94, SEP_BOTTOM, 159))
    return tray.fuse(ring(7.12, 8.45, FLOOR - .05, 134.3)).clean()


def make_separator():
    plate = cyl(56.6, SEP_BOTTOM, SEP_TOP)
    plate = plate.fuse(sector(56.3, 58.3, 82.6, 93.4, SEP_BOTTOM, 158.65))
    # The underside opens out slightly as grain drops into the lower chamber.
    opening = cq.Solid.makeLoft([frame.sector_wire(10.9, 30.2, 153, 219, SEP_BOTTOM - .1),
                                 frame.sector_wire(*INTAKE, SEP_TOP + .1)], True)
    plate = plate.cut(opening.translate((-frame.CX, 0, 0)), cyl(6.15, SEP_BOTTOM - .1, SEP_TOP + .1))
    return plate.clean()


def d_profile(dimensions, z0, z1, clearance=0):
    radius, flat = dimensions
    radius += clearance
    return cyl(radius, z0, z1).cut(box(flat + clearance, radius + 1, -radius, radius, z0 - .1, z1 + .1))


def make_shaft():
    shaft = cyl(4, SHAFT_START, 125.15)
    shaft = shaft.cut(box(-5, -3.25, -5, 5, SHAFT_START - .1, COUPLER_TOP - .6))
    # The narrow shoulder seats on the inner race only.
    shaft = shaft.fuse(cyl(5.3, 125, 126.2), cyl(6.65, 126, LOWER_BASE),
                       d_profile(LOWER_D, LOWER_BASE - .1, UPPER_BASE),
                       d_profile(UPPER_D, UPPER_BASE - .1, SHAFT_TOP))
    return shaft.cut(cyl(TAP_R, SHAFT_TOP - 10, SHAFT_TOP + .1)).clean()


@dataclass(frozen=True)
class RotorSet:
    label: str
    count: int
    upper_height: float
    lower_height: float
    bend: float
    floor_gap: float | None = None


ROTORS = {
    "standard": RotorSet("常规干粮", 4, 5, 9, 1.0),
    "thin": RotorSet("薄片粮试验", 4, 3.5, 6, .8, .3),
    "large": RotorSet("大颗粒及冻干试验", 3, 3.5, 4, .6),
}


def blade_wire(tip, z, bend, *, tip_drop=0):
    # Sweep back progressively so the advancing face pushes away from the hub.
    sweep = tip * .27 * bend
    end = ((tip - 1.8) ** 2 - sweep ** 2) ** .5
    span = end - 8

    def point(fraction, offset):
        return vec(8 + span * fraction, offset - sweep * fraction ** 2,
                   z - tip_drop * fraction)

    root_a, root_b = point(0, 2.4), point(0, -2.4)
    tip_a, tip_b = point(1, 1.8), point(1, -1.8)
    leading = cq.Edge.makeBezier([root_a, point(.33, 2.2), point(.67, 2), tip_a])
    trailing = cq.Edge.makeBezier([tip_b, point(.67, -2), point(.33, -2.2), root_b])
    nose = vec(end + 1.8, -sweep, z - tip_drop * (1 + 1.8 / span))
    rounded_tip = cq.Edge.makeThreePointArc(tip_a, nose, tip_b)
    return cq.Wire.assembleEdges([leading, rounded_tip, trailing, cq.Edge.makeLine(root_b, root_a)])


def make_rotor(*, upper, design=ROTORS["standard"]):
    seat = UPPER_BASE if upper else LOWER_BASE
    floor = SEP_TOP if upper else FLOOR
    bottom = seat if design.floor_gap is None else floor + design.floor_gap
    height = design.upper_height if upper else design.lower_height
    tip = UPPER_TIP if upper else LOWER_TIP
    pitch = 360 / design.count
    phase = pitch / 2 if upper else 0
    # Looking down, positive rotation is CCW. The top leads the foot, so
    # contact under the inclined face can flex the blade upward.
    advance = height * (1.65 if upper else .9)
    foot = rotate(blade_wire(tip, bottom, design.bend), -advance / 2)
    crest = rotate(blade_wire(tip, bottom + height, design.bend,
                              tip_drop=.65 if upper else .8), advance / 2)
    blade = cq.Solid.makeLoft([foot, crest], True)
    hub_top = KNOB_BASE if upper else 153.3
    hub = cyl(10.1 if upper else 10.4, bottom, hub_top)
    rotor = hub.fuse(*(rotate(blade, phase + pitch * i) for i in range(design.count)))
    if bottom < seat:
        rotor = rotor.cut(cyl(6.4 if upper else 8.9, bottom - .1, seat))
    dimensions = UPPER_D if upper else LOWER_D
    socket = d_profile(dimensions, seat - .1, hub_top + .1, D_CLEARANCE)
    return rotor.cut(socket).clean()


def make_knob():
    handle = cyl(10.2, KNOB_BASE, KNOB_BASE + 6)
    return handle.cut(cyl(1.7, KNOB_BASE - .1, KNOB_SEAT + .1),
                      cyl(3.1, KNOB_SEAT, KNOB_BASE + 6.1)).clean()


def chute_edges(y, upper):
    start = (34, 129.0)
    bend = (65, 106.0)
    end = (CHUTE_EXIT_X, CHUTE_EXIT_Z)
    high = (1, 10, 12) if upper else (0, 0, 0)
    return (
        cq.Edge.makeBezier([vec(start[0], y, start[1] + high[0]),
                            vec(44, y, 124 + (4 if upper else 0)),
                            vec(54, y, 117 + (8 if upper else 0)),
                            vec(bend[0], y, bend[1] + high[1])]),
        cq.Edge.makeBezier([vec(bend[0], y, bend[1] + high[1]),
                            vec(78, y, 92 + (12 if upper else 0)),
                            vec(99, y, 61 + (14 if upper else 0)),
                            vec(end[0], y, end[1] + high[2])]),
    )


def chute_profile(y, side):
    bottom = [edge.translate((0, 0, -2.6)) for edge in chute_edges(y, False)]
    top = chute_edges(y, side)
    wire = cq.Wire.assembleEdges([*bottom, cq.Edge.makeLine(bottom[-1].endPoint(), top[-1].endPoint()),
                                  *top, cq.Edge.makeLine(top[0].startPoint(), bottom[0].startPoint())])
    return wire


def make_chute():
    wall = 2.4
    floor = cq.Solid.extrudeLinear(chute_profile(-CHUTE_HALF - wall, False), [],
                                   vec(0, 2 * (CHUTE_HALF + wall), 0))
    sides = [cq.Solid.extrudeLinear(chute_profile(y, True), [], vec(0, wall, 0))
             for y in (-CHUTE_HALF - wall, CHUTE_HALF)]
    tray = floor.fuse(*sides)
    for side in (-1, 1):
        low, high = sorted((side * 28.0, side * 38.15))
        tray = tray.fuse(box(75, 82.5, low, high, 103.15, 106.5))
        # The tab connects to the declining wall through a vertical rib.
        rib0, rib1 = sorted((side * 28.1, side * 29.27))
        tray = tray.fuse(box(75, 81.5, rib0, rib1, 93, 105.0))
    fascia = rounded_box(83.2, 86, -41.5, 41.5, 46, 145, 5, "X")
    # Keep the front panel below the curved floor and outside its side walls.
    aperture = cq.Wire.makePolygon([vec(82.9, -26.7, 81.3), vec(86.2, -26.7, 77.15),
                                    vec(86.2, -26.7, 106.5), vec(82.9, -26.7, 106.5)],
                                   close=True)
    opening = cq.Solid.extrudeLinear(aperture, [], vec(0, 53.4, 0))
    return tray.fuse(fascia.cut(opening)).cut(
        cyl(1.8, 102.9, 106.8, CHUTE_KEY_X, CHUTE_KEY_Y)).clean()


def make_chute_key():
    x, y = CHUTE_KEY_X, CHUTE_KEY_Y
    return cyl(1.52, 100.1, 151.55, x, y).fuse(
        rounded_box(x - 2.5, x + 7, y - 2.3, y + 2.3, 151.3, 154.7, 1.7)).clean()


def original_drive(shape):
    return shape.rotate((0, 0, 0), (0, 1, 0), -90).translate((0, 0, DRIVE_SHIFT))


def bearing(z):
    body = ring(4, 11, z, z + 7)
    return body.cut(ring(5.6, 9.55, z - .1, z + .25), ring(5.6, 9.55, z + 6.75, z + 7.1))


def build_parts():
    parts = {
        "dc_jack": make_dc_jack(), "jack_nut": make_jack_nut(),
        "shell": make_shell(snap=True), "base": make_base(snap=True),
        "drive_cage": make_drive_cage(), "bearing_keeper": make_bearing_keeper(),
        "hopper": make_hopper(), "lid": make_lid(), "hopper_latch": make_hopper_latch(),
        "liner": make_liner(), "separator": make_separator(),
        "upper_rotor": make_rotor(upper=True), "lower_rotor": make_rotor(upper=False),
        "knob": make_knob(), "chute": make_chute(), "chute_key": make_chute_key(),
        "bowl": make_bowl(),
        "shaft": make_shaft(), "motor": original_drive(H.make_motor()),
        "coupling": original_drive(H.make_coupling(step_x=H.COUPLING_X1 - COUPLER_BORE_DEPTH)),
        "bearing_lower": bearing(LOWER_BEARING), "bearing_upper": bearing(UPPER_BEARING),
        "outer_spacer": ring(9.75, 10.85, 116, 118), "inner_spacer": ring(4.15, 5.3, 116, 118),
        "retainer": ring(4.15, 5.3, COUPLER_TOP, LOWER_BEARING - END_FLOAT),
    }
    parts.update({name: shape.translate((28, 0, 0))
                  for name, shape in H.electronics_envelopes().items()})
    return parts
