"""Build, check and export the V10 direct-drive feeder from its CAD sources."""

import base64
import csv
from itertools import combinations
import json
from math import cos, radians, sin
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

import cadquery as cq
from OCP.gp import gp_Dir, gp_Lin, gp_Pnt
from OCP.IntCurvesFace import IntCurvesFace_ShapeIntersector

from cad import v10 as V
from .render import render

from .assembly_mesh import pack_meshes
from .helpers import mesh_audit
from .helpers import print_prep
from .helpers import screw, write_viewer as write_assembly_guide

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "output/v10"

WASH = {
    "lid": (-80, 0, 54),
    "hopper": (-103, 0, 35),
    "hopper_latch": (-70, -23, 19),
    "knob": (3, 0, 119),
    "knob_screw": (3, 0, 119),
    "upper_rotor": (19, 0, 92),
    "separator": (35, 0, 59),
    "lower_rotor": (54, 0, 32),
    "liner": (59, 0, 10),
    "chute": (82, 0, -8),
    "chute_key": (82, 0, 16),
    "bowl": (103, 0, V.BOWL_LIFT),
}
SCREWS = {
    "motor": ([(0, y, 76.3) for y in (-8.5, 8.5)], 6, (0, 0, -1), "电机 M3×6"),
    "keeper": ([(x, y, 128.1) for x, y in V.KEEPER_POINTS], 8, (0, 0, -1), "轴承压板 M3×8 沉头"),
    "cage": ([(x, y, V.SCREW_SEAT) for x, y in V.CAGE_FEET], 10, (0, 0, 1), "机架 M3×10 圆柱头"),
}


def exploded_offsets(parts):
    # Columns follow the food path, enclosure, drivetrain and discharge.
    # Coordinates are projected centers in mm at the default viewing angle.
    centers = {
        "lid": (-228, 390), "hopper": (-228, 278), "hopper_latch": (-132, 248),
        "knob": (-228, 188), "knob_screw": (-228, 168),
        "upper_rotor": (-228, 127), "separator": (-228, 66),
        "lower_rotor": (-228, 7), "liner": (-228, -67),
        "shell": (0, 100), "base": (0, -85),
        "dc_jack": (-142, 80), "jack_nut": (-142, 110),
        "pcb_reference": (0, 258), "esp32_s3_reference": (-56, 325),
        "driver_reference": (11, 322), "buck_reference": (60, 375),
        "shaft": (174, 365), "bearing_keeper": (174, 287),
        "bearing_upper": (174, 254), "outer_spacer": (163, 232),
        "inner_spacer": (189, 232), "bearing_lower": (174, 211),
        "retainer": (174, 183),
        "coupling": (174, 145), "motor": (174, 77), "drive_cage": (174, -45),
        "chute": (310, 195), "chute_key": (378, 268), "bowl": (310, 35),
    }
    for key, (x, z) in {"motor": (213, 100), "keeper": (219, 302),
                        "cage": (147, -132)}.items():
        for i in range(len(SCREWS[key][0])):
            centers[f"screw_{key}_{i + 1}"] = (x + 17 * i, z)
    for i in range(1, 5):
        centers[f"insert_{i}"] = (130 + 22 * i, -151)
    yaw, elevation = radians(20), radians(20)
    offsets = {}
    for name, shape in parts.items():
        horizontal, vertical = centers[name]
        x = horizontal / cos(yaw)
        z = (vertical + x * sin(yaw) * sin(elevation)) / cos(elevation)
        offsets[name] = (cq.Vector(x, 0, z) - shape.BoundingBox().center).toTuple()
    return offsets


