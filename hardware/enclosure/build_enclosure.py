"""
Case of the Thermal Fusion Camera: head, front plate, back cover, sensor bar and grip. All five print without supports.

Run:  freecadcmd build_enclosure.py      (FreeCAD 1.1; writes .stl and .step for each part, and enclosure.FCStd, next to this file)

Two sets of axes are used:
  head frame    X = right, Y = up, Z = from the front face towards you. The front face is Z = 0.
  screen frame  x = right, y = up the screen, z = out of the screen. The screen leans back SCREEN_LEAN degrees.
"Left" and "right" are meant as you see them when you look at the screen.
All sizes in mm. Boards from other makers differ: measure yours and change the numbers below before you print.
"""
import math
import os
import re
import sys

import FreeCAD as App
import MeshPart
import Part
from FreeCAD import Vector as V

# --------- Shape ---------
SCREEN_LEAN = 35.0   # the screen leans back this far from vertical: hold the camera low and look down at it
GRIP_RAKE = 15.0     # grip angle, keeps the wrist straight
BROW = 40.0          # length of the flat top: room for the plugs on the main board's pins behind the sensor bar
R_CORNER = 10.0      # rounded corners of head and cover
WALL = 2.4
C_FRONT = 5.0        # 45 degree bevel around the front
C_BACK = 4.5         # 45 degree bevel around the back cover
BACK_DEPTH = 6.0     # depth of the back cover
BACK_T = 2.4         # thickness of the back cover at the screen

# --------- Screen: 4.0" ST7796S SPI module ---------
PCB_L, PCB_W, PCB_T = 108.04, 61.74, 1.6
HOLE_DX, HOLE_DY = 102.04, 54.90   # its four mounting holes
AA_L, AA_W = 83.52, 55.68          # the part of the glass that lights up
AA_FROM_HEADER_END = 15.12         # where that part starts, measured from the end with the 14 pins
LCD_STACK = 3.0                    # height of the glass above the board: 3.0 without touch, 4.05 with touch
PCB_GAP = 8.0                      # gap between the screen's board and the walls: makes the head big enough for the main board
WIN_MARGIN = 0.8

# --------- Sensor bar ---------
BAR_W, BAR_H, BAR_T = 96.0, 26.0, 4.5
BAR_Y_FROM_TOP = 20.5              # middle of the bar below the top of the front face
BAR_SCREW_X = 43.5
CAM_X, MLX_X = -11.0, 11.0         # night camera and heat sensor: 22 mm apart, so both see nearly the same
CAM_LENS_D = 10.0                  # front of the camera's lens
MLX_D = 9.6                        # hole for the heat sensor's metal can (the can measures 9.2)
IR_X = 35.0                        # the two infrared LEDs, this far left and right of the middle
IR_D = 5.2
# A ring behind each hole keeps the part straight and takes the hot glue. It ends where the part's board begins, so the lens and the
# can end flush with the bar's face.
CAM_COLLAR_H = 7.7 - WALL          # the lens stands 7.7 above its square block
MLX_COLLAR_H = 12.0 - WALL         # the can stands 12.0 above its board
MLX_RIM = 1.2                      # thin ring: the board's white plug sits close to the can
IR_COLLAR_H = 2.0

# --------- Grip: printed standing up ---------
# sections down the grip: (y, front, back, half width, squareness); front and back are measured from GRIP_Z0
GRIP_SECTIONS = [
    (0.0, 0.0, 27.0, 25.0, 4.0),       # top: spreads out under the head
    (-7.0, -1.05, 27.65, 19.5, 3.4),
    (-13.0, -1.55, 27.95, 16.0, 3.0),  # neck: the slimmest place, with the trigger button for the thumb
    (-30.0, -2.85, 30.95, 16.8, 2.6),
    (-50.0, -3.85, 33.75, 17.6, 2.5),  # palm swell
    (-72.0, -2.25, 31.95, 16.8, 2.5),
    (-90.0, -1.05, 30.55, 16.6, 2.6),
    (-101.0, -3.05, 31.95, 18.5, 2.8),  # rest for the little finger
    (-105.5, -3.55, 32.45, 19.5, 3.0),
    (-107.5, -2.05, 30.95, 18.0, 3.0),  # rounded base
]
GRIP_FROM_BACK = 32.7              # front of the grip's top, measured forward from the lower back edge of the head
EGG = 0.06                         # the palm side is this much wider than the finger side
HOLLOW_W, HOLLOW_D = 22.5, 20.5    # hollow inside the grip: room for the trigger button and its wires
HOLLOW_BOTTOM = -99.5
HOLLOW_C = 13.25                   # middle of the hollow, measured from GRIP_Z0
TRIG_Y = -13.0                     # height of the trigger button on the neck
BTN_D = 12.2                       # hole for a 12 mm push button
CORD_Y, CORD_D = -103.5, 4.2       # small hole through the base of the grip, for a cord
RIB_Y = (-26.0, -92.0, 5.5)        # fine ribs on the finger side: first, last, spacing
RIB_DEPTH, RIB_W, RIB_REACH = 0.7, 1.1, 17.0
JOINT_T = 5.0                      # thickness of the head's floor where the grip hooks in
JOINT_HALF = 15.0                  # half width of the dovetail at the outside (it grows by 45 degrees inwards)

