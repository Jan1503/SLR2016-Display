"""SLR2016-Display case: 3 mm wood and a red acrylic front.

The head is a stack of wooden frames: red acrylic in front, a wooden mask with a window over the displays
behind it, then frames around the board, a frame with a lip behind the board and the back. It leans back on
a wedge-shaped foot that holds the ESP32, the USB-C socket and, if wanted, a cell with an HW-775.
Run: python slr2016_case.py   -> sheets (SVG) and pictures in this folder.
World: x right, y to the back, z up; x = 0 is the middle, y = 0 the lower front edge of the foot."""
import math, os
from lasercase import *

# ---- measures to check before cutting -------------------------------------------------
T = 3.0                   # wood thickness (measure it!)
AT = 3.0                  # acrylic thickness
TILT = 10                 # the head leans back, degrees

PCB = (92, 134)           # board: width, height (measured)
PCB_T = 1.6               # board thickness
DISP_UP = 10.0            # front of the displays above the board's front face (measured, about)
REAR = 25.0               # behind the board: the two pin strips at its lower corners with Dupont plugs (2.5 + 14) and the
                          # bend of their wires (NOT measured)
DISP_WIN = (83, 101, 21)  # window over the displays: width, height, lower edge above the board's lower edge. The displays
                          # cover 81 x 99 mm from 22 mm up (measured), sideways in the middle (assumed); 1 mm of play
UCN = (52, 15, 8)         # UCN5833A in its socket (DIP-40): length, width, height; middle of the board, below the displays (height measured,
                          # place assumed). Everything outside the window must stay below the mask
PADS = 3                  # layers of the four pads behind the mask that press the board's free edges back: the displays then sit
                          # 2 mm behind the acrylic and the UCN5833A keeps 1 mm off the mask
PAD = (12, 8, 31)         # pad width, height, distance of its inner edge from the middle
LIP = 3                   # the frame behind the board reaches this far under its edge: keep pins and plugs off it
CLEAR = 0.5               # play around the board
WALL = 9                  # width of the frames around the board

FOOT_H = 45               # height of the foot at the front, along the slope
FOOT_D = 95               # depth of the foot on the table
CELL = (11, 57, 77)       # room for a cell: thickness, depth, width. 955465, 955565, 105575
USBC = (20, 14, 15)       # USB-C socket board: width, depth, distance of its two M2.5 holes (as in Phosphor)
USBC_HOLE = 2.9           # its holes: this far behind the front of the socket
HW775 = (25, 16, 19.9)    # charger board; middle of its button from the edge with the solder pads
KEY_HOLE = 4.5            # hole in the back for that button
ESP = (18, 23.5, 1.0)     # Waveshare ESP32-S3-Zero: width, length, board
# ---------------------------------------------------------------------------------------

a_ = math.radians(TILT)
sn, cs = math.sin(a_), math.cos(a_)
X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)
A = (0, sn, cs)                                   # up along the head
N = (0, cs, -sn)                                  # into the head, from its front
W = PCB[0] + 2 * CLEAR + 2 * WALL                 # outside width of head and foot
HH = PCB[1] + 2 * CLEAR + 2 * WALL                # height of the head
w2 = W / 2 - T                                    # half inner width of the foot
D = FOOT_D


def add3(p, q):
    return tuple(p[i] + q[i] for i in range(3))


def mul(v, k):
    return tuple(c * k for c in v)


def head_at(d):
    """Origin of a head layer whose front face lies d behind the front plane, on the foot."""
    return (add3(mul(A, FOOT_H), mul(N, d)), X, A, N)


def hexagon(x, y, turn=0):
    """Pocket for an M3 nut, a corner at the angle "turn"."""
    return [(x + 5.5 / math.sqrt(3) * math.cos(math.radians(turn + 60 * i)), y + 5.5 / math.sqrt(3) * math.sin(math.radians(turn + 60 * i))) for i in range(6)]


def arc(cx, cy, r, a0, a1, n=12):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