def write_hardware(at):
    rows = [
        ("减速电机", "12 V Ø25，Ø4 D 轴，孔距 17", 1, "机架", "可沿用", "原电机拆下金属支架"),
        ("联轴器", "Ø4 转 Ø8，长 22，带顶丝", 1, "电机与主轴", "核对实物", f"大端插入 {V.SHAFT_INSERTION:g}，按对半开孔估算孔深 11，实配须留余量"),
        ("轴承", "608ZZ，8×22×7", 2, "上下各一", "可沿用", "原四颗取两颗"),
        ("热熔铜螺母", "M3，外径 5，长度 6", len(V.CAGE_FEET), "热熔版机架，二选一", "核对实物", "选侧插版时免用"),
        ("普通六角螺母", "M3，对边 5.5，厚 2.4", len(V.CAGE_FEET), "侧插版机架，二选一", "可沿用", "原六颗取四颗，选热熔版时免用"),
        ("圆柱头螺钉", "M3×6", 2, "电机", "核对实物", "原电机螺钉，伸入约 2.7"),
        ("圆柱头螺钉", "M3×8", 1, "手拧帽", "可沿用", "V7 上翼片螺钉，头径 5.5，头高 3"),
        ("圆柱头螺钉", "M3×10", 4, "机架", "核对实物", "原金属支架四颗，头径不大于 6，头高不大于 3"),
        ("沉头螺钉", "M3×8，头径 6", 2, "轴承压板", "可沿用", "原下翼片六颗取两颗"),
        ("DC 面板母座", "5.5×2.1，Ø10 安装颈及螺母", 1, "后壁", "核对实物", "面板厚 3.2，模型孔 Ø10"),
        ("直流适配器", "12 V / 3 A，圆头 5.5×2.1", 1, "供电", "核对实物", "核对插头极性"),
        ("洞洞板", "60×80", 1, "底板", "可沿用", "原电控板"),
        ("主控板", "ESP32-S3", 1, "洞洞板", "可沿用", "原主控"),
        ("电机驱动板", "DRV8871", 1, "洞洞板", "可沿用", "原驱动"),
        ("降压模块", "12 V 转 5 V / 3.3 V", 1, "电控区", "可沿用", "原降压模块"),
        ("布线辅料", "导线、绝缘套管、扎带", "按需", "布线", "核对实物", "核对长度及端子"),
    ]
    with (at / "hardware.csv").open("w", encoding="utf-8-sig", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(("名称", "规格（尺寸 mm）", "数量", "用途与备注", "V7 Open 对照", "复用条件"))
        writer.writerows(rows)


def add_hardware(parts):
    labels = {name: spec.label for name, spec in V.PRINTED.items()}
    labels.update({name: label for name, (label, _) in V.REFERENCE.items()})
    for key, (seats, length, direction, label) in SCREWS.items():
        for i, seat in enumerate(seats, 1):
            name = f"screw_{key}_{i}"
            parts[name] = screw(seat, length, direction, countersunk=key == "keeper")
            labels[name] = label
    parts["knob_screw"] = screw((0, 0, V.KNOB_SEAT), 8)
    labels["knob_screw"] = "手拧帽 M3×8 圆柱头螺钉"
    # Installed core and entry flange. Knurl penetration is excluded from clash tests.
    insert = V.ring(1.5, V.INSERT_PILOT_R, 0, 6).fuse(V.ring(1.5, 2.5, 0, .45)).clean()
    for i, (x, y) in enumerate(V.CAGE_FEET, 1):
        parts[f"insert_{i}"] = insert.translate((x, y, V.BASE_TOP))
        labels[f"insert_{i}"] = "机架 M3 热熔螺母 Ø5×6"
    return labels


def color(name):
    if name.startswith("insert_"):
        return "#c18d4c"
    if name in V.PRINTED:
        return V.PRINTED[name].color
    return V.REFERENCE.get(name, ("", "#7a8588"))[1]


def intersect_volume(a, b, bb_a, bb_b):
    if any(getattr(bb_a, f"{axis}min") >= getattr(bb_b, f"{axis}max") - 1e-5 or
           getattr(bb_b, f"{axis}min") >= getattr(bb_a, f"{axis}max") - 1e-5 for axis in "xyz"):
        return 0
    return a.intersect(b).Volume()


def check_geometry(parts, variants, side_cage):
    dims = {}
    for name, solid in parts.items():
        if len(solid.Solids()) != 1 or not solid.isValid():
            raise ValueError(f"{name} must be one valid solid (found {len(solid.Solids())})")
        if name in V.PRINTED:
            spec = V.PRINTED[name]
            bounds = print_prep(solid, spec.axis, spec.angle).BoundingBox()
            dims[name] = [round(length, 2) for length in (bounds.xlen, bounds.ylen, bounds.zlen)]
            if max(dims[name]) > 220:
                raise ValueError(f"{name} exceeds the 220 mm print envelope")

    boxes = {name: solid.BoundingBox() for name, solid in parts.items()}
    errors = []
    checked = 0

    def check(name, other, *, pose=None, detail="installed", blocked=False):
        nonlocal checked
        checked += 1
        shape = parts[name] if pose is None else pose
        bounds = boxes[name] if pose is None else pose.BoundingBox()
        overlap = intersect_volume(shape, parts[other], bounds, boxes[other])
        failed = overlap < .025 if blocked else overlap > .003
        if failed:
            errors.append(f"{name} / {other} ({detail}): {overlap:.4f} mm³")

    for x in V.SNAP_X:
        for side in (-1, 1):
            arm = V.snap_arm(x, side)
            check("base", "shell", pose=arm.translate((0, 0, -.6)),
                  detail="snap retention", blocked=True)
            # Rigid clearance proxy for the retracted hook, not an elasticity test.
            for dz in (0, -5, -15, -25):
                check("base", "shell", pose=arm.translate((0, -1.5*side, dz)),
                      detail=f"retracted hook {dz} mm")

    # Threads are represented by nominal cylindrical envelopes. The check covers
    # their non-threaded host interfaces below and all other assembled bodies.
    solid_names = [name for name in parts if "screw" not in name]
    for first, second in combinations(solid_names, 2):
        check(first, second)
    for host, screw_names in (
        ("base", [name for name in parts if name.startswith("screw_cage")]),
        ("drive_cage", ["screw_motor_1", "screw_motor_2"]),
        ("bearing_keeper", ["screw_keeper_1", "screw_keeper_2"]),
        ("knob", ["knob_screw"]),
    ):
        for name in screw_names:
            check(name, host)
    for key in SCREWS:
        for i, _ in enumerate(SCREWS[key][0], 1):
            for other in ("shaft", "coupling", "bearing_lower", "bearing_upper", "liner", "chute"):
                check(f"screw_{key}_{i}", other)

    if not side_cage.isValid() or len(side_cage.Solids()) != 1:
        raise ValueError("Invalid alternate cage")
    for name in ("base", "shell", "motor", "bearing_lower", "bearing_upper", "shaft", "coupling"):
        check("drive_cage", name, pose=side_cage, detail="side-nut cage")
    nut = (cq.Workplane("XY").polygon(6, 5.5, circumscribed=True).extrude(2.4)
           .val().cut(V.cyl(1.5, -.1, 2.5)))
    for i, (x, y) in enumerate(V.CAGE_FEET, 1):
        check("drive_cage", f"screw_cage_{i}", pose=side_cage, detail="side-nut clearance")
        for travel in (0, 2, 4, 8):
            pose = nut.translate((x, y + (travel if y > 0 else -travel), V.BASE_TOP + 2.5))
            if pose.intersect(side_cage).Volume() > .003:
                errors.append(f"Side nut {i} interference at {travel} mm")
            checked += 1
        check(f"screw_cage_{i}", f"insert_{i}")
    for host in ("drive_cage", "bearing_lower", "bearing_upper", "bearing_keeper"):
        check("retainer", host, pose=parts["retainer"].translate((0, 0, V.END_FLOAT)),
              detail="retainer at upper limit")
    check("retainer", "bearing_lower", pose=parts["retainer"].translate((0, 0, V.END_FLOAT + .1)),
          detail="axial stop", blocked=True)
    for lift in (5, 12, 18, 30):
        check("retainer", "drive_cage", pose=parts["retainer"].translate((0, 0, lift)),
              detail="feed sleeve through empty bearing pocket")
    # The nominal large-end lock hole spans 3–7 mm below the coupler face.
    if not 7.1 <= V.SHAFT_INSERTION <= V.COUPLER_TOP - V.MOTOR_TIP - .5:
        errors.append("Check coupling insertion against set screw and motor shaft end")
    for depth in (3.1, 5, 6.9):
        checked += 1
        z = V.COUPLER_TOP - depth
        if parts["shaft"].isInside((-3.3, 0, z)) or not parts["shaft"].isInside((-3.2, 0, z)):
            errors.append(f"Missing D flat at {depth} mm below coupling face")

    for angle in range(0, int(V.UNLOCK) + 1, 2):
        pose = V.rotate(parts["hopper"], angle)
        for other in ("shell", "liner", "separator", "upper_rotor"):
            check("hopper", other, pose=pose, detail=f"bayonet rotation {angle}°")
        pin = parts["hopper_latch"].translate((0, 0, V.LATCH_LIFT))
        pin_overlap = intersect_volume(pose, pin, pose.BoundingBox(), pin.BoundingBox())
        checked += 1
        if pin_overlap > .003:
            errors.append(f"Raised hopper pin obstructs rotation at {angle}°")
    for angle, other in ((4, "hopper_latch"), (-3, "shell")):
        check("hopper", other, pose=V.rotate(parts["hopper"], angle),
              detail=f"locked travel {angle}°", blocked=True)
    check("hopper", "shell", pose=parts["hopper"].translate((0, 0, 1.8)),
          detail="axial retention", blocked=True)
    for height in (1, 3, V.LATCH_LIFT):
        pose = parts["hopper_latch"].translate((0, 0, height))
        check("hopper_latch", "shell", pose=pose, detail=f"pin lift {height} mm")
        check("hopper_latch", "hopper", pose=pose, detail=f"pin lift {height} mm")
    unlocked = V.rotate(parts["hopper"], V.UNLOCK)
    for height in (1, 3, 6, 12, 25, 90):
        pose = unlocked.translate((0, 0, height))
        for other in ("shell", "liner", "upper_rotor", "separator"):
            check("hopper", other, pose=pose, detail=f"unlocked lift {height} mm")

    for name, obstacles in (
        ("upper_rotor", ("shaft", "separator", "shell")),
        ("separator", ("shaft", "liner", "shell")),
        ("lower_rotor", ("shaft", "liner", "shell")),
        ("liner", ("shaft", "shell", "chute", "bearing_keeper")),
    ):
        for height in (1, 2, 4, 7, 14, 25, 45):
            pose = parts[name].translate((0, 0, height))
            for obstacle in obstacles:
                check(name, obstacle, pose=pose, detail=f"wash lift {height} mm")
    blade_report = {}
    for key, design in V.ROTORS.items():
        pitch = 360 // design.count
        lower_gap = design.floor_gap or V.LOWER_BASE - V.FLOOR
        blade_report[key] = {
            "blades_per_rotor": design.count, "phase_deg": pitch / 2,
            "upper_height_mm": design.upper_height, "lower_height_mm": design.lower_height,
            "upper_floor_gap_mm": round(design.floor_gap or V.UPPER_BASE - V.SEP_TOP, 2),
            "lower_floor_gap_mm": round(lower_gap, 2),
            "lower_headroom_mm": round(V.SEP_BOTTOM - V.FLOOR - lower_gap - design.lower_height, 2),
        }
        for name, obstacles in (
            ("upper_rotor", ("hopper", "separator", "liner")),
            ("lower_rotor", ("liner", "separator", "chute")),
        ):
            rotor = variants[key][name]
            if len(rotor.Solids()) != 1 or not rotor.isValid():
                raise ValueError(f"Invalid {key} {name}")
            for lift in (0, 1, 7, 14, 25, 45):
                check(name, "shaft", pose=rotor.translate((0, 0, lift)), detail=f"{key} lift {lift}")
            for angle in (-10, 10, 40, 90, 120, 180, 240):
                check(name, "shaft", pose=V.rotate(rotor, angle),
                      detail=f"{key} D-flat indexing {angle}°", blocked=True)
            for angle in range(0, pitch, 10):
                pose = V.rotate(rotor, angle)
                for obstacle in obstacles:
                    check(name, obstacle, pose=pose, detail=f"{key} rotor phase {angle}°")

    for dx, dy in ((1, 0), (0, 1), (0, -1)):
        check("bowl", "shell", pose=parts["bowl"].translate((dx, dy, 0)),
              detail="seated retention", blocked=True)
    path = [(0, z) for z in (1, 2, 3, V.BOWL_LIFT)]
    path.extend((x, V.BOWL_LIFT) for x in (1, 3, 6, 9, 12, 18, 25, 32, 50, 110))
    for travel, lift in path:
        pose = parts["bowl"].translate((travel, 0, lift))
        for obstacle in ("shell", "chute", "base"):
            check("bowl", obstacle, pose=pose, detail=f"release x={travel} z={lift}")

    for host, radius, angle, z in (("hopper", 20.25, 186, V.SEP_TOP),
                                    ("separator", 20.25, 186, V.SEP_BOTTOM),
                                    ("liner", 44.75, 0, V.LINER_BOTTOM)):
        gauge = V.cyl(8, z - .1, z + 6.1, *V.radial(radius, angle))
        check("gauge", host, pose=gauge, detail="16 mm static opening gauge")
    for height in (1, 3, 6, 12):
        check("chute_key", "shell", pose=parts["chute_key"].translate((0, 0, height)),
              detail=f"key lift {height} mm")
    check("chute", "chute_key", pose=parts["chute"].translate((3, 0, 0)),
          detail="tray retained", blocked=True)
    for travel in (1, 3, 7, 15, 25, 40, 65, 110):
        pose = parts["chute"].translate((travel, 0, 0))
        for obstacle in ("shell", "liner", "bowl", "drive_cage"):
            check("chute", obstacle, pose=pose, detail=f"forward removal {travel} mm")

    rays = IntCurvesFace_ShapeIntersector()
    rays.Load(parts["chute"].wrapped, 1e-6)
    drops = []
    for radius in (36.1, 39, 44.75, 50, 53.4):
        for angle in (-17.9, -9, 0, 9, 17.9):
            x, y = V.radial(radius, angle)
            rays.Perform(gp_Lin(gp_Pnt(x, y, V.FLOOR), gp_Dir(0, 0, -1)), 0, 55)
            checked += 1
            if rays.NbPnt():
                drops.append(min(rays.WParameter(i) for i in range(1, rays.NbPnt() + 1)))
            else:
                errors.append(f"Chute misses floor opening at r={radius}, {angle}°")

    lip_height = V.CHUTE_EXIT_Z - V.P.BOWL_HEIGHT_MM
    lip_bowl_radius = ((V.BOWL_X - V.CHUTE_EXIT_X)**2 + V.CHUTE_HALF**2)**.5
    lip_edge_gap = V.P.BOWL_OUTER_TOP_D_MM / 2 - V.P.BOWL_WALL_TOP_MM - lip_bowl_radius
    if lip_height < 3 or lip_edge_gap < 5:
        errors.append("Insufficient clearance over the inside of the bowl")
    if errors:
        raise ValueError("V10 geometry errors:\n" + "\n".join(errors))
    return {
        "geometric_checks": checked,
        "print_envelopes_mm": dims,
        "hopper_unlock_degrees": V.UNLOCK,
        "upper_rotor_phase_deg": blade_report["standard"]["phase_deg"],
        "upper_sweep_diameter_mm": 2 * V.UPPER_R,
        "rotor_sets": blade_report,
        "bowl_release_lift_mm": V.BOWL_LIFT,
        "static_opening_gauge_diameter_mm": 16,
        "coaxial_drivetrain": {
            "motor_face_z_mm": V.MOTOR_FACE,
            "intershaft_gap_mm": V.SHAFT_START - V.MOTOR_TIP,
            "motor_insertion_mm": V.MOTOR_TIP - (V.H.COUPLING_X0 + V.DRIVE_SHIFT),
            "nominal_large_bore_depth_mm": V.COUPLER_BORE_DEPTH,
            "nominal_step_clearance_mm": V.COUPLER_BORE_DEPTH - V.SHAFT_INSERTION,
            "main_shaft_insertion_mm": V.COUPLER_TOP - V.SHAFT_START,
            "d_socket_clearance_mm": V.D_CLEARANCE,
            "retainer_gap_mm": V.END_FLOAT,
            "m3_pilot_diameter_mm": 2 * V.TAP_R,
            "insert_pilot_diameter_mm": 2 * V.INSERT_PILOT_R,
        },
        "chute_exit_floor_to_ground_mm": V.CHUTE_EXIT_Z,
        "chute_exit_above_bowl_rim_mm": lip_height,
        "chute_exit_inside_bowl_inner_edge_mm": round(lip_edge_gap, 2),
        "outlet_ray_count": len(drops),
        "outlet_largest_sampled_drop_to_chute_mm": round(max(drops), 2),
        "pending_physical_checks": ["snap fit, creep and repeated release", "full-hopper motor starting torque", "particle flow and portion size",
                                    "bayonet and fastener fit", "slicing/support removal"],
    }


def write_step(parts, dest, name):
    assembly = cq.Assembly(name=name)
    for key, shape in parts.items():
        assembly.add(shape, name=key, color=cq.Color(color(key)))
    assembly.export(str(dest))


def write_prints(at, parts, variants, side_cage):
    rows = []
    audits = {}
    for name, spec in V.PRINTED.items():
        shape = parts[name]
        cq.exporters.export(shape, str(at / f"step/parts/{name}.step"))
        path = f"stl/{name}.stl"
        cq.exporters.export(print_prep(shape, spec.axis, spec.angle), str(at / path),
                            tolerance=.045, angularTolerance=.13)
        audits[name] = mesh_audit(at / path)
        state = "常规套装" if name.endswith("_rotor") else "通用"
        if name == "drive_cage":
            state = "热熔机架"
        notes = {"shell": "顶面朝下，支撑出粮窗、局部挡墙、碗挂轨与旋扣顶唇，清理卡窗",
                 "base": "平放，建议 PETG，清理四个扣头下方支撑"}.get(name, spec.notes)
        rows.append((state, spec.label, 1, path, notes))
    path = "stl/drive_cage_nut.stl"
    cq.exporters.export(side_cage, str(at / "step/parts/drive_cage_nut.step"))
    cq.exporters.export(print_prep(side_cage), str(at / path), tolerance=.045, angularTolerance=.13)
    audits["drive_cage_nut"] = mesh_audit(at / path)
    rows.append(("替换机架", "普通螺母侧插机架", 1, path, "替换 drive_cage.stl，脚底侧插四颗 M3 普通螺母，顶部两孔攻 M3"))
    for key, pair in variants.items():
        if key == "standard":
            continue
        for name, shape in pair.items():
            filename = f"{key}_{name}"
            path = f"stl/{filename}.stl"
            cq.exporters.export(shape, str(at / f"step/parts/{filename}.step"))
            cq.exporters.export(print_prep(shape, None, 0), str(at / path),
                                tolerance=.045, angularTolerance=.13)
            audits[filename] = mesh_audit(at / path)
            label = "上拨轮" if name == "upper_rotor" else "下拨轮"
            rows.append((V.ROTORS[key].label, label, 1, path, "成对替换常规拨轮，叶片底面贴床"))
    # Crop the actual positive-Y front catch together with its adjacent seating rib.
    crop = V.box(36, 66, 60, 84, -1, 34)
    for name in ("base", "shell"):
        spec = V.PRINTED[name]
        coupon = parts[name].intersect(crop)
        path = f"stl/test_{name}.stl"
        cq.exporters.export(print_prep(coupon, spec.axis, spec.angle), str(at / path))
        audits[f"test_{name}"] = mesh_audit(at / path)
        rows.append(("可选试片", spec.label + "试片", 1, path, "试扣用，无需装入整机"))
    with (at / "print_parts.csv").open("w", newline="", encoding="utf-8-sig") as file:
        writer = csv.writer(file)
        writer.writerow(("状态", "零件", "数量", "文件", "摆放说明"))
        writer.writerows(rows)
    return audits


def write_guide(at, data):
    steps = [
        ("底板与电控", ["将洞洞板放上定位柱，用扎带固定。", "安装主控板、驱动板和降压板。"], "电子件按外形包络展示，布线按实物。"),
        ("电机与支架", ["图示机架装四颗 M3 Ø5×6 热熔螺母，侧插机架改装四颗普通 M3 螺母。顶部两孔攻 M3。将电机轴朝上装入支架。", "从底板下方锁紧支架。"], "先检查 17 mm 安装孔距和螺钉伸入深度。"),
        ("轴承与主轴", ["先套联轴器，从空轴承座上方落入打印止退套，再放下轴承、等高内外隔套、上轴承和压板。", f"主轴顶孔攻 M3，从上方穿过轴承及止退套，大端插入 {V.SHAFT_INSERTION:g} mm，确认轴端不顶台阶。"],
         "顶丝压住 D 面，止退套上方名义游隙 0.2 mm。"),
        ("机座与电源", ["从后壁外侧插入圆形 DC 座，内侧锁紧螺母。", "理好线，垂直压下机壳，确认两侧四个扣头均弹入窗口。"], "核实电源座安装颈与面板厚度。"),
        ("内胆与拨轮", ["放入内胆和下拨轮。", "隔板定位耳对准缺口，装入上拨轮，拧紧手拧帽。"], "D 孔对准轴扁位，手拧帽内用 M3×8 圆柱头螺钉，图中为常规拨轮。"),
        ("粮桶与顶盖", ["对正三只卡耳，落桶后俯视顺时针旋至限位。", "插入止退销，盖上桶盖。"], "手转拨轮检查是否擦碰。"),
        ("滑道与猫碗", ["从前方插入滑道，装止退销。", "提碗约 3.8 mm，推入双侧挂轨再落座。"], "爆炸间距用于观察零件关系，装配动作按文字说明操作。"),
    ]
    groups = [
        "base pcb_reference esp32_s3_reference driver_reference buck_reference",
        "motor drive_cage insert_1 insert_2 insert_3 insert_4", "shaft bearing_lower bearing_upper inner_spacer outer_spacer bearing_keeper coupling retainer",
        "shell dc_jack jack_nut", "liner lower_rotor separator upper_rotor knob knob_screw",
        "hopper hopper_latch lid", "chute chute_key bowl",
    ]
    group_for = {name: i for i, names in enumerate(groups, 1) for name in names.split()}
    fasteners = [(2, "机架", "M3 Ø5×6 热熔螺母", 4), (5, "手拧帽", "M3×8 圆柱头", 1)]
    for key, step in (("motor", 2), ("cage", 2), ("keeper", 3)):
        seats, _, _, label = SCREWS[key]
        fasteners.append((step, *label.split(" ", 1), len(seats)))
        for i in range(1, len(seats) + 1):
            group_for[f"screw_{key}_{i}"] = step

    meshes = []
    for mesh in data["meshes"]:
        if mesh["variant"] not in (None, "standard"):
            continue
        name = mesh["name"]
        step = group_for[name]
        local = [value * .45 for value in mesh["explode"]]
        full = mesh["explode"]
        meshes.append(dict(mesh, layout=(step, local, full), motion=name in V.ROTATING or
                           name in ("motor", "bearing_lower", "bearing_upper", "drive_cage")))
    rows = []
    with (at / "print_parts.csv").open(encoding="utf-8-sig") as file:
        for state, label, qty, path, notes in list(csv.reader(file))[1:]:
            category = {"可选试片": "可选试片", "替换机架": "替换机架", "薄片粮试验": "替换拨轮", "大颗粒及冻干试验": "替换拨轮"}.get(state, "重打")
            rows.append((category, label, state, qty, "件", path))
    with (at / "hardware.csv").open(encoding="utf-8-sig") as file:
        for name, spec, qty, note, category, reason in list(csv.reader(file))[1:]:
            rows.append((category, name, spec, qty, "", f"{note}。{reason}"))
    guide = dict(meshes=meshes, binary=data["binary"], steps=steps, screws=fasteners, bom=rows,
                 csv=base64.b64encode((at / "hardware.csv").read_bytes()).decode("ascii"),
                 summary=f"{len(meshes)} 个装配对象 · 拖动爆炸间距查看从整机到完全展开的过程",
                 motionTitle="拨轮转动", explodeCamera=[radians(20), radians(20)])
    tabs = ("重打", "替换机架", "替换拨轮", "可沿用", "核对实物")
    write_assembly_guide(at, guide, fields={
        "BRAND": "V10", "EDITION": "旋扣直驱喂食器", "PAGE_TITLE": "V10 整机装配指南",
        "HEADING": "V10 整机装配指南", "EXPLODED_IMAGE": "assembly_exploded.png",
        "BOM_FILE": "hardware.csv", "BOM_SUMMARY": "按 V7 Open 清单核对 · 2 颗 608ZZ · 9 颗 M3 螺钉",
        "BOM_TABS": "".join(f'<button type="button" data-bom="{tab}">{tab}</button>' for tab in tabs),
        "REPRINT_SUMMARY": "16 件通用件、两种机架选一、三套拨轮选一对，共打印 19 件。",
        "REPRINT_ACTION": '<a class="button primary" href="print_pack.zip" download>下载打印包</a>',
        "REPRINT_NOTE": "图示热熔机架和常规拨轮。手头有普通 M3 螺母时，可改打侧插机架。",
        "FOOTER_LINKS": '<a href="viewer.html">切换拨轮与查看猫碗挂扣</a> · <a href="step/assembly.step">整机 STEP</a> · <a href="step/assembly_exploded.step">爆炸 STEP</a>',
    })


def write_viewer(at, parts, labels, variants, offsets):
    parts = parts.copy()
    labels = labels.copy()
    options = {}
    for key, pair in variants.items():
        for name, rotor in pair.items():
            mesh_name = name if key == "standard" else f"{key}_{name}"
            parts[mesh_name] = rotor
            options[mesh_name] = (key, name)
            labels[mesh_name] = V.ROTORS[key].label + ("上拨轮" if name == "upper_rotor" else "下拨轮")

    def motion(name):
        return {"ratio": int(name in V.ROTATING or name in options), "center": (0, 0)}

    data = pack_meshes(parts, labels, motion, (.15, .22))
    data["bowlLift"] = V.BOWL_LIFT
    for mesh in data["meshes"]:
        mesh["variant"], name = options.get(mesh["name"], (None, mesh["name"]))
        mesh.update(explode=offsets[name], wash=WASH.get(name, (0, 0, 0)),
                    color=[value / 255 for value in bytes.fromhex(color(name)[1:])])
    write_guide(at, data)
    source = ROOT / "viewer"
    style = (source / "v10.css").read_text(encoding="utf-8")
    html = (source / "v10.html").read_text(encoding="utf-8")
    scripts = "\n".join((source / name).read_text(encoding="utf-8")
                        for name in ("assembly_canvas.js", "assembly_canvas_2d.js", "v10.js"))
    for token, value in {
        "@@STYLE@@": style,
        "@@DATA@@": json.dumps(data, ensure_ascii=False, separators=(",", ":")),
        "@@PNG@@": base64.b64encode((at / "assembly.png").read_bytes()).decode("ascii"),
        "@@SCRIPT@@": scripts,
    }.items():
        html = html.replace(token, value)
    (at / "viewer.html").write_text(html, encoding="utf-8")


def write_previews(at, parts):
    render(parts, at / "assembly.png", color, azim=-52, elev=24)
    cutter = V.box(-115, 250, 0, 95, -.1, 266)
    section_keys = ("shell", "hopper", "lid", "liner", "separator", "base", "bowl", "bearing_keeper", "chute")
    section = {name: shape.intersect(cutter) if name in section_keys else shape
               for name, shape in parts.items() if "screw" not in name}
    render(section, at / "section.png", color, azim=-78, elev=15)
    render({"upper_rotor": parts["upper_rotor"].translate((-67, 0, -V.UPPER_BASE)),
            "shaft": parts["shaft"].translate((0, 0, -V.SHAFT_START)),
            "lower_rotor": parts["lower_rotor"].translate((67, 0, -V.LOWER_BASE))},
           at / "rotors.png", color, azim=-83, elev=35, size=(1140, 640))
    split = {name: parts[name].translate(offset) for name, offset in WASH.items()}
    split["shell"] = parts["shell"]
    render(split, at / "wash_exploded.png", color, azim=-56, elev=20, size=(1280, 910))


def main(at=OUT):
    at = Path(at)
    for name in ("step/parts", "stl"):
        (at / name).mkdir(parents=True, exist_ok=True)
    parts = V.build_parts()
    labels = add_hardware(parts)
    print(f"Built {len(parts)} V10 parts", flush=True)
    variants = {"standard": {name: parts[name] for name in ("upper_rotor", "lower_rotor")}}
    for key, design in V.ROTORS.items():
        if key != "standard":
            variants[key] = {name: V.make_rotor(upper=name == "upper_rotor", design=design)
                             for name in ("upper_rotor", "lower_rotor")}
    side_cage = V.make_drive_cage(side_nuts=True)
    report = check_geometry(parts, variants, side_cage)
    print(f"Passed {report['geometric_checks']} CAD checks", flush=True)
    readme = (ROOT / "docs/v10.md").read_text(encoding="utf-8")
    (at / "README.md").write_text(readme.replace("](../output/v10/", "]("), encoding="utf-8")
    write_hardware(at)
    report["stl_checks"] = write_prints(at, parts, variants, side_cage)
    (at / "geometry_report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n",
                                            encoding="utf-8")
    write_step(parts, at / "step/assembly.step", "V10_Direct_Drive")
    print("Exported audited STLs and STEP assembly", flush=True)
    offsets = exploded_offsets(parts)
    exploded = {name: shape.translate(offsets[name]) for name, shape in parts.items()}
    bounds = {name: shape.BoundingBox() for name, shape in exploded.items()}
    for first, second in combinations(exploded, 2):
        if intersect_volume(exploded[first], exploded[second], bounds[first], bounds[second]) > .003:
            raise ValueError(f"Exploded overlap: {first} / {second}")
    write_step(exploded, at / "step/assembly_exploded.step", "V10_Exploded")
    render(exploded, at / "assembly_exploded.png", color, azim=-70, elev=20, size=(2100, 1740))
    write_previews(at, parts)
    write_viewer(at, parts, labels, variants, offsets)
    with ZipFile(at / "print_pack.zip", "w", ZIP_DEFLATED) as archive:
        for name in ("README.md", "hardware.csv", "print_parts.csv", "step/parts/shaft.step",
                     "assembly_guide.html", "viewer.html", "geometry_report.json", "section.png",
                     "step/assembly.step", "step/assembly_exploded.step", "rotors.png", "wash_exploded.png",
                     "assembly_exploded.png", *(f"stl/{key}.stl" for key in report["stl_checks"])):
            # The offline bundle cannot link to its own containing archive.
            if name.endswith((".html", ".md")):
                text = (at / name).read_text(encoding="utf-8")
                text = text.replace("print_pack.zip", "print_parts.csv")
                text = text.replace("STL 打印包", "打印清单 CSV").replace("下载打印包", "下载打印清单")
                archive.writestr(name, text)
            else:
                archive.write(at / name, name)
    print(f"V10 exported to {at}", flush=True)


if __name__ == "__main__":
    main()