# --------- Button, openings and boards in the head ---------
PWR_X, PWR_Z = -38.5, 22.0         # on/off button in the top wall, left
TP_X = -37.0                       # TP4056 charger: upright on a pad behind the front, its USB-C through the floor
TP_L, TP_W = 25.5, 17.0            # its board measures 25.1 x 16.9 with the USB-C socket
TP_PAD_H = 5.0
TP_PCB_T = 0.7                     # thickness of its board
TP_SLOT_W, TP_SLOT_H = 14.0, 9.0   # hole for the charging cable: room for a thick plug
MB_USB_SLOT = (-25.5, 25.5, 9.0, 21.0)       # hole in the floor under the main board's two USB-C sockets: x0, x1, z0, z1
BOOST_PAD = (40.0, 20.0, 18.0, 37.5, 2.6)    # pad for the booster (36.7 x 17.1 x 6.1) on the floor, right: x0, z0, x length, z depth, height
FP_SCREWS = [(sx * 56.0, y) for sx in (-1, 1) for y in (8.0, None)]   # screws of the front plate (None = the upper ones, worked out below)

# --------- Styling ---------
FIN_Y = (28.0, 32.0, 36.0, 40.0, 44.0)   # fine grooves along both sides of the head
FIN_W, FIN_DEPTH = 1.6, 0.8
BAR_R = 6.0                        # rounded ends of the sensor bar
LABEL = "THERMAL FUSION"           # name on the front plate, "" for none
LABEL_H, LABEL_Y = 8.0, 18.0
LABEL_DEPTH = 0.6                  # 3 layers of 0.2: the letters are printed in a second colour, flush with the face (front_plate_label)
FONTS = ("arialbd.ttf", "segoeuib.ttf", "arial.ttf")
FONT_DIR = "C:/Windows/Fonts/"     # another system: put the folder with your fonts here

# --------- Screws: M3, straight into the plastic ---------
PILOT_D = 2.6
CLEAR_D = 3.4
POST_IN = 3.6
PILOT_DEPTH = 7.0

# --------- Worked out from the numbers above ---------
SIN, COS = math.sin(math.radians(SCREEN_LEAN)), math.cos(math.radians(SCREEN_LEAN))
RAKE = math.tan(math.radians(GRIP_RAKE))
HW = PCB_L + 2 * (PCB_GAP + WALL)  # width of head and cover
HH = PCB_W + 2 * (PCB_GAP + WALL)  # height of the cover, along the screen
H_F = HH * COS                     # height of the front face
Z_D = BROW + HH * SIN              # depth of the head at the floor
GRIP_Z0 = Z_D - GRIP_FROM_BACK     # where the front of the grip's top sits under the head
JOINT_Z0 = GRIP_Z0 - 0.2           # front end of the dovetail slot
C_IN = 0.586 * WALL                # how much smaller a bevel is on the inside of a wall
# heights in the screen frame (z = 0 is where head and cover meet)
S_TOP = BACK_DEPTH
S_PLATE = BACK_DEPTH - BACK_T      # inside face of the cover
S_PCB_TOP = S_PLATE - 0.2 - LCD_STACK
S_PCB = S_PCB_TOP - PCB_T          # the screen's board rests here
HOLES = [(sx * HOLE_DX / 2, HH / 2 + sy * HOLE_DY / 2, sx, sy) for sx in (-1, 1) for sy in (-1, 1)]
BAR_YC = H_F - BAR_Y_FROM_TOP
GRIP_BOTTOM = GRIP_SECTIONS[-1][0]
FP_SCREWS = [(x, y if y is not None else H_F - 9.0) for x, y in FP_SCREWS]
BAR_POCKET_Z = WALL + BAR_T + 0.8  # the screen's upper posts are cut back to here, so the ends of the bar pass from the front
SPLIT_Z = WALL + C_FRONT - C_IN    # joint of head and front plate: where the inside bevel ends