# ---- the head --------------------------------------------------------------------------
R = 5                                              # round top corners
TABS = [(40, 50)]                                  # tabs under the frames into the foot, x (and mirrored)
NOTCH = 38                                         # behind the board the frames are open at the bottom: the plugs sit at both lower
                                                   # corners, their wires go straight down into the foot. Half width


def head_outline(tabs=True, notch=None):
    """Outline seen from the front, counterclockwise. notch = (v0, ox, v1): the frame is open at the bottom in the
    middle into its opening (half width ox, from v0 to v1); the cables go down there."""
    k = W / 2
    top = arc(k - R, HH - R, R, 0, 90) + arc(-k + R, HH - R, R, 90, 180)
    if notch is None:
        steps = [(p + k, q + k, T) for p, q in TABS] + [(k - q, k - p, T) for p, q in TABS] if tabs else []
        return edge((-k, 0), (k, 0), steps) + [(k, 0)] + top
    v0, ox_, v1 = notch
    right = edge((NOTCH, 0), (k, 0), [(p - NOTCH, q - NOTCH, T) for p, q in TABS])
    left = edge((-k, 0), (-NOTCH, 0), [(k - q, k - p, T) for p, q in TABS])
    inner = [(-NOTCH, 0), (-NOTCH, v0), (-ox_, v0), (-ox_, v1), (ox_, v1), (ox_, v0), (NOTCH, v0)]
    return right + [(k, 0)] + top + left + inner


ox, ov0, ov1 = PCB[0] / 2 + CLEAR, WALL, WALL + PCB[1] + 2 * CLEAR       # opening for the board
pv0 = WALL + CLEAR                                                     # lower edge of the board
SCREWS = [(sx * (W / 2 - 4.5), v) for sx in (-1, 1) for v in (4.5, HH - 4.5)]

pcb_front = AT + T + PADS * T                                          # depth of the board's front face: on the pads
assert pcb_front - DISP_UP >= AT + 0.5, 'displays against the acrylic: fewer pads'
assert pcb_front - UCN[2] >= AT + T + 0.5, 'UCN5833A against the mask: more pads'
pcb_back = pcb_front + PCB_T
need = pcb_back + REAR
n_rings = math.ceil((need - AT - T) / T)
k_lip = math.ceil((pcb_back + 1 - AT - T) / T)                         # first frame at least 1 mm behind the board


def d_ring(k):
    return AT + T + k * T


d_back = d_ring(n_rings)

dw, dh, dv = DISP_WIN
win = rect(-dw / 2, pv0 + dv, dw / 2, pv0 + dv + dh, 1.5)
assert dw / 2 < ox and pv0 + dv > ov0 and pv0 + dv + dh < ov1, 'window outside the board'

acrylic = Part('front (acrylic)', head_outline(False), [circle(x, v, 3.4) for x, v in SCREWS], at=head_at(0), t=AT,
               color=(215, 25, 30), dummy=True)
mask = Part('mask', head_outline(False), [win] + [circle(x, v, 3.4) for x, v in SCREWS], at=head_at(AT), t=T)
rings = []
for k in range(n_rings):
    if k < k_lip:
        o, h = head_outline(), [rect(-ox, ov0, ox, ov1)]
    elif k == k_lip:
        o, h = head_outline(), [rect(-ox + LIP + CLEAR, ov0 + LIP + CLEAR, ox - LIP - CLEAR, ov1 - LIP - CLEAR)]
    else:
        o, h = head_outline(notch=(ov0, ox, ov1)), []
    if k == 0:
        h += [circle(x, v, 3.4) for x, v in SCREWS]
    elif k == 1:
        h += [hexagon(x, v) for x, v in SCREWS]                         # M3 nuts for the front
    rings.append(Part(f'frame {k + 1}', o, h, at=head_at(d_ring(k)), t=T))
vents = [slot(-43.5 + 12.4 * i, v, -40.5 + 12.4 * i, v + 22) for i in range(8) for v in (14, HH - 36)]
hback = Part('head back', head_outline(False), vents, at=head_at(d_back), t=T)
pb, pt = pv0 + PCB[1], pv0                                             # top and lower edge of the board
pad_at = [(sx, v) for sx in (-1, 1) for v in (pt + 2, pb - 2 - PAD[1])]
pads = [Part(f'pad {"BT"[v > pt + 50]}{"LR"[sx > 0]}{l + 1}',
             rect(sx * PAD[2] if sx > 0 else -PAD[2] - PAD[0], v, sx * PAD[2] + PAD[0] if sx > 0 else -PAD[2], v + PAD[1]),
             at=head_at(AT + T + l * T), t=T) for sx, v in pad_at for l in range(PADS)]
