#!/usr/bin/env python3
"""Gusherz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (seven knobs, three trimmers, the route key and lamps, two footswitches) and its deck: the oil can unrolled,
          Level, and four Q-Link columns of four.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (244, 236, 214)
SS = 4

PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS, COLUMNS = T.CHOICES, T.BOOLS, T.COLUMNS

DEMO, DEMO_TEXT = T.DEFAULTS, T.TEXTS
DEMO2 = {"Level": .7, "Dry": .8, "Wet": .85, "Rate": .75, "Depth": .8, "Tone": .25, "Grit": .8, "Time L": .92, "Feedback": .85, "Time R": .58, "Space": .1, "Tap": 0, "On": 0,
         "Voice": 1 / 3, "Route": 0, "Sync": 0, "Oil": .9, "Bend": 1}
DEMO2_TEXT = {"Level": "+1.2 dB", "Dry": "80 %", "Wet": "85 %", "Rate": "3.60 Hz", "Depth": "80 %", "Tone": "25 %", "Grit": "80 %", "Time L": "755 ms", "Feedback": "85 %", "Time R": "229 ms",
              "Space": "Single", "Oil": "90 %"}


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


# ------------------------------------------------------------------------------------------------------------------
# The live picture: the oil can unrolled. The oil on the belt (Oil) and the two reading heads (Time L, Time R)
# ------------------------------------------------------------------------------------------------------------------
READER_FRAMES, OIL_FRAMES = 96, 33


def reader_strip(lane):
    """A head that slides along its lane; the picture is also a touch control (drag it sideways)."""
    up = lane == 0
    y = F.LANES[lane]
    a, b = CH.at(F.TRACK[0] - 22, y - 26.5), CH.at(F.TRACK[1] + 22, y + 26.5)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    w, h = box[2:]
    strip = Image.new("RGBA", (w, h * READER_FRAMES), F.BONE + (0,))
    for f in range(READER_FRAMES):
        im = Image.new("RGBA", (w * SS, h * SS), F.BONE + (0,))
        d = ImageDraw.Draw(im)
        x = (CH.at(F.track_x(f / (READER_FRAMES - 1)), y)[0] - box[0]) * SS
        s = 1 if up else -1
        c = h * SS / 2
        q = lambda dx, dy: (x + dx * SS, c + s * dy * SS)  # noqa: E731
        d.polygon([q(-11, -13), q(11, -13), q(11, 1), q(3, 10), q(-3, 10), q(-11, 1)], fill=F.BONE + (255,))                 # the block and its tip
        d.line([q(-5, -8), q(-5, -1)], fill=F.INK + (255,), width=int(1.6 * SS))
        d.line([q(0, -8), q(0, -1)], fill=F.INK + (255,), width=int(1.6 * SS))
        d.line([q(5, -8), q(5, -1)], fill=F.INK + (255,), width=int(1.6 * SS))
        d.line([q(0, 9), q(0, 20)], fill=F.RED + (255,), width=int(2.4 * SS))                                             # its brush in the oil
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return strip, box


def oil_strip():
    """The film of oil: thicker with Oil, a slow ripple on its surface."""
    a, b = CH.at(597, F.FILM_Y - 14), CH.at(F.TRACK[1], F.FILM_Y + 14)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    w, h = box[2:]
    strip = Image.new("RGBA", (w, h * OIL_FRAMES), F.AMBER + (0,))
    for f in range(OIL_FRAMES):
        v = f / (OIL_FRAMES - 1)
        im = Image.new("RGBA", (w * 2, h * 2), (150, 84, 16, 0))
        d = ImageDraw.Draw(im)
        half = lambda x: 3.0 + 7.0 * v + (.4 + 1.9 * v) * math.sin(x * .034 + 1.2 * math.sin(x * .011))  # noqa: E731
        for x in range(w * 2):
            t, c = half(x) * 2, h
            d.line([(x, c - t), (x, c + t)], fill=(134, 74, 16, 255))
            d.line([(x, c - t * .55), (x, c + t * .35)], fill=(196, 116, 26, 255))
            d.line([(x, c - t * .42), (x, c - t * .10)], fill=(246, 184, 78, 255))
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return strip, box


# ------------------------------------------------------------------------------------------------------------------
# Layout table (FLAT page positions; tools/face3d.py builds the 3D scene from it)
# ------------------------------------------------------------------------------------------------------------------
def pill(size, pill_w, pill_h=34, text=None, track=.4):
    """A printed choice; the chosen one sits in a cream pill (the touch area round it stays finger size)."""
    def draw(w, on):
        ink = F.PILL_INK if on else F.BONE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def lamp_strip(p):
    """The lamps of a list as one film strip: frame k = lamp k lit."""
    parts = [CH.patch("led", "lamp %s %d" % (p, i)) for i in range(len(CHOICES[p]))]
    x0, y0 = min(b[0] for _, _, b in parts), min(b[1] for _, _, b in parts)
    x1, y1 = max(b[0] + b[2] for _, _, b in parts), max(b[1] + b[3] for _, _, b in parts)
    strip = Image.new("RGBA", (x1 - x0, (y1 - y0) * len(parts)), (0, 0, 0, 0))
    for k, (im, n, b) in enumerate(parts):
        strip.paste(stomp3d.frame(im, 1, n), (b[0] - x0, k * (y1 - y0) + b[1] - y0))
    return strip, [x0, y0, x1 - x0, y1 - y0]


def face_widgets():
    wg = []
    for row, y in ((F.TOP, F.TOP_Y), (F.MID, F.MID_Y)):
        for p, x in row:
            wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=F.CASE_KNOB, style="case"))
    for p, y in F.TRIMS:
        wg.append(dict(kind="knob", id="face " + p, param=p, cx=F.TRIM_X, cy=y, wy=None, size=F.TRIM_D, style="trim"))
    for _, i, y in F.LAMPS:                              # one of three lit: its picture is one film strip, see extra_widgets()
        wg.append(dict(kind="lamp", id="lamp Route %d" % i, param="Route", cx=F.LAMP_X, cy=y))
    red, amber = dict(colors=[(255, 40, 30)], off=(96, 22, 20)), dict(colors=[(255, 176, 40)], off=(196, 160, 104))
    for p, at, c in (("Tap", F.LEDS["tap"], red), ("Bend", F.LEDS["bend"], red), ("On", F.LEDS["on"], amber)):
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=at[0], cy=at[1], r=7.5, strip="led_%s.png" % p.lower(), frames=2, glow_box=44, **c))
    for p, x in (("Tap", F.FOOT_X[0]), ("On", F.FOOT_X[1])):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))

    def knob(p, x, y):
        wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 15, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                       label=p.upper(), label_at=(x + F.VX, y - 19)))

    def words(p, c, r, names, size, widths, gap, rows=1):
        """Printed choices in one or two rows: widths = the touch cells side by side, gap = how much slimmer the pill is."""
        x, y, n, per = F.COLS[c], F.ROWS[r], len(names), len(names) // rows
        left = x - sum(widths) / 2
        for i, t in enumerate(names):
            k, w = i % per, widths[i % per]
            top = y + 13 - 25 if rows == 1 else y - 36 + 48 * (i // per)
            wg.append(dict(kind="legend", param=p, idx=i, n=n, x=left + sum(widths[:k]) + (w - int(w)) / 2, y=top, w=int(w), h=50 if rows == 1 else 48, text=t, size=size, track=.4,
                           draw_img=pill(size, int(w) - gap + 1, text=t), img="%s_%d" % (p.lower(), i)))
        wg[-1].update(label=p.upper(), label_at=(x, y - 28 if rows == 1 else y - 47))

    def key(p, c, r, off, on, **more):
        x, y = F.COLS[c], F.ROWS[r]
        wg.append(dict(kind="button", param=p, cx=x, cy=y + 13, w=128, h=48, sizes=[21], text=off, text_on=on, lit=(226, 164, 74), ink=F.BONE, ink_on=F.PILL_INK,
                       off="key_%s_off.png" % p.lower(), on="key_%s_on.png" % p.lower(), pad=10, pad_y=10, pure=1.0, glow=.55, label=p.upper(), label_at=(x, y - 28), **more))

    for c, col in enumerate(COLUMNS):
        for r, p in enumerate(col):
            if p == "Voice":
                words(p, c, r, ("GUSHER", "MODERN", "ORGAN", "VINTAGE"), 20, (86, 86), 8, rows=2)
            elif p == "Route":
                words(p, c, r, ("MONO", "MISO", "STEREO"), 18.5, (55, 48, 69), 6)
            elif p == "Sync":
                words(p, c, r, ("FREE", "TAP", "MPC"), 20.5, (57, 57, 57), 8)
            elif p == "On":
                key(p, c, r, "OFF", "ON")
            elif p == "Tap":
                key(p, c, r, "TAP / HOLD", "ENDLESS")
                wg[-1].update(sizes=[19])
            else:
                knob(p, F.COLS[c], F.ROWS[r])
    knob("Level", F.COLS[3], 82)
    return wg


def extra_widgets():
    """The parts that are ours to place: the oil, the two reading heads, the route lamps and the route key's touch areas."""
    film, box = oil_strip()
    out = [dict(kind="film", name="oil film", param="Oil", box=box, strip="oil.png", frames=OIL_FRAMES, film=film)]
    for lane, p in enumerate(("Time L", "Time R")):
        film, box = reader_strip(lane)
        out.append(dict(kind="slide", name="reader " + p[-1], param=p, box=box, strip="reader_%s.png" % p[-1].lower(), frames=READER_FRAMES, film=film))
    film, box = lamp_strip("Route")
    out.append(dict(kind="film", name="Route lamps", param="Route", box=box, strip="lamps_route.png", frames=3, film=film))
    # the key steps on one tap: one touch area per choice, stacked; only the one of the present choice is there, and it picks the next
    x, y, _ = F.ROUTE_KEY
    for i in range(3):
        out.append(dict(kind="next", param="Route", idx=i, n=3, box=CH.rect(x - 32, y - 42, 64, 70)))
    return out


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def is_deck(w):
    return w.get("cx", w.get("x", 0)) > F.DECK[0] and not str(w.get("id", "")).startswith(("face", "stomp", "lamp"))