# --------------------------- basic shapes ---------------------------
def rounded_rect(half_w, y0, y1, r, squash=1.0, z=0.0):
    """Rectangle with rounded corners, as a closed wire. squash < 1 flattens the corners in Y:
    that is how the leaning outline of the cover looks when seen straight from the front."""
    ry, quarter = r * squash, math.pi / 2
    arcs = []
    for cx, cy, u in ((half_w - r, y0 + ry, -quarter), (half_w - r, y1 - ry, 0.0),
                      (r - half_w, y1 - ry, quarter), (r - half_w, y0 + ry, 2 * quarter)):
        c = V(cx, cy, z)
        if squash == 1.0:
            arcs.append(Part.ArcOfCircle(Part.Circle(c, V(0, 0, 1), r), u, u + quarter))
        else:
            arcs.append(Part.ArcOfEllipse(Part.Ellipse(c, r, ry), u, u + quarter))
    edges = []
    for i, arc in enumerate(arcs):
        edges.append(arc.toShape())
        edges.append(Part.makeLine(arc.EndPoint, arcs[(i + 1) % 4].StartPoint))
    return Part.Wire(edges)


def round_prism(half_w, y0, y1, r, z0, z1, squash=1.0):
    return Part.Face(rounded_rect(half_w, y0, y1, r, squash, z0)).extrude(V(0, 0, z1 - z0))


def front_prism(inset, z0, z1):
    """outline of the head seen from the front (head frame), made smaller by inset"""
    return round_prism(HW / 2 - inset, inset, H_F - inset, R_CORNER - inset, z0, z1, COS)


def cover_prism(inset, z0, z1):
    """the same outline in the screen frame"""
    return round_prism(HW / 2 - inset, inset, HH - inset, R_CORNER - inset, z0, z1)


def box(x0, y0, z0, x1, y1, z1):
    return Part.makeBox(abs(x1 - x0), abs(y1 - y0), abs(z1 - z0), V(min(x0, x1), min(y0, y1), min(z0, z1)))


def cyl_z(x, y, z0, z1, d):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, y, z0), V(0, 0, 1))


def cyl_y(x, z, y0, y1, d):
    return Part.makeCylinder(d / 2, y1 - y0, V(x, y0, z), V(0, 1, 0))


def cone_z(x, y, z0, d0, z1, d1):
    return Part.makeCone(d0 / 2, d1 / 2, abs(z1 - z0), V(x, y, z0), V(0, 0, 1 if z1 > z0 else -1))


def drop_z(x, y, z0, z1, d, top):
    """hole along Z with a 45 degree roof up to `top` above its centre, flat there: it prints standing up without a sagging ceiling"""
    r = d / 2
    k = r * math.sqrt(0.5)                       # where the 45 degree lines touch the circle
    w = max(k - (top - k), 0.3)
    roof = Part.Face(poly_wire([(x - k, y + k), (x + k, y + k), (x + w, y + top), (x - w, y + top)], min(z0, z1)))
    return cyl_z(x, y, z0, z1, d).fuse(roof.extrude(V(0, 0, abs(z1 - z0))))


def poly_wire(pts, z=0.0):
    p = [V(x, y, z) for x, y in pts]
    return Part.makePolygon(p + [p[0]])


def chamfer_at_z(shape, z, size):
    edges = [e for e in shape.Edges if all(abs(v.Z - z) < 1e-6 for v in e.Vertexes)]
    return shape.makeChamfer(size, edges)


def place(shape):
    """screen frame -> head frame"""
    s = shape.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), -SCREEN_LEAN)
    s.translate(V(0, 0, Z_D))
    return s


def to_head(x, y, z):
    return x, y * COS + z * SIN, Z_D - y * SIN + z * COS


def behind(z):
    """everything behind the plane z of the screen frame, as a solid in the head frame"""
    return place(box(-300, -300, -500, 300, 400, z))


