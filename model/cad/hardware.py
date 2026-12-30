import math
import cadquery as cq
from . import frame

MOTOR_FACE_X = -42.0
SHAFT_TOTAL = 12.0
SHAFT_D = 4.0
SHAFT_FLAT_LENGTH = 8.0
MOTOR_GEARBOX_LENGTH = 25.0  # ASSUMED 图纸 L 未给；沿用旧版，不能宣称 SKU 已确认
MOTOR_BODY_TAIL_LENGTH = 40.0  # GIVEN 顶图 40 REF（底图39±1）
COUPLING_X0 = -35.5
COUPLING_LENGTH = 22.0  # GIVEN 用户实物：总长22mm
COUPLING_X1 = COUPLING_X0 + COUPLING_LENGTH
COUPLING_STEP_X = COUPLING_X0 + 6.0  # 图纸六角段6，内部阶梯位置为参考假定；总长22
COUPLING_OD = 12.0
COUPLING_HEX_AF = 12.0
COUPLING_MOTOR_BORE = 4.0  # GIVEN 用户实物：4→8mm
COUPLING_AUGER_BORE = 8.0
COUPLING_MOTOR_LOCK = "radial_set_screw"  # GIVEN 用户确认：侧孔顶丝压紧电机轴
COUPLING_MOTOR_SET_X = COUPLING_X0 + 3.0  # ASSUMED 小端孔中心，图纸未标轴向位置
COUPLING_MOTOR_SET_D = 4.0  # ASSUMED 螺纹规格待核对；只画名义孔，不建螺纹
ESP32_BODY_L = 57.15
ESP32_TOTAL_L = 2495.63 * 0.0254  # 63.389，含天线端；不是官方62.74板
ESP32_W = 27.94
ESP32_PIN_PITCH = 2.54
ESP32_PIN_ROW_SPACING = 25.40
PCB_X0, PCB_X1 = -130.0, -50.0  # 默认6×8cm，80沿X
PCB_Y0, PCB_Y1 = -30.0, 30.0
PCB_Z = 15.0
PCB_T = 1.6  # ASSUMED

def cylinder(r, x0, x1, y=0, z=0):
    return cq.Solid.makeCylinder(r, x1-x0, cq.Vector(x0,y,z), cq.Vector(1,0,0))


def make_motor():
    rear = MOTOR_FACE_X - MOTOR_GEARBOX_LENGTH
    shape = cylinder(12.5, rear, MOTOR_FACE_X)
    shape = shape.fuse(cylinder(12.2, rear-MOTOR_BODY_TAIL_LENGTH, rear))
    shape = shape.fuse(cylinder(3.5, MOTOR_FACE_X, MOTOR_FACE_X+2.5))
    shaft = cylinder(2, MOTOR_FACE_X+2.5, MOTOR_FACE_X+SHAFT_TOTAL)
    shaft = shaft.cut(frame._box(MOTOR_FACE_X+SHAFT_TOTAL-8,
                                MOTOR_FACE_X+SHAFT_TOTAL, -3,3,1.5,3))
    shape = shape.fuse(shaft)
    # 支架电机孔在水平方向±8.5，孔深入电机内，不切在前方空气中。
    for y in (-8.5,8.5):
        shape = shape.cut(cylinder(1.5, MOTOR_FACE_X-4.5,MOTOR_FACE_X,y,0))
    return shape.clean()


def make_coupling(*, step_x=COUPLING_STEP_X):
    radius = COUPLING_HEX_AF/math.sqrt(3)
    vertices = [cq.Vector(COUPLING_X0, radius*math.cos(i*math.pi/3),
                         radius*math.sin(i*math.pi/3)) for i in range(6)]
    wire = cq.Wire.makePolygon(vertices, close=True)
    shape = cq.Solid.extrudeLinear(wire, [], cq.Vector(6,0,0))
    shape = shape.fuse(cylinder(6,COUPLING_X0+6,COUPLING_X1))
    shape = shape.cut(cylinder(2,COUPLING_X0,step_x))
    shape = shape.cut(cylinder(4,step_x,COUPLING_X1))
    # 电机端单侧径向顶丝孔，朝上对准D面；孔位和孔径仅作操作让位参考。
    shape = shape.cut(frame._cyl(COUPLING_MOTOR_SET_D/2,0,8,
                                COUPLING_MOTOR_SET_X,0))
    # 两侧M4顶丝孔，中心距螺旋端面5mm；不把顶丝作为永久实体压入轴。
    shape = shape.cut(frame._cyl(2, -8,8, COUPLING_X1-5,0))
    return shape.clean()


def electronics_envelopes():
    return {
        "pcb_reference": frame._box(PCB_X0,PCB_X1,PCB_Y0,PCB_Y1,PCB_Z,PCB_Z+PCB_T),
        "esp32_s3_reference": frame._box(-130,-130+ESP32_TOTAL_L,
                                        0,ESP32_W, PCB_Z+PCB_T+2.5, PCB_Z+PCB_T+15.5),
        "buck_reference": frame._box(-135,-75.31,-40.5,-13.83,33,51),
        "driver_reference": frame._box(-90,-65.3,-27,-6.1,16.6,29.6),
    }