head = [mask, *pads, *rings, hback]

# ---- the foot --------------------------------------------------------------------------
ftop = (FOOT_H * sn, FOOT_H * cs)                  # front corner at the top, (y, z)
zb = (FOOT_H - sn * D) / cs                        # height at the back
d_end = (D - FOOT_H * sn) / cs                     # length of the top plate along the slope
v_front0 = T * sn / cs                             # lowest point of the front plate: its inner edge on the table
FLOOR_TABS = [(18, 34), (60, 76)]                  # y
FRONT_TABS = [(9, 19), (27, 37)]                   # v along the slope
TOP_TABS = [(48, 60), (72, 84)]                    # d along the slope (free of the head's slots)

side = (edge((0, 0), (D, 0), [(p, q, -T) for p, q in FLOOR_TABS]) + [(D, 0)]
        + edge((D, zb), ftop, [(d_end - q, d_end - p, -T) for p, q in TOP_TABS])
        + edge(ftop, (0, 0), [(FOOT_H - q, FOOT_H - p, -T) for p, q in FRONT_TABS]))
left = Part('side L', side, at=((-W / 2, 0, 0), Y, Z, X), t=T)
right = Part('side R', side, at=((w2, 0, 0), Y, Z, X), t=T)


def plate(v0, v1, tabs, xh=w2):
    """Plate between the sides, tabs out through them. v0 to v1 along the plate, tabs in the same measure."""
    return ([(-xh, v0)] + edge((xh, v0), (xh, v1), [(p - v0, q - v0, T) for p, q in tabs]) + [(xh, v1)]
            + edge((-xh, v1), (-xh, v0), [(v1 - q, v1 - p, T) for p, q in tabs]))


ring_d0, ring_d1 = d_ring(0), d_back
notch_d0 = d_ring(k_lip + 1)
top_holes = [r for p, q in TABS for r in (rect(p, ring_d0, q, ring_d1), rect(-q, ring_d0, -p, ring_d1))]   # the frames' tabs
top_holes += [rect(-NOTCH, notch_d0, NOTCH, d_back)]                                                    # cables
top = Part('top', plate(0, d_end, TOP_TABS), top_holes, at=(mul(A, FOOT_H - T), X, N, A), t=T)
front = Part('front', plate(v_front0, FOOT_H - T, FRONT_TABS), at=((0, 0, 0), X, A, N), t=T)
y_floor = (T + sn * T) / cs + 0.1

# boards on the floor at the back, seen from the front: USB-C socket and HW-775 on the left, ESP32 on the right
USB_X, HW_X, ESP_X = -30, -5, 26
yb = D - T                                          # inside of the back wall
usb_holes = [circle(USB_X + k * USBC[2] / 2, yb - 0.2 - USBC_HOLE, 2.7) for k in (-1, 1)]
floor = Part('floor', plate(y_floor, D, FLOOR_TABS), usb_holes, at=((0, 0, 0), X, Y, Z), t=T)

hw_y = yb - 1 - HW775[1]                            # front edge of the HW-775
base = Part('charger base', rect(-41, hw_y - 5, 8.5, yb - 0.5), usb_holes, at=((0, 0, T), X, Y, Z), t=T)
riser = Part('USB riser', rect(USB_X - 10, yb - 14.7, USB_X + 10, yb - 0.5), usb_holes, at=((0, 0, 2 * T), X, Y, Z), t=T)
stop = Part('stop HW-775', rect(HW_X - 10, hw_y - 5, HW_X + 10, hw_y - 0.1), at=((0, 0, 2 * T), X, Y, Z), t=T)
esp_y0 = yb - 0.3 - ESP[1]
esp_r = [Part(f'ESP32 riser {k + 1}', rect(ESP_X - 11, esp_y0 - 1, ESP_X + 11, yb - 0.5), at=((0, 0, T * (k + 1)), X, Y, Z), t=T) for k in range(2)]
usb_z = 3 * T + 1.6 + 1.6                           # middle of the power socket
esp_z = 3 * T + 1 + ESP[2] + 1.6                    # middle of the ESP32's socket: 1 mm of tape under the board
key = (HW_X - HW775[0] / 2 + HW775[2], 2 * T + 1 + 1.6 + 1.5)    # button: pads on the left seen from the front