def joint_room(gap):
    """Space the grip's joint may fill at the back of the head: clear of the screen's board and the parts on its back,
    but still reaching the lower wall of the cover, which locks the grip in."""
    deep = behind(S_PCB - 3.4 - gap)
    ledge = place(box(-300, -300, -500, 300, WALL + 1.0, -gap))
    return deep.fuse(ledge)


def dovetail(half, y0, y1, z0, z1):
    """profile of slot and tongue: straight below Y = 0, then 45 degrees wider up to y1"""
    p = [V(-half, y0, z0), V(half, y0, z0), V(half, 0, z0), V(half + y1, y1, z0), V(-half - y1, y1, z0), V(-half, 0, z0)]
    return Part.Face(Part.makePolygon(p + [p[0]])).extrude(V(0, 0, z1 - z0))


def label_cut():
    """the name for the front plate (mirrored, so that it reads correctly from the front)"""
    if not LABEL:
        return []
    names = (FONTS,) if isinstance(FONTS, str) else FONTS    # a single name counts, too
    font = next((f for f in names if os.path.exists(os.path.join(FONT_DIR, f))), None)
    if not font:
        raise SystemExit("No font for the name on the front plate: none of %s lies in %s. Set FONTS and FONT_DIR, "
                         "or set LABEL to \"\" for a plate without a name." % (", ".join(names), FONT_DIR))
    try:
        letters = []
        for wires in Part.makeWireString(LABEL, os.path.join(FONT_DIR, ""), font, LABEL_H, 0):
            faces = sorted((Part.Face(w) for w in wires), key=lambda f: -f.Area)
            if not faces:
                continue
            shape = faces[0]
            for f in faces[1:]:                      # the holes in letters like A, R, O
                shape = shape.cut(f) if shape.common(f).Area > 1e-6 else shape.fuse(f)
            letters.append(shape.extrude(V(0, 0, LABEL_DEPTH + 0.01)))
        text = Part.makeCompound(letters)
        b = text.BoundBox
        text.translate(V(-(b.XMin + b.XMax) / 2, LABEL_Y - (b.YMin + b.YMax) / 2, -0.01))
        return [text.mirror(V(0, 0, 0), V(1, 0, 0))]
    except Exception as err:
        print("label skipped:", err)
        return []


