"""bent_spec.py - Gusherz's BENT page: what goes on the oil can board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the echo's workings, seen from above with the lid off: the bright ring is the can with its film of oil. The motor
turns it, the WRITE brush lays the sound on it as charge, two brushes read it further round, and the pickup amplifier
sends it out. The bends:
  SLIP    the motor's belt, loose                 -> the echoes jump in pitch and fall back
  DRAG    the write brush held against the disc   -> loud notes pull the pitch down
  LEAK    a leaking capacitor on the pickup       -> the echo drops out and dulls
  SPARK   the high voltage arcs over              -> crackle that follows the playing
  FLOOD   too much oil: the wiper cannot keep up  -> old turns stay audible
  SWAP    the motor's wires changed over          -> the disc runs the wrong way, or in another gear
  GEAR    BACK / HALF / DOUBLE: what Swap turns in
  BEND    the toggle that switches all of it in (down = the stock pedal)
Oil-black solder mask, a petrol sheen where the oil is, a mole in a hard hat in the copper (it digs), REV GC-154.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file
registers a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

import bent_board as bb

# ---- the can: a ring with a petrol sheen --------------------------------------------------------------------------
CAN, R_OUT, R_IN = (640, 286), 172, 98
bb.MASKS["crude"] = dict(sub=(10, 9, 11), pour=(33, 29, 30), hi=(48, 42, 43), hi2=(76, 67, 66), hatch=(70, 61, 60),
                         panel=(14, 12, 13), line=(228, 218, 196), dim=(214, 204, 184), edge=(8, 7, 8), bevel=(92, 82, 78))
_board = bb.render_board


def _ring():
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    for r, fill in ((R_OUT, 255), (R_IN, 0)):
        d.ellipse([bb.P(CAN[0] - r), bb.P(CAN[1] - r), bb.P(CAN[0] + r), bb.P(CAN[1] + r)], fill=fill)
    return m


def _sheen(size):
    """Oil on water: slow colour bands that follow the ring, bent by two lazy waves."""
    w, h = size
    yy, xx = np.mgrid[0:h, 0:w].astype("float32") / bb.K
    dx, dy = xx - CAN[0], yy - CAN[1]
    r, a = np.hypot(dx, dy), np.arctan2(dy, dx)
    t = (r - R_IN) / (R_OUT - R_IN) * 1.35 + .22 * np.sin(a * 2 + .8) + .10 * np.sin(a * 5 + r * .05)
    stops = np.array([(28, 60, 78), (30, 104, 104), (92, 116, 58), (170, 104, 40), (146, 48, 74), (78, 44, 112), (30, 62, 100)], dtype="float32")
    k = np.mod(t, 1.0) * (len(stops) - 1)
    i = np.clip(k.astype(int), 0, len(stops) - 2)
    f = (k - i)[..., None]
    f = f * f * (3 - 2 * f)
    c = stops[i] * (1 - f) + stops[i + 1] * f
    return Image.fromarray(np.clip(c, 0, 255).astype("uint8")).convert("RGBA")


def _render_board(mask, bd, mascot, seed=5):
    img = _board(mask, bd, mascot, seed)
    if mask == "crude":
        m = _ring()
        film = Image.blend(img.convert("RGBA"), _sheen(img.size), .74)
        for kind, data, _ in bd.features:                                        # traces stay on top of the oil
            if kind == "trace":
                cut = Image.new("L", img.size, 0)
                bb.draw_trace(ImageDraw.Draw(cut), data[0], data[1] + 10, 255)
                m = ImageChops.subtract(m, cut)
        img.paste(film, (0, 0), m)
        edge = ImageChops.difference(m.filter(ImageFilter.MaxFilter(5)), m)
        img.paste((214, 198, 160, 255), (0, 0), edge)
    return img


bb.render_board = _render_board

# ---- the mole ------------------------------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "mole":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    cur = lambda a, b, c, e: [tuple(q) for q in bb.bezier(a, b, c, e, 30)]  # noqa: E731
    # the body coming up out of its hole
    poly(cur((34, 128), (26, 70), (40, 34), (72, 32)) + cur((72, 32), (106, 34), (118, 72), (112, 128)))
    # the long snout, up and to the left, with a round nose
    poly(cur((52, 44), (38, 46), (18, 50), (4, 60)) + cur((4, 60), (10, 72), (32, 78), (56, 76)))
    oval(2, 60, 8, 7)
    oval(2, 60, 3.4, 2.8, 0)
    for k in (0, 1, 2):                                                             # whiskers
        d.line([at(22 + 5 * k, 68), at(14 + 6 * k, 84 + k)], fill=255, width=int(bb.P(1.5)))
    oval(50, 55, 3.4, 3.4, 0)                                                       # a small eye
    # the hard hat with its lamp
    poly([(36, 36), (112, 30), (113, 38), (38, 45)])
    poly(cur((44, 36), (44, 2), (96, -4), (102, 32)))
    for k in (62, 76):
        poly([(k, 34), (k + 1, 8), (k + 4, 8), (k + 5, 34)], 0)
    oval(42, 24, 9, 9)
    oval(42, 24, 4.6, 4.6, 0)
    # two shovel paws on the edge
    for cx, turn in ((38, -1), (102, 1)):
        oval(cx, 108, 17, 14)
        for k in range(4):
            u = cx + turn * -12 + turn * k * 8
            poly([(u - 3.2, 114), (u + 3.2, 114), (u + turn * 2, 132)])
        d.arc([at(cx - 19, 92), at(cx + 19, 124)], 180, 360, fill=0, width=int(bb.P(1.6)))
    # the heap of earth
    poly([(-2, 144)] + cur((-2, 144), (12, 126), (28, 134), (44, 132)) + [(60, 136), (84, 134)] + cur((100, 132), (120, 132), (136, 128), (150, 144)))
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
WRITE, READ_L, READ_R = (CAN[0] - 135, CAN[1]), (CAN[0] + 104, CAN[1] - 86), (CAN[0] + 104, CAN[1] + 86)
MOTOR, DRIVE, AMP = (474, 112), (560, 520), (880, 286)


def parts(d, lyr):
    _ = lyr
    for r in (R_OUT - 10, R_IN + 10):                                               # the disc's rims
        d.ellipse([bb.P(CAN[0] - r), bb.P(CAN[1] - r), bb.P(CAN[0] + r), bb.P(CAN[1] + r)], outline=(236, 224, 196, 120), width=int(bb.P(1.2)))
    bb.motor(d, MOTOR[0], MOTOR[1], 32, "MOTOR")
    for (x, y), t, dy in ((WRITE, "WRITE", 35), (READ_L, "READ L", 36), (READ_R, "READ R", -28)):
        bb.tape_head(d, x, y, 50, 32)
        bb.silk_text(d, (x, y + dy), t, 14, anchor="mm")
    bb.dip(d, DRIVE[0], DRIVE[1], 8, 108, 32, ("HV DRIVE", "DANGER"), socket=False, print_size=13)
    bb.dip(d, AMP[0], AMP[1], 8, 88, 34, ("PICKUP", "x 2000"), socket=False, print_size=13)
    bb.ceramic(d, 462, 420, 13, "1n")                                               # Leak
    bb.glass_diode(d, 462, 520, (206, 110, 44), (30, 30, 30))                       # Spark
    bb.trimpot(d, 806, 98, 28, 65)                                                  # Flood: the wiper
    bb.silk_text(d, (786, 91), "WIPER", 13, anchor="ra")
    bb.film_box(d, 852, 384, 50, 26, "K1")                                          # Swap: the relay that changes the motor's wires over


SPEC = dict(
    mask="crude",
    title="GUSHERZ",
    rev="REV GC-154",
    mascot=("mole", 577, 226, 0.86),
    seed=154,
    top=[
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(442, 112),
             path=[lpad(0), (364, lpad(0)[1]), (380, lpad(0)[1] - 16), (380, 128), (396, 112), (442, 112)]),
        dict(kind="knob", param="Drag", name="Drag", pad_dx=LPAD, to=(480, 286),
             path=[lpad(1), (364, lpad(1)[1]), (390, 286), (480, 286)]),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=LPAD, to=(449, 420),
             path=[lpad(2), (366, lpad(2)[1]), (400, 420), (449, 420)]),
        dict(kind="knob", param="Spark", name="Spark", pad_dx=LPAD, to=(434, 520),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 536), (398, 520), (434, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Flood", name="Flood", pad_dx=RPAD, to=(806, 84),
             path=[rpad(0), (822, rpad(0)[1]), (806, rpad(0)[1] + 16), (806, 84)]),
        dict(kind="knob", param="Swap", name="Swap", pad_dx=RPAD, to=(902, 397),
             path=[rpad(1), (948, 381), (932, 397), (902, 397)]),
        dict(kind="seg", param="Gear", name="Gear", options=["Back", "Half", "Double"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(506, 112), (560, 112), (596, 124)],                                  # the motor turns the disc
        [(490, 520), (506, 520)],                                              # the arc across the high voltage
        [(560, 502), (560, 470), (505, 415), (505, 304)],                      # the drive charges the write brush
        [(770, 200), (838, 200), (862, 224), (862, 268)],                      # both readers into the pickup
        [(770, 372), (800, 372), (862, 330), (862, 304)],
        [(806, 112), (806, 136), (782, 160)],                                  # the wiper presses on the ring
        [(475, 420), (505, 420)],
    ],
    vias=[(782, 160), (596, 124)],
    parts=parts,
    tape=[],
    wires=[((854, 408), (620, 520), (400, 420), (450, 136), (236, 236, 236))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[
        (398, 50, "belt is loose", 19, -3),
        (346, 250, "brush drags", 18, -3),
        (392, 446, "drops out", 18, -2),
        (424, 562, "it arcs!", 19, -3),
        (846, 52, "too much oil", 17, -3),
        (836, 428, "wrong way round", 17, -3),
    ],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Gusherz"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Slip": (0.35, "35 %"), "Drag": (0.2, "20 %"), "Leak": (0.15, "15 %"), "Spark": (0.0, "0 %"),
        "Flood": (0.6, "60 %"), "Swap": (0.45, "45 %"), "Gear": (0, ""), "Bend": (1, "")}