c = 0.3                                             # play of the back wall
z_back_top = (FOOT_H - T - sn * D) / cs - c
BLOCK = 12
BSCREW = [(sx * (w2 - BLOCK / 2), T + 8) for sx in (-1, 1)]
bh = [rect(USB_X - 7, usb_z - 4.5, USB_X + 7, usb_z + 4.5, 2.5), rect(ESP_X - 7, esp_z - 4.5, ESP_X + 7, esp_z + 4.5, 2.5),
      circle(*key, KEY_HOLE)] + [circle(x, z, 3.4) for x, z in BSCREW]
back = Part('foot back', rect(-w2 + c, T + c, w2 - c, z_back_top), bh, at=((0, D, 0), X, Z, (0, -1, 0)), t=T)
blocks = [Part(f'block {"LR"[sx > 0]}{k + 1}', rect(sx * w2 - (BLOCK if sx > 0 else 0), T, sx * w2 + (0 if sx > 0 else BLOCK), T + 16),
               [circle(sx * (w2 - BLOCK / 2), T + 8, 3.4) if k == 0 else hexagon(sx * (w2 - BLOCK / 2), T + 8, 30)],
               at=((0, D - T * (k + 1), 0), X, Z, (0, -1, 0)), t=T) for sx in (-1, 1) for k in range(2)]

foot = [left, right, front, top, floor, back, base, riser, stop, *esp_r, *blocks]
wood = head + foot

# ---- stand-ins for what goes inside ---------------------------------------------------
gn, dk, mt = (30, 110, 60), (45, 45, 50), (190, 190, 195)
parts = [
    Part('[board]', rect(-PCB[0] / 2, pv0, PCB[0] / 2, pv0 + PCB[1]), at=head_at(pcb_front), t=PCB_T, color=gn, dummy=True),
    Part('[displays]', rect(-dw / 2 + 0.6, pv0 + dv + 0.6, dw / 2 - 0.6, pv0 + dv + dh - 0.6), at=head_at(pcb_front - DISP_UP), t=DISP_UP,
         color=(60, 20, 20), dummy=True),
    Part('[UCN5833A]', rect(-UCN[0] / 2, pt + (22 - UCN[1]) / 2, UCN[0] / 2, pt + (22 + UCN[1]) / 2), at=head_at(pcb_front - UCN[2]), t=UCN[2],
         color=(25, 25, 28), dummy=True),
    Part('[pins and plugs]', rect(-ox + LIP + 1, ov0 + LIP + 1, ox - LIP - 1, ov1 - LIP - 1), at=head_at(pcb_back), t=REAR, color=dk, dummy=True),
    Part('[cell]', rect(-CELL[2] / 2, 9, CELL[2] / 2, 9 + CELL[1], 2), at=((0, 0, T + 0.5), X, Y, Z), t=CELL[0], color=(205, 170, 70), dummy=True),
    Part('[ESP32]', rect(ESP_X - ESP[0] / 2, esp_y0, ESP_X + ESP[0] / 2, yb - 0.3), at=((0, 0, 3 * T + 1), X, Y, Z), t=ESP[2], color=(20, 20, 24), dummy=True),
    Part('[ESP32 socket]', rect(ESP_X - 4.5, yb - 7.5, ESP_X + 4.5, yb - 0.2), at=((0, 0, 3 * T + 1 + ESP[2]), X, Y, Z), t=3.2, color=mt, dummy=True),
    Part('[USB-C board]', rect(USB_X - 10, yb - 14.7, USB_X + 10, yb - 0.7, 1), at=((0, 0, 3 * T), X, Y, Z), t=1.6, color=(30, 90, 140), dummy=True),
    Part('[USB-C socket]', rect(USB_X - 4.5, yb - 7.5, USB_X + 4.5, yb - 0.2), at=((0, 0, 3 * T + 1.6), X, Y, Z), t=3.3, color=mt, dummy=True),
    Part('[USB-C plug]', rect(USB_X - 6.2, usb_z - 3.5, USB_X + 6.2, usb_z + 3.5, 2.5), at=((0, D + 22, 0), X, Z, (0, -1, 0)), t=21.9, color=dk, dummy=True),
    Part('[HW-775]', rect(HW_X - HW775[0] / 2, hw_y, HW_X + HW775[0] / 2, yb - 1), at=((0, 0, 2 * T + 1), X, Y, Z), t=5, color=(25, 25, 30), dummy=True),
    Part('[HW-775 button]', circle(*key, 2.5), at=((0, D + 1, 0), X, Z, (0, -1, 0)), t=2, color=(240, 240, 240), dummy=True),
] + [Part(f'[screw {i}]', circle(x, v, 5.5), at=head_at(-2.5), t=2.5, color=mt, dummy=True) for i, (x, v) in enumerate(SCREWS)]


