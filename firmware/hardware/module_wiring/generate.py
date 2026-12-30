#!/usr/bin/env python3
"""Generate an engineering wiring diagram, not a physical pin-location drawing."""
import csv
import html
from pathlib import Path

ROOT = Path(__file__).resolve().parent
W, H = 1800, 1160
parts = []


def text(x, y, value, size=23, color='#243548', anchor='start', bold=False):
    parts.append(f'<text x="{x}" y="{y}" font-size="{size}" fill="{color}" text-anchor="{anchor}" font-weight="{700 if bold else 400}">{html.escape(value)}</text>')


def rect(x, y, w, h, fill, stroke='#cbd5e1', radius=16):
    parts.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}" fill="{fill}" stroke="{stroke}" stroke-width="2"/>')


def dot(x, y, color='#334155', r=6):
    parts.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="{color}"/>')


def wire(points, group, color, description, width=6, dashed=False):
    coords = ' '.join(f'{x},{y}' for x, y in points)
    dash = ' stroke-dasharray="10 8"' if dashed else ''
    parts.append(f'<g class="wire" data-group="{group}" tabindex="0"><title>{html.escape(description)}</title>'
                 f'<polyline points="{coords}" fill="none" stroke="#fff" stroke-width="{width+6}" stroke-linejoin="round"/>'
                 f'<polyline points="{coords}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linejoin="round"{dash}/></g>')