# --------------------------- head and front plate ---------------------------
def build_head():
    """The front wall is a plate of its own: the sensor bar with the main board behind it goes in from the front.
    The bar sits in the plate, the plate is screwed onto the head with 4 screws."""
    envelope = chamfer_at_z(front_prism(0, 0, 200).common(behind(0)), 0, C_FRONT)
    cavity = chamfer_at_z(front_prism(WALL, WALL, 200), WALL, C_FRONT - C_IN)
    shell = envelope.cut(cavity)

    add, cut, plate_add, plate_cut = [], [], [], []

    # corner posts: the screen's board rests on them, the screws of the back cover go into them
    for hx, hy, sx, sy in HOLES:
        _, yh, zh = to_head(hx, hy, S_PCB)
        y0, y1 = (-1, yh + POST_IN) if sy < 0 else (yh - POST_IN - PILOT_DEPTH * SIN, H_F + 1)
        post = box(hx - sx * POST_IN, y0, 0, sx * HW / 2, y1, 200).common(behind(S_PCB))
        if sy < 0:
            # the lower posts hang from the walls as 45 degree brackets and leave room below for the screen's wires
            zl = zh - 14.0
            p = [V(-100, -5, -10), V(-100, 40, -10), V(-100, 40, zl + 40), V(-100, -5, zl - 5)]
            post = post.cut(Part.Face(Part.makePolygon(p + [p[0]])).extrude(V(200, 0, 0)))
        else:
            # the upper posts are cut back at the front, so that the ends of the bar slide in
            post = post.cut(box(-BAR_W / 2 - 0.8, BAR_YC - BAR_H / 2 - 0.8, -1, BAR_W / 2 + 0.8, H_F + 1, BAR_POCKET_Z))
        add.append(post)
        cut.append(place(cyl_z(hx, hy, S_PCB - PILOT_DEPTH, S_PCB + 0.1, PILOT_D)))

    # front plate: 4 screws, the upper ones into the upper posts, the lower ones into two corner blocks
    for sx in (-1, 1):
        add.append(box(sx * 49.5, 0, 0, sx * HW / 2, 14.0, WALL + 12.0))
    for x, y in FP_SCREWS:
        cut.append(cyl_z(x, y, SPLIT_Z - 0.1, SPLIT_Z + 11.0, PILOT_D))
        plate_add.append(cyl_z(x, y, WALL - 0.1, SPLIT_Z, 7.0))                 # boss: the screw clamps the plate to the head
        plate_cut.append(cyl_z(x, y, -0.1, SPLIT_Z + 0.1, CLEAR_D))

    # front plate: window for the lenses (the bar sits behind it), with a ledge under the bar so that it can't slide down
    plate_cut.append(box(-BAR_SCREW_X + 4.5, BAR_YC - BAR_H / 2 + 3.2, -0.1, BAR_SCREW_X - 4.5, BAR_YC + BAR_H / 2 - 3.2, WALL + 0.1))
    plate_add.append(box(-40.0, BAR_YC - BAR_H / 2 - 1.5, WALL - 0.1, 40.0, BAR_YC - BAR_H / 2 - 0.3, WALL + 2.0))
    for sx in (-1, 1):                                                       # side stops centre the bar in the window
        plate_add.append(box(sx * (BAR_W / 2 + 0.3), BAR_YC - BAR_H / 2, WALL - 0.1, sx * (BAR_W / 2 + 1.5), BAR_YC - 1.0, WALL + 2.0))

    # joint for the grip: a thick floor with a dovetail slot, open at the back. It starts 4 mm in front of the slot, so the
    # floor under the main board stays thin for the USB-C hole
    zj = JOINT_Z0 - 4
    jw = JOINT_HALF + JOINT_T + 5
    ramp = Part.Face(Part.makePolygon([V(-jw, WALL, zj - (JOINT_T - WALL)), V(-jw, JOINT_T, zj), V(-jw, WALL, zj), V(-jw, WALL, zj - (JOINT_T - WALL))])).extrude(V(2 * jw, 0, 0))
    add.append(box(-jw, 0, zj, jw, JOINT_T, 200).fuse(ramp).common(joint_room(0)))      # with a 45 degree ramp in front: prints without support
    cut.append(dovetail(JOINT_HALF, -0.5, JOINT_T + 0.1, JOINT_Z0, 200))

    # on/off button in the top wall
    cut.append(cyl_y(PWR_X, PWR_Z, H_F - WALL - 0.5, H_F + 0.5, BTN_D))

    # charger: pad behind the front, USB-C through the floor; the rib that takes the push of the cable is on the front plate
    add.append(box(TP_X - TP_W / 2, WALL - 0.1, 0, TP_X + TP_W / 2, WALL + 20, WALL + TP_PAD_H))
    plate_add.append(box(TP_X - TP_W / 2, WALL + TP_L + 0.5, WALL - 0.1, TP_X + TP_W / 2, WALL + TP_L + 2.0, WALL + TP_PAD_H + 6))
    zc = WALL + TP_PAD_H + 1.0 + TP_PCB_T + 1.6     # pad + tape + board + half the socket
    # reaches 1.5 past the floor, so that the plug can't catch the lower corner of the pad
    cut.append(box(TP_X - TP_SLOT_W / 2, -0.5, zc - TP_SLOT_H / 2, TP_X + TP_SLOT_W / 2, WALL + 1.5, zc + TP_SLOT_H / 2))

    # hole in the floor under the main board's USB-C sockets
    ux0, ux1, uz0, uz1 = MB_USB_SLOT
    cut.append(box(ux0, -0.5, uz0, ux1, WALL + 0.5, uz1))

    # booster: low pad on the floor (foam tape, blue block up)
    bx, bz, bl, bd, bh = BOOST_PAD
    add.append(box(bx, 0, bz, bx + bl, WALL + bh, bz + bd))
    add.append(Part.Face(Part.makePolygon([V(bx, WALL, bz - bh), V(bx, WALL + bh, bz), V(bx, WALL, bz), V(bx, WALL, bz - bh)])).extrude(V(bl, 0, 0)))

    # styling: fine grooves along the sides, the name on the front plate
    for y in FIN_Y:
        for sx in (-1, 1):
            cut.append(box(sx * (HW / 2 - FIN_DEPTH), y - FIN_W / 2, -1, sx * (HW / 2 + 1), y + FIN_W / 2, 200))
    plate_cut += label_cut()

    full = shell.fuse(add).common(envelope).cut(cut)                        # trims whatever would poke through the outside
    head = full.common(box(-300, -300, SPLIT_Z, 300, 300, 400)).removeSplitter()
    plate = shell.common(box(-300, -300, -1, 300, 300, SPLIT_Z)).fuse(plate_add).common(envelope).cut(plate_cut).removeSplitter()
    return head, plate