def hold_pad(w):
    """The Tap switch. On a real MPC a Button with ResetOnGestureEnd lets go at once (0.1.1: taps work, a hold does not), and a
    sprung Slider only wakes up when the finger slides (Jitterz 0.1.2, Live III). An XYPad takes the value where the finger
    lands. 0 means let go, so the pad is EDGE px larger than the key and its zero end is not under the finger."""
    EDGE = 8 if w["kind"] == "stomp" else 2           # the deck key: inside its Q-Link frame, and its box is already larger than the cap
    x, y, bw, bh = w["box"]
    pics = []
    if w["kind"] != "stomp":
        img = lambda n: obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", n))  # noqa: E731
        pics = [entry(skin.ident(w) + " up", "Image", img(w["off"]), R % (x, y, bw, bh), "No", "Show", "Always")]
        pics += [entry(skin.ident(w) + word, "Image", img(w["on"]), R % (x, y, bw, bh), "No", "Show", "Always", invalidating=["NonZero/" + H(p)]) for p, word in (("Touch", " touched"), ("Tap", " down"))]
    data = obj(("version", 1), ("xPositionHandle", "ResetOnGestureEnd/" + H("Touch X")), ("yPositionHandle", "ResetOnGestureEnd/" + H("Touch")), ("image", "clear.png"))
    return pics + [entry(skin.ident(w), "XYPad", data, R % (x - EDGE, y - EDGE, bw + 2 * EDGE, bh + 2 * EDGE), "No", "Show", "Always")]


