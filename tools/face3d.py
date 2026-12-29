"""Gusherz's PEDAL page as a stomp3d scene, in flat page positions: a cream pedal printed with an oil field in ink, and its
oil-black deck on the butcher-block desk. make_skin.py --scene exports it, tools/stomp3d/bake.py bakes tools/chassis/.
The face keeps the places, sizes and colours of the pedal it is a study of; words, art and letterforms are our own.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

# ---- paint -------------------------------------------------------------------------------------------------------
CREAM = (222, 210, 180)             # the enamel
TAUPE = (146, 130, 98)              # the back plate of the print
INK = (22, 20, 19)                  # the front plate, and the words
BONE = (240, 234, 216)              # words on black
RED = (196, 34, 32)                 # the note signs
MARK_RED = (232, 58, 46)            # the Greasy.wtf mark on black
OIL = (46, 41, 36)                  # the deck
SAND = (206, 186, 142)              # headings on the deck
RULE = (86, 78, 62)
GLASS = (9, 9, 9)
AMBER = (232, 150, 40)              # the oil in the picture
PILL, PILL_INK = (232, 220, 190), (24, 22, 20)

# ---- the pedal: where the box and its controls sit on the page ------------------------------------------------------
PEDAL = (24, 38, 480, 570)
TOP_Y, MID_Y, CASE_KNOB = 90, 193, 60
TOP = (("Rate", 86), ("Depth", 205), ("Tone", 323), ("Grit", 443))
MID = (("Time L", 146), ("Feedback", 265), ("Time R", 383))
TRIMS, TRIM_X, TRIM_D = (("Dry", 264), ("Wet", 336), ("Space", 408)), 84, 42
NOTE_R = 47
ROUTE_KEY = (352, 338, 28)
LAMPS = (("STEREO", 2, 290), ("MISO", 1, 328), ("MONO", 0, 366))
LAMP_X = 470
FOOT_X, FOOT_Y, FOOT_D = (94, 437), 534, 72
LEDS = dict(tap=(80, 474), bend=(108, 474), on=(437, 474))
WORD = (150, 506, 232, 60)
MARK = (266, 584, 82)

# ---- the deck ----------------------------------------------------------------------------------------------------
DECK = (526, 14, 738, 600)
COLS = (620, 803, 986, 1169)
RULES = (711.5, 894.5, 1077.5)
ROWS = (215, 321, 427, 533)
HEAD_Y = 153
DECK_KNOB = 56
KX, VX = -53, 36                    # knob and value, from the column's centre
WIN_W, WIN_H = 96, 29
DIAL = (546, 34, 494, 92)
TRACK = (612, 1016)                 # x of the shortest and the longest time
LANES = (53, 107)                   # the two reading heads' lanes (y)
FILM_Y = 80                         # the oil


def styles():
    black = dict(shape="dome", skirt=(17, 17, 18), cap_color=(20, 20, 21), rough=.46, coat=.18, flutes=40)
    return {"case": dict(black, cap=.76, height=.27), "deck": dict(black, cap=.78, height=.24),
            "trim": dict(black, skirt=(74, 84, 90), cap_color=(84, 95, 101), cap=.80, height=.25, flutes=36)}


def note_spots(x):
    """The six signs round a Time knob, each where the pointer stands in the middle of its zone."""
    for i in range(6):
        a = math.radians(-150 + 300 * (i + .5) / 6)
        yield i, x + NOTE_R * math.sin(a) * (.86 if i in (2, 3) else 1), MID_Y - NOTE_R * math.cos(a) * (.96 if i in (2, 3) else .8)


def _pedal(sc):
    pr, K = sc.print, stomp3d.K
    clean = dict(track=1.0, bold=.2)
    for name, x in TOP:
        pr.text((x + (3 if name == "Depth" else 0), 138), name.upper(), SEMI, 21, INK, **clean)
    for name, x in MID:
        pr.text((x, 241), name.upper(), SEMI, 21, INK, **clean)
    for name, y in TRIMS:
        pr.text((TRIM_X, y + 36), name.upper(), SEMI, 19.5, INK, **clean)
    pr.text((ROUTE_KEY[0], ROUTE_KEY[1] - 30), "ROUTE", SEMI, 20, INK, **clean)
    for t, _, y in LAMPS:
        pr.text((LAMP_X - 15, y), t, SEMI, 19.5, INK, anchor="rm", track=.7, bold=.2)
    for t, x in (("TAP / HOLD", FOOT_X[0]), ("ON / OFF", FOOT_X[1])):
        pr.text((x, 587), t, SEMI, 19.5, BONE, **clean)
    signs = []
    for name in ("Time L", "Time R"):
        for i, x, y in note_spots(dict(MID)[name]):
            lines, dots = art.notes(i)
            for a, b, w in lines:
                pr.d.line([(x + a[0], y + a[1]), (x + b[0], y + b[1])], fill=RED + (255,), width=w)
            for u, v, rx, ry in dots:
                pr.d.ellipse([x + u - rx, y + v - ry, x + u + rx, y + v + ry], fill=RED + (255,))
            signs.append((x - 9, y - 8, x + 9, y + 8))
            pr.note("note %d" % i, signs[-1], None, RED)
    words = [t["box"] for t in pr.texts]
    on_cream = [(a - 4, b - 3, c + 4, d + 3) for a, b, c, d in words if 200 < d < 500] + [(x, MID_Y - 4, 63) for n, x in MID if n != "Feedback"]
    # the picture goes UNDER the words
    top = pr.im.copy()
    pr.im.paste((0, 0, 0, 0), (0, 0) + pr.im.size)
    x0, y0, w, h = PEDAL
    box = (x0 + 5, y0 + 4, x0 + w - 5, y0 + h - 5)
    clear = art.keep_out((box[2] * K, box[3] * K), K, on_cream, 1.6)
    for plate, ink in ((art.mul(art.field(box, K, (392, 214), 474), clear), TAUPE), (art.crowd(box, K, 474), INK)):
        im = Image.new("RGBA", plate.size, ink + (0,))
        im.putalpha(plate)
        pr.im.alpha_composite(im)
    x, y, w, h = WORD
    word = art.word(K, "GUSHERZ", x, y, w, h)
    im = Image.new("RGBA", word.size, BONE + (0,))
    im.putalpha(word)
    pr.paste(im, x, y)
    pr.im.alpha_composite(top)
    pr.note("GUSHERZ", (x, y, x + w, y + h), None, BONE, wide=True)
    pr.mark(gc_mark, *MARK, MARK_RED)


def track_x(v):
    return TRACK[0] + (TRACK[1] - TRACK[0]) * v


def _deck(sc, widgets):
    pr = sc.print
    d = pr.d
    for x, t in zip(COLS, ("TIME", "WOBBLE", "COLOR", "MIX")):
        pr.text((x, HEAD_Y), t, BOLD, 20, SAND, track=2.6)
    for x in RULES:
        d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.8)
    # the oil can, unrolled: one brush writes, two read further along. The oil and both readers are live.
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
    d.line([(TRACK[0], LANES[0] + 9), (TRACK[1], LANES[0] + 9)], fill=(70, 64, 52), width=1.2)
    d.line([(TRACK[0], LANES[1] - 9), (TRACK[1], LANES[1] - 9)], fill=(70, 64, 52), width=1.2)
    d.rounded_rectangle([583, 44, 591, 116], radius=3, fill=BONE + (255,))
    pr.text((568, FILM_Y), "WRITE", SEMI, 17.5, BONE, track=1, angle=90)
    pr.text((1029, LANES[0]), "L", BOLD, 19, BONE, track=0)
    pr.text((1029, LANES[1]), "R", BOLD, 19, BONE, track=0)


def build(widgets):
    sc = stomp3d.Scene(
        slabs=[dict(id="pedal", rect=list(PEDAL), height=.92, radius=20, color=CREAM, finish="powder", bevel=.07, collars=(136, 341, 439)),
               dict(id="deck", rect=list(DECK), height=.40, radius=16, color=OIL, finish="powder", bevel=.07)],
        styles=styles(), camera=dict(zoom=.985, sy=-.010))
    _pedal(sc)
    _deck(sc, widgets)
    sc.push("key Route", *ROUTE_KEY, black=True)
    x, y, w, h = DIAL
    sc.screen(x + w / 2, y + h / 2, w, h, (92, 88, 80), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(88, 82, 70), key=(44, 42, 40))
    return sc