# --------------------------- back cover (screen frame) ---------------------------
def build_back():
    envelope = chamfer_at_z(cover_prism(0, 0, S_TOP), S_TOP, C_BACK)
    hollow = chamfer_at_z(cover_prism(WALL, -1, S_PLATE), S_PLATE, C_BACK - C_IN)
    back = envelope.cut(hollow)

    add, cut = [], []

    # window for the screen with a 45 degree bevel
    x0 = -PCB_L / 2 + AA_FROM_HEADER_END - WIN_MARGIN
    x1 = x0 + AA_L + 2 * WIN_MARGIN
    y0 = HH / 2 - AA_W / 2 - WIN_MARGIN
    y1 = HH / 2 + AA_W / 2 + WIN_MARGIN
    cut.append(box(x0, y0, S_PLATE - 0.1, x1, y1, S_TOP + 0.1))
    bevel = 1.4

    def rect(grow, z):
        return poly_wire([(x0 - grow, y0 - grow), (x1 + grow, y0 - grow), (x1 + grow, y1 + grow), (x0 - grow, y1 + grow)], z)

    cut.append(Part.makeLoft([rect(0, S_TOP - bevel), rect(bevel + 0.01, S_TOP + 0.01)], True))

    # spacers: they clamp the screen's board, so the screws never squeeze the glass
    for hx, hy, _, _ in HOLES:
        add.append(cyl_z(hx, hy, S_PCB_TOP, S_PLATE + 0.1, 6.4))
        cut.append(cyl_z(hx, hy, S_PCB_TOP - 0.1, S_TOP + 0.1, CLEAR_D))

    return back.fuse(add).cut(cut).removeSplitter()


# --------------------------- sensor bar ---------------------------
def build_bar():
    """Holds the night camera, the heat sensor and the two infrared LEDs. Built with its face on Z = 0, as it is printed.
    Every part is pushed into a round hole from behind and fixed with hot glue at the ring."""
    front = WALL
    shell = chamfer_at_z(round_prism(BAR_W / 2, -BAR_H / 2, BAR_H / 2, BAR_R, 0, BAR_T), 0, 2.0)
    inner_x = BAR_SCREW_X - 3.5                       # the ends stay solid
    shell = shell.cut(box(-inner_x, -BAR_H / 2 + WALL, front, inner_x, BAR_H / 2 - WALL, BAR_T + 1))

    add, cut = [], []
    for x, d, rim, height in ((CAM_X, CAM_LENS_D + 0.4, 1.6, CAM_COLLAR_H), (MLX_X, MLX_D, MLX_RIM, MLX_COLLAR_H),
                              (-IR_X, IR_D, 1.2, IR_COLLAR_H), (IR_X, IR_D, 1.2, IR_COLLAR_H)):
        add.append(cyl_z(x, 0, front - 0.1, front + height, d + 2 * rim))
        cut.append(cyl_z(x, 0, -0.1, front + height + 0.1, d))
        cut.append(cone_z(x, 0, -0.01, d + 2 * rim, rim, d))          # 45 degree countersink
    for sx in (-1, 1):
        cut.append(cyl_z(sx * BAR_SCREW_X, 0, BAR_T - 3.8, BAR_T + 0.1, PILOT_D))
    s = shell.fuse(add).cut(cut).removeSplitter()
    s.translate(V(0, BAR_YC, -BAR_T))
    return s


def bar_inside():
    """the bar in its place: face against the inside of the front plate, rings into the head"""
    s = build_bar()
    s.translate(V(0, 0, BAR_T + WALL))
    s.rotate(V(0, BAR_YC, 0), V(0, 0, 1), 180)
    return s


# --------------------------- grip ---------------------------
def grip_stations():
    return [(y, GRIP_Z0 + f - y * RAKE, GRIP_Z0 + b - y * RAKE, a, n) for y, f, b, a, n in GRIP_SECTIONS]