def check_holes(sheet, gap=1.0):
    """Openings of a part must keep some wood between each other and to its edge."""
    for part, C in sheet.items:
        E = [np.array([(x1 + (x2 - x1) * t, y1 + (y2 - y1) * t) for (x1, y1), (x2, y2) in zip(c, c[1:] + c[:1])
                       for t in np.linspace(0, 1, 2 + int(math.dist((x1, y1), (x2, y2)) / 0.5))]) for c in C]
        box = [(e.min(0) - gap, e.max(0) + gap) for e in E]
        for i in range(len(E)):
            for j in range(i):
                if (box[i][0] < box[j][1]).all() and (box[j][0] < box[i][1]).all():
                    m = np.sqrt(((E[i][:, None] - E[j][None]) ** 2).sum(2)).min()
                    assert m > gap, f'{part.name}: only {m:.2f} mm of wood at {E[i].mean(0).round()}'


def acrylic_dxf(path):
    """The acrylic front for a cutting service: lines and true arcs and circles, mm, as seen from the front.
    Nominal size: the service cuts to the line, no kerf to add."""
    k = W / 2
    e = []
    line = lambda x0, y0, x1, y1: e.append(f'0\nLINE\n8\n0\n10\n{x0:.3f}\n20\n{y0:.3f}\n30\n0\n11\n{x1:.3f}\n21\n{y1:.3f}\n31\n0')
    arc_ = lambda x, y, r, a0, a1: e.append(f'0\nARC\n8\n0\n10\n{x:.3f}\n20\n{y:.3f}\n30\n0\n40\n{r:.3f}\n50\n{a0:.3f}\n51\n{a1:.3f}')
    line(-k, 0, k, 0)
    line(k, 0, k, HH - R)
    arc_(k - R, HH - R, R, 0, 90)
    line(k - R, HH, -k + R, HH)
    arc_(-k + R, HH - R, R, 90, 180)
    line(-k, HH - R, -k, 0)
    for x, v in SCREWS:
        e.append(f'0\nCIRCLE\n8\n0\n10\n{x:.3f}\n20\n{v:.3f}\n30\n0\n40\n1.700')
    out = ['0', 'SECTION', '2', 'HEADER', '9', '$ACADVER', '1', 'AC1009', '9', '$INSUNITS', '70', '4', '0', 'ENDSEC',
           '0', 'SECTION', '2', 'ENTITIES'] + e + ['0', 'ENDSEC', '0', 'EOF']
    with open(path, 'w', encoding='ascii', newline='\r\n') as f:
        f.write('\n'.join(out) + '\n')