red, blue, ground, purple, orange, brown = '#dc2626', '#2563eb', '#475569', '#7c3aed', '#ea580c', '#a16207'
parts.append(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" role="img" aria-labelledby="title desc" style="font-family:Noto Sans CJK SC,Noto Sans CJK JP,sans-serif">')
parts.append('<title id="title">小猫喂食器：现成模块接线图</title><desc id="desc">ESP32-S3-CAM开发板、12V转5V降压模块、DRV8871驱动模块、两线电机与喂食按钮。按端子名称接线，不表示实际针脚排列。</desc>')
rect(1, 1, W-2, H-2, '#f7f9fc', '#f7f9fc', 0)
text(60, 66, '小猫喂食器 · 现成模块接线图', 38, bold=True)
text(60, 110, '按实物端子丝印接线，确认开发板引出 IO1、IO42 和 IO14。', 23)
text(60, 147, '适用于支持 3.3V 逻辑的 IN1 / IN2 型 DRV8871 模块。12V 电机支路仅适用于额定 12V 的电机。', 21, '#a64b11')

rect(60, 190, 220, 190, '#fff1f2', '#e7a9ae')
text(170, 234, '① DC 电源输入', 25, anchor='middle', bold=True)
text(170, 298, '12V DC 适配器', 20, anchor='middle')
text(170, 329, '配套圆孔座引出两线', 19, anchor='middle')
text(170, 357, '核对中心正极', 18, '#a64b11', 'middle')

rect(620, 190, 360, 210, '#eaf1ff', '#98b6ef')
text(800, 234, '② 现成降压模块', 27, anchor='middle', bold=True)
text(800, 292, '12V → 5V', 30, '#1d4ed8', 'middle', True)
text(800, 371, '接 ESP32 前，先测输出为 5V', 19, '#1d4ed8', 'middle')

rect(1190, 190, 420, 290, '#e7f6ec', '#8bc9a2')
text(1400, 234, '③ ESP32-S3-CAM 开发板', 26, anchor='middle', bold=True)
text(1400, 300, '已有开发板，直接接接口', 22, anchor='middle')
text(1400, 371, '3V3 端本图不接电源', 20, '#15803d', 'middle')
text(1400, 431, '控制线只连接 GPIO', 20, anchor='middle')

rect(620, 565, 360, 250, '#f0eaff', '#bca2ea')
text(800, 613, '④ DRV8871 驱动模块', 25, anchor='middle', bold=True)
text(800, 675, '接 IN1 / IN2 型模块', 20, '#6d28d9', 'middle')
text(800, 717, '限流值须匹配电机', 20, anchor='middle')
text(800, 754, '模块需自带限流 / 去耦电路', 17, anchor='middle')

rect(1200, 610, 300, 185, '#fff3e7', '#efc49a')
text(1350, 645, '⑤ 减速电机', 25, anchor='middle', bold=True)
parts.append('<circle cx="1350" cy="705" r="34" fill="white" stroke="#a16207" stroke-width="3"/>')
text(1350, 716, 'M', 30, '#92400e', 'middle', True)
text(1350, 774, '只接电机的两根电源线', 18, anchor='middle')

rect(1570, 600, 180, 170, '#fce7f3', '#e5a4c6')
text(1660, 645, '⑥ 喂食按钮', 23, '#be185d', 'middle', True)
text(1660, 688, '常开、自复位', 19, anchor='middle')
text(1660, 728, '按住转 / 松开停', 18, anchor='middle')

# Common negative bus. Crossings without a dot do not connect.
wire([(170, 900), (1700, 900)], 'ground', ground, '公共GND接线汇合点。电机电流直接回电源负极，不经过ESP32小信号线。', 8)
for pts, desc in [([(170, 380), (170, 900)], '电源负极 → 公共GND'),
                  ([(620, 335), (550, 335), (550, 900)], '降压IN− → 公共GND'),
                  ([(980, 335), (1190, 335)], '降压OUT− → ESP32 GND'),
                  ([(1070, 335), (1070, 900)], '降压OUT−与ESP32 GND → 公共GND'),
                  ([(620, 700), (580, 700), (580, 900)], '驱动GND → 公共GND'),
                  ([(1660, 770), (1660, 900)], '按钮另一触点 → 公共GND')]:
    wire(pts, 'ground', ground, desc)

# Supply input with inline fuse and maintained switch.
wire([(280, 260), (310, 260)], 'power', red, '12V正极 → 保险丝座')
rect(310, 240, 75, 40, '#fff', red, 4)
text(347.5, 267, '保险丝', 18, red, 'middle')
wire([(385, 260), (420, 260)], 'power', red, '保险丝 → 总电源开关')
parts.append(f'<g class="wire" data-group="power"><title>保持型总电源开关，图示为断开。不是喂食按钮。</title><circle cx="420" cy="260" r="5" fill="white" stroke="{red}" stroke-width="3"/><path d="M420 260 L470 231 M477 260 L505 260" fill="none" stroke="{red}" stroke-width="5"/><circle cx="477" cy="260" r="5" fill="white" stroke="{red}" stroke-width="3"/></g>')
text(397, 310, '保险丝和开关按直流负载选型', 16, '#a64b11', 'middle')
wire([(505, 260), (620, 260)], 'power', red, '开关后12V → 降压IN+')
wire([(505, 260), (505, 625), (620, 625)], 'power', red, '开关后12V → 驱动VM/VIN（电机电源正极）')
dot(505, 260, red)
text(492, 449, '12V', 22, red, 'end', True)

# Output 5V has a removable positive lead; USB power requires opening it.
wire([(980, 260), (1060, 260)], 'power', blue, '降压OUT+ → 外部5V可拔接头')
rect(1060, 245, 60, 30, '#fff', blue, 4)
wire([(1120, 260), (1190, 260)], 'power', blue, '外部5V接头 → ESP32 5V/VCC（确认是5V输入端）')
text(1090, 220, '可拔 5V 接头', 19, blue, 'middle', True)
text(1090, 300, '插 USB 前断开', 18, blue, 'middle')
wire([(1250, 480), (1250, 520), (740, 520), (740, 565)], 'control', purple, 'ESP32 GPIO1 / IO1 → DRV8871 IN1：PWM启停/调速')
text(900, 502, 'GPIO1 → IN1 正转 PWM', 22, purple, 'middle', True)
wire([(1450, 480), (1450, 555), (850, 555), (850, 565)], 'control', purple, 'ESP32 GPIO42 / IO42 → DRV8871 IN2（反转 PWM，IN2 只接 GPIO42）')
text(1230, 580, 'GPIO42 → IN2 反转 PWM', 20, purple, 'middle', True)
wire([(1610, 400), (1660, 400), (1660, 600)], 'control', purple, 'ESP32 GPIO14 / IO14 → 按钮一个触点；固件内部上拉，按下接地')
text(1677, 490, 'GPIO14', 19, purple)
wire([(980, 650), (1200, 650)], 'motor', orange, '驱动OUT1 → 电机线A；不是GND')
wire([(980, 735), (1200, 735)], 'motor', brown, '驱动OUT2 → 电机线B；不是GND')
text(1135, 630, '电机线 A', 19, orange, 'middle')
text(1135, 772, '电机线 B', 19, brown, 'middle')

for x in (170, 550, 580, 1070, 1660):
    dot(x, 900, ground)
dot(1070, 335, ground)
text(1010, 942, 'GND = 公共负极 / 0V；黑色线相连。电机输出 OUT1、OUT2 都不能另接 GND。', 22, ground, 'middle', True)

# Connector labels deliberately name functions rather than physical pad numbers.
for x, y, label, color, anchor in [
    (295, 229, '+12V', red, 'start'), (145, 409, '− / GND', ground, 'end'),
    (637, 267, 'IN+', red, 'start'), (637, 342, 'IN−', ground, 'start'),
    (965, 267, 'OUT+', blue, 'end'), (965, 342, 'OUT−', ground, 'end'),
    (1207, 267, '5V / VCC*', blue, 'start'), (1207, 342, 'GND', ground, 'start'),
    (1268, 465, 'IO1', purple, 'start'), (1468, 465, 'IO42', purple, 'start'), (1594, 407, 'IO14', purple, 'end'),
    (637, 636, 'VM / VIN', red, 'start'), (637, 707, 'GND', ground, 'start'),
    (727, 552, 'IN1', purple, 'end'), (850, 545, 'IN2', purple, 'middle'),
    (965, 657, 'OUT1', orange, 'end'), (965, 742, 'OUT2', brown, 'end')]:
    text(x, y, label, 19, color, anchor, True)

rect(60, 980, 1680, 135, '#fff', '#cbd5e1', 12)
text(85, 1017, '读图：红 = 12V，蓝 = 5V，灰黑 = GND，紫 = 控制，橙 / 棕 = 电机两线。交叉无圆点 = 不连接。', 22, bold=True)
text(85, 1054, '* VCC 只有在实际开发板说明确认为 5V 输入时才接。严禁把 12V 接入 ESP32 的 5V、3V3 或 GPIO。', 20, '#a64b11')
text(85, 1089, '断电接线。确认 IN2 未接地再连 GPIO42。两路 PWM 为 0 时停止，运行中先停止再换向。', 20)
parts.append('</svg>')
svg = '\n'.join(parts)
(ROOT / '模块接线图.svg').write_text(svg)

page = '''<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>喂食器模块接线图</title><style>
body{margin:0;background:#e8edf3;font:16px system-ui,sans-serif;color:#243548}header{padding:16px 22px;background:white;position:sticky;top:0;z-index:1;box-shadow:0 1px 8px #0002}button{font:inherit;padding:8px 16px;margin:4px;border:1px solid #bac5d5;border-radius:8px;background:white;cursor:pointer}button[aria-pressed=true]{background:#243548;color:white}p{margin:6px 0}.drawing{min-width:1000px;max-width:1800px;margin:0 auto}main{overflow:auto}svg{display:block;width:100%;height:auto}.wire{transition:opacity .15s;cursor:help}.wire:hover{filter:drop-shadow(0 0 3px #8398bd)}@media print{header{display:none}.drawing{min-width:0}.wire{opacity:1!important}}
</style><header><strong>中文模块接线图</strong><p>点按钮突出显示对应线路；鼠标停在线上可查看接线说明。图示端子位置不代表实物针序。</p><nav aria-label="线路类型">'''
for group, name in [('all', '全部线路'), ('power', '12V / 5V 供电'), ('ground', '公共地线'), ('control', '按钮与控制'), ('motor', '电机两根线')]:
    page += f'<button data-mode="{group}" aria-pressed="{str(group == "all").lower()}">{name}</button>'
page += '</nav></header><main><div class="drawing">'+svg+'''</div></main><script>
document.querySelectorAll('button[data-mode]').forEach(b=>b.onclick=()=>{const mode=b.dataset.mode;document.querySelectorAll('button[data-mode]').forEach(x=>x.setAttribute('aria-pressed',x===b));document.querySelectorAll('.wire').forEach(w=>w.style.opacity=mode==='all'||w.dataset.group===mode?'1':'.12');});
</script></html>'''
(ROOT / '模块接线图.html').write_text(page)

connections = [
    ('电源', 'DC座正极', '保险丝→总开关→12V分线点', '红', '保险丝、开关额定值待按实际电机确定'),
    ('12V', '12V分线点', '降压模块 IN+', '红', '核对模块允许12V输入'),
    ('12V', '12V分线点', 'DRV8871 VM/VIN', '红', '本图仅在电机额定12V时使用'),
    ('GND', 'DC座负极', '公共GND分线点', '灰黑', '不是市电保护地'),
    ('GND', '降压模块 IN−', '公共GND', '灰黑', ''),
    ('GND', '降压模块 OUT−', '公共GND及ESP32 GND', '灰黑', '保证共地'),
    ('GND', 'DRV8871 GND', '公共GND', '灰黑', '电机大电流直接回电源负极'),
    ('5V', '降压模块 OUT+', '可拔5V接头→ESP32 5V输入', '蓝', '先测5V；接任一USB供电前拔开此正极线，保留地线'),
    ('控制', 'ESP32 GPIO1/IO1', 'DRV8871 IN1', '紫', 'GPIO编号不是排针序号'),
    ('控制', 'ESP32 GPIO42/IO42', 'DRV8871 IN2', '紫', '初始出粮方向 PWM，IN2 只接 GPIO42'),
    ('按钮', 'ESP32 GPIO14/IO14', '常开按钮触点A', '紫', '当前固件使用INPUT_PULLUP'),
    ('按钮', '常开按钮触点B', '公共GND', '灰黑', '按住运行、松开停止；不接5V或12V'),
    ('编码器', 'ESP32 GPIO21/IO21', '编码器 C1 / A 相（黄线）', '图外', '3.3V 逻辑'),
    ('编码器', 'ESP32 GPIO47/IO47', '编码器 C2 / B 相（绿线）', '图外', '3.3V 逻辑'),
    ('编码器', 'ESP32 3V3', '编码器 VCC（蓝线）', '图外', '以编码器丝印复核线序'),
    ('编码器', '公共GND', '编码器 GND（黑线）', '图外', '以编码器丝印复核线序'),
    ('电机', 'DRV8871 OUT1', '电机电源线A', '橙', '不能另接GND'),
    ('电机', 'DRV8871 OUT2', '电机电源线B', '棕', '转向反了，断电后对调两根电机线'),
]
with (ROOT / '逐根接线表.csv').open('w', encoding='utf-8-sig', newline='') as f:
    writer = csv.writer(f)
    writer.writerow(['类别', '从哪里', '接到哪里', '图中颜色', '备注'])
    writer.writerows(connections)

# Render engineering vector artwork with the system SVG renderer.
import gi
gi.require_version('Rsvg', '2.0')
from gi.repository import Rsvg
import cairo
handle = Rsvg.Handle.new_from_data(svg.encode())
viewport = Rsvg.Rectangle()
viewport.x, viewport.y, viewport.width, viewport.height = 0, 0, W, H
surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H)
handle.render_document(cairo.Context(surface), viewport)
surface.write_to_png(str(ROOT / '模块接线图.png'))
pdf = cairo.PDFSurface(str(ROOT / '模块接线图.pdf'), 842, 595)
ctx = cairo.Context(pdf)
ctx.translate(10, (595-822*H/W)/2)
viewport.width, viewport.height = 822, 822*H/W
handle.render_document(ctx, viewport)
pdf.finish()
print(ROOT / '模块接线图.html')