def grip_section(y, zf, zb, a, n, count=48):
    """one cross-section: a rounded shape, a little wider on the palm side"""
    zc, b = (zf + zb) / 2, (zb - zf) / 2
    pts = []
    for k in range(count):
        t = 2 * math.pi * k / count
        c, s = math.cos(t), math.sin(t)
        cx = math.copysign(abs(c) ** (2 / n), c)
        sz = math.copysign(abs(s) ** (2 / n), s)
        pts.append(V(a * cx * (1 + EGG * sz), y, zc + b * sz))
    curve = Part.BSplineCurve()
    curve.interpolate(pts, PeriodicFlag=True)
    return Part.Wire(curve.toShape())


def grip_loft(shrink=0.0):
    wires = [grip_section(y, zf + shrink, zb - shrink, a - shrink, n) for y, zf, zb, a, n in grip_stations()]
    skin = Part.makeLoft(wires, True, False)
    if skin.Volume < 0:
        skin.reverse()
    return skin, wires


def raked(shape):
    """leans a straight shape back with the grip"""
    m = App.Matrix()
    m.A32 = -RAKE
    return shape.transformGeometry(m)


def grip_ribs(skin):
    """ribs on the finger side only; the palm side stays smooth"""
    first, last, step = RIB_Y
    slabs = []
    y = first
    while y >= last:
        slabs.append(box(-40, y - RIB_W / 2, -20, 40, y + RIB_W / 2, GRIP_Z0 + RIB_REACH - y * RAKE))
        y -= step
    rind = skin.cut(grip_loft(RIB_DEPTH)[0])
    return rind.common(slabs[0].fuse(slabs[1:]))


def build_grip():
    skin, wires = grip_loft()

    # tongue that slides into the dovetail slot of the head (0.2 mm play); the back cover closes behind it
    tongue = dovetail(JOINT_HALF - 0.2, -1.0, JOINT_T, JOINT_Z0 + 0.2, 200).common(joint_room(0.25))

    # the hollow, open at the top, leaning with the grip, with a groove for wires on the palm side
    zc = GRIP_Z0 + HOLLOW_C
    hollow = Part.makeBox(HOLLOW_W, JOINT_T + 1 - HOLLOW_BOTTOM, HOLLOW_D, V(-HOLLOW_W / 2, HOLLOW_BOTTOM, zc - HOLLOW_D / 2))
    hollow = raked(hollow.makeFillet(3.0, [e for e in hollow.Edges if abs(e.Vertexes[0].Y - e.Vertexes[1].Y) > 1]))
    groove = raked(box(-2.5, HOLLOW_BOTTOM, zc + HOLLOW_D / 2 - 0.5, 2.5, TRIG_Y - 8, zc + HOLLOW_D / 2 + 2.5))
    sides = [f for f in skin.Faces if f.Surface.__class__.__name__ != "Plane"]
    wall = min(f.distToShape(hollow)[0] for f in sides)

    # trigger button on the thumb side, with a flat seat for its rim
    z_trig = GRIP_Z0 + GRIP_SECTIONS[2][2] - TRIG_Y * RAKE
    cut = [
        hollow, groove, grip_ribs(skin),
        drop_z(0, TRIG_Y, zc - TRIG_Y * RAKE, z_trig + 8, BTN_D, 7.0),
        cyl_z(0, TRIG_Y, z_trig - 1.5, z_trig + 8, 16.5),
        Part.makeCylinder(CORD_D / 2, 80, V(-40, CORD_Y, zc - CORD_Y * RAKE), V(1, 0, 0)),     # hole for a cord
    ]
    grip = skin.fuse(tongue).cut(cut).removeSplitter()
    girth = {int(s[0]): round(w.Length) for s, w in zip(GRIP_SECTIONS, wires)}
    print("grip: thinnest wall %.1f mm, distance around at each height %s" % (wall, girth))
    return grip


def grip_for_print(grip):
    s = grip.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), 90)             # stands on its base
    s.translate(V(0, 0, -GRIP_BOTTOM))
    s.rotate(V(0, 0, 0), V(0, 0, 1), 90)             # leans along X: on a printer whose bed moves in Y, the jerks of the bed rock it less
    return s