if __name__ == '__main__':
    os.chdir(os.path.dirname(os.path.abspath(__file__)))
    print(f'head {W:.0f} x {HH:.0f} mm, {d_back + T:.0f} deep; {n_rings} frames, number {k_lip + 1} with the lip; foot {W:.0f} x {D:.0f}, '
          f'{ftop[1]:.0f} high at the front, {zb:.0f} at the back')
    everything = wood + parts + [acrylic]
    print('collisions:', collisions(everything, tol=0.5) or 'none')
    front_unit = {acrylic.name, mask.name} | {p.name for p in pads} | {p.name for p in parts if p.name.startswith('[screw')}
    out = []
    for d in range(2, 60, 5):                       # the front comes off, then the board comes out
        out += collisions(everything, shift={n_: mul(N, -d) for n_ in front_unit})
        out += collisions([p for p in everything if p.name not in front_unit],
                          shift={n_: mul(N, -d) for n_ in ('[board]', '[displays]', '[UCN5833A]', '[pins and plugs]')})
    for d in range(2, 40, 5):                       # the foot's back comes out with nothing on it
        out += collisions(everything, shift={back.name: (0, d, 0)})
    print('taking it apart:', out or 'free')

    frame_sheets = [Sheet(f'slr2016-{i + 1}') for i in range(math.ceil(len(rings) / 4))]
    s1 = frame_sheets[0]
    for i, sh in enumerate(frame_sheets):
        ps = rings[4 * i:4 * i + 4]
        for (x, y), p in zip(((2, 2), (161, 2), (2, 116), (161, 116)), ps):
            sh.add(p, x, y, turn=True)
    # small parts into the openings of the frames (cut first): free there are x0+14..x0+139, y0+14..y0+97
    for p, x, y, t in ((left, 16, 16, False), (right, 175, 16, False), (base, 16, 130, False), (riser, 70, 130, False),
                       (stop, 96, 130, False), (esp_r[0], 176, 130, False), (esp_r[1], 204, 130, False)):
        s1.add(p, x, y, turn=t)
    for k, p in enumerate(blocks):
        s1.add(p, 234 + 16 * k, 130)
    for k, p in enumerate(pads):
        s1.add(p, 16 + 15 * (k % 6), 165 + 12 * (k // 6))
    s3 = Sheet(f'slr2016-{len(frame_sheets) + 1}').add(mask, 2, 2, turn=True).add(hback, 161, 2, turn=True)
    s3.add(floor, 2, 116).add(top, 116, 116).add(front, 230, 116).add(back, 230, 163)
    s4 = Sheet('slr2016-acrylic').add(acrylic, 2, 2)
    sheets = frame_sheets + [s3]
    assert sorted(p.name for s in sheets for p, _ in s.items) == sorted(p.name for p in wood)
    for s in sheets + [s4]:
        s.check(); check_holes(s); s.svg(s.name + '.svg'); print(s.name, '%.0f x %.0f' % s.size())
    sheet_overview(sheets + [s4], 'slr2016-sheets.png')
    acrylic_dxf('slr2016-acrylic.dxf')
    paper([('Front: mask and acrylic, lay the board on the mask', [(mask, 12, 12), (acrylic, 140, 12)]),
           ('Frame with the lip, side and back of the foot', [(rings[k_lip], 12, 12), (left, 140, 12), (back, 140, 80)])],
          'slr2016-paper.pdf')
    up = (0, 0, 1)
    render(everything, 'slr2016-front.png', (0.45, -1, 0.35), up)
    render(everything, 'slr2016-back.png', (-0.5, 1, 0.45), up)
    ex = {acrylic.name: mul(N, -70), mask.name: mul(N, -45), back.name: (0, 70, 0), 'side R': (60, 0, 0)}
    ex.update({p.name: mul(N, -25) for p in parts if p.name in ('[board]', '[displays]', '[UCN5833A]', '[pins and plugs]')})
    ex.update({p.name: mul(N, -45) for p in pads})
    ex.update({p.name: mul(N, -90) for p in parts if p.name.startswith('[screw')})
    render(everything, 'slr2016-exploded.png', (0.9, -0.8, 0.55), up, explode=ex)
    render([p for p in foot + parts if p is not top and p.name not in ('[board]', '[displays]', '[UCN5833A]', '[pins and plugs]')
            and not p.name.startswith('[screw')], 'slr2016-foot.png', (-0.55, 0.9, 0.9), up)