def frames_of(face, extra):
    parts = [w for w in face if is_deck(w)]
    return [skin.qrect(parts, c, pad=2, ch=CH) for c in COLUMNS]


def no_repeats(definitions, names):
    """A component name used twice (also on another page) shows stray values on the MPC: stop."""
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def build_tui(face, extra, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    children = []
    for w in extra:
        if w["kind"] == "slide":                           # a picture you can drag
            bw, bh = w["box"][2:]
            defs.append((w["name"], component_definition(skin._acts("knob overlay"), [entry("head", "Knob", knob_filmstrip_data(w["strip"], w["frames"], drag="Horizontal"),
                         "0 0 %d %d" % (bw, bh), "No", "Show", "Always")], "00000000")))
        if w["kind"] == "film":
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    for w in extra:
        if w["kind"] == "slide":
            children.append(entry(w["name"] + " slide", w["name"], obj(("version", 1), ("handleName", "Data")), R % tuple(w["box"]), "Yes", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "lever": 1, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["param"] == "Tap" and w["kind"] in ("stomp", "button"):      # on while the finger is there
            children += hold_pad(w)
            continue
        if w["kind"] == "legend":
            children.append(entry("%s%s %d" % ("face " if w.get("face") else "", w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        elif w["kind"] == "lever":                         # the toggle's picture; its touch areas come last
            children.append(entry(w["id"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
            if w["param"] == "Tap" and w["kind"] == "led":                # lit by the finger too
                lit = obj(("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", "led_tap_lit.png"))
                children.append(entry("tap lamp lit", "Image", lit, R % tuple(w["box"]), "No", "Show", "Always", invalidating=["NonZero/" + H("Touch")]))
    for w in extra:
        if w["kind"] == "next":
            children.append(entry("%s next %d" % (w["param"], w["idx"]), "Button", button_data("clear.png", "clear.png", (w["idx"] + 1) % w["n"], w["n"]), R % tuple(w["box"]),
                                  "No", "Hide", "Always", remap=[("Data", H(w["param"]))], invalidating=["IndexedEnabling/%d/%d/%s" % (w["idx"], w["n"], H(w["param"]))]))
    rects = frames_of(face, extra)
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], children, BGC, bg_image="bg_pedal.png")), ("qlinkBoundsData", rects))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff120f0c", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    no_repeats([k for k, _ in defs], [dict(dict(c)["componentData"])["name"] for c in children + bchildren])
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), rects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(COLUMNS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS)))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, face, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] in ("film", "slide"):
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in face:
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def check_params(params_json):
    with open(params_json, encoding="utf-8") as f:
        params = json.load(f)["params"]
    names = [p["name"] for p in params]
    if names != PARAMS:
        sys.exit("make_skin: the plugin's parameters are %s, the skin expects %s" % (names, PARAMS))
    for p in params:
        if p["name"] in CHOICES and p.get("choices") and p["choices"] != CHOICES[p["name"]]:
            sys.exit("make_skin: choices of %s differ: %s" % (p["name"], p["choices"]))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    a = ap.parse_args()
    check_params(a.params)
    if a.scene:
        # the bake's legibility gate reads the choices as words (width, size, neighbours), not as pictures
        F.build([{k: v for k, v in w.items() if k != "draw_img"} for w in face_widgets()]).export(a.scene)
        return
    global CH
    CH = stomp3d.Chassis(CHASSIS)
    face = skin.place(CH, [w for w in face_widgets() if w["kind"] != "lamp"])
    extra = extra_widgets()
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 248, 246), edge=(2, 4, 4, 150), bar=True)
    pointers = {"case": dict(line, width=5.6, r0=.12), "deck": dict(line, width=5.4, r0=.12), "trim": dict(line, width=4.4, r0=.1)}
    skin.save_parts(CH, face, save, pointers, FONT_SEMI)
    save("led_tap_lit.png", stomp3d.frame(assets["led_tap.png"], 1, 2))
    for w in extra:
        if "film" in w:
            save(w["strip"], w["film"])
    bg = CH.background()
    bg.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    tui, rects = build_tui(face, extra, dict(skin.defs([w for w in face if w["kind"] != "lever"], VALUE_COL, height=25.0)))
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = lambda: bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)  # noqa: E731
        for name, im in (("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                         ("PEDAL (bent, bypassed)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)), ("BENT", bent())):
            im.convert("RGB").save(os.path.join(a.preview, "Gusherz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