# --------------------------- output ---------------------------
def report(name, shape):
    b = shape.BoundBox
    print("%-5s valid=%s solids=%d size=%.1f x %.1f x %.1f mm volume=%.1f cm3" % (
        name, shape.isValid(), len(shape.Solids), b.XLength, b.YLength, b.ZLength, shape.Volume / 1000))


NO_TIME = re.compile(r"'\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d'")


def export(shape, path):
    MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.05, AngularDeflection=0.26, Relative=False).write(path + ".stl")
    shape.exportStep(path + ".step")
    # The time of the export is taken out, so that the same design always gives the same file.
    with open(path + ".step", encoding="latin-1", newline="") as f:
        text = f.read()
    with open(path + ".step", "w", encoding="latin-1", newline="") as f:
        f.write(NO_TIME.sub("'1970-01-01T00:00:00'", text, count=1))


def flipped(shape, z_bed):
    """turns a part over, so that the face at z_bed lies on the print bed"""
    s = shape.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), 180)
    s.translate(V(0, 0, z_bed))
    return s


def main():
    here = globals().get("__file__") or next((a for a in sys.argv if a.endswith(".py")), "")
    out = os.path.dirname(os.path.abspath(here)) if here else os.getcwd()

    (head, plate), back, bar, grip = build_head(), build_back(), build_bar(), build_grip()
    back_on = place(back)
    for name, shape in (("head", head), ("plate", plate), ("back", back), ("bar", bar), ("grip", grip)):
        report(name, shape)

    # check of the fit: nothing may overlap (every number 0.0), and the screen's board must drop in
    pcb = place(box(-PCB_L / 2, WALL + PCB_GAP, S_PCB, PCB_L / 2, HH - WALL - PCB_GAP, S_PCB_TOP))
    parts = place(box(-PCB_L / 2 + 8, WALL + PCB_GAP, S_PCB - 3.0, PCB_L / 2 - 8, HH - WALL - PCB_GAP, S_PCB))
    bar_in = bar_inside()
    print("overlaps in mm3: grip/head %.1f, grip/cover %.1f, cover/head %.1f, plate/head %.1f, plate/grip %.1f, bar/head %.1f, bar/plate %.1f, "
          "screen/head %.1f, screen/cover %.1f, screen/grip %.1f, parts on its back/head %.1f, parts on its back/grip %.1f" % (
              grip.common(head).Volume, grip.common(back_on).Volume, back_on.common(head).Volume, plate.common(head).Volume,
              plate.common(grip).Volume, bar_in.common(head).Volume, bar_in.common(plate).Volume,
              pcb.common(head).Volume, pcb.common(back_on).Volume, pcb.common(grip).Volume,
              parts.common(head).Volume, parts.common(grip).Volume))

    head_print = head.copy()
    head_print.translate(V(0, 0, -SPLIT_Z))
    export(head_print, os.path.join(out, "head"))                 # front rim on the bed
    export(plate, os.path.join(out, "front_plate"))               # outside face on the bed
    letters = label_cut()
    if letters:                                                   # the letters in a second colour fill the plate's pockets exactly
        export(letters[0].common(box(-300, -300, 0, 300, 300, LABEL_DEPTH)), os.path.join(out, "front_plate_label"))
    else:
        print("The front plate has no name. Do not print a front_plate_label file from an earlier run with it.")
    export(flipped(back, S_TOP), os.path.join(out, "back"))       # screen side on the bed
    bar_flat = bar.copy()
    bar_flat.translate(V(0, -BAR_YC, BAR_T))
    export(bar_flat, os.path.join(out, "sensor_bar"))             # face on the bed
    export(grip_for_print(grip), os.path.join(out, "grip"))       # standing on its base

    doc = App.newDocument("ThermalFusionCam")
    for name, shape in (("Head", head), ("FrontPlate", plate), ("Back", back_on), ("SensorBar", bar_in), ("Grip", grip)):
        doc.addObject("Part::Feature", name).Shape = shape
    doc.recompute()
    # Saved under another name first, so that an older file is only replaced when the new one is complete.
    new = os.path.join(out, "enclosure_new.FCStd")
    doc.saveAs(new)
    os.replace(new, os.path.join(out, "enclosure.FCStd"))
    whole = Part.makeCompound([head, plate, back_on, grip]).optimalBoundingBox(False, False)
    print("overall %.0f wide x %.0f tall x %.0f deep, written to %s" % (whole.XLength, whole.YLength, whole.ZLength, out))


main()
