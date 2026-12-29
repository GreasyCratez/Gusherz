"""art.py - the picture on Gusherz, drawn from code: an oil field in rough ink. One well has struck, and what it throws into the sky is
records; the crowd in front came with crates. Two inks on cream, like a two-colour screen print: taupe behind, black in front.
Everything is in flat page pixels; fixed seeds, so every build draws the same picture. MIT, (c) 2026 GreasyCratez."""
import math
import os
import random

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
BRUSH = os.path.join(HERE, "fonts", "SedgwickAve-Regular.ttf")


def noise(w, h, cell, seed, octaves=4):
    """Smooth value noise 0..1."""
    rng, out, amp, tot = np.random.default_rng(seed), np.zeros((h, w)), 1.0, 0.0
    for o in range(octaves):
        c = max(2, cell / 2 ** o)
        g = rng.random((int(h / c) + 3, int(w / c) + 3)).astype("float32")
        im = Image.fromarray(g).resize((int(g.shape[1] * c), int(g.shape[0] * c)), Image.BICUBIC)
        out += amp * np.asarray(im)[:h, :w]
        tot += amp
        amp *= .5
    return out / tot


class Ink:
    """A one-colour plate at K times the page: strokes and shapes, then torn a little at the edges like a dry brush."""

    def __init__(self, w, h, k, seed):
        self.k, self.w, self.h = k, w, h
        self.m = Image.new("L", (w * k, h * k), 0)
        self.d = ImageDraw.Draw(self.m)
        self.r = random.Random(seed)

    def line(self, pts, w, on=255):
        k = self.k
        self.d.line([(x * k, y * k) for x, y in pts], fill=on, width=max(1, int(round(w * k))), joint="curve")

    def poly(self, pts, on=255):
        self.d.polygon([(x * self.k, y * self.k) for x, y in pts], fill=on)

    def dot(self, x, y, rx, ry=None, on=255):
        k, ry = self.k, ry or rx
        self.d.ellipse([(x - rx) * k, (y - ry) * k, (x + rx) * k, (y + ry) * k], fill=on)

    def pen(self, a, b, w, wob=1.0, over=2.0):
        """A quick hand-drawn line: bowed, overshooting, thick and thin."""
        r, (x0, y0), (x1, y1) = self.r, a, b
        n = max(math.hypot(x1 - x0, y1 - y0), .01)
        ux, uy = (x1 - x0) / n, (y1 - y0) / n
        o0, o1, bow = r.uniform(0, over), r.uniform(0, over), r.gauss(0, wob)
        x0, y0, x1, y1 = x0 - ux * o0, y0 - uy * o0, x1 + ux * o1, y1 + uy * o1
        pts = [(x0 + (x1 - x0) * t - uy * bow * 4 * t * (1 - t) + r.gauss(0, wob * .15), y0 + (y1 - y0) * t + ux * bow * 4 * t * (1 - t) + r.gauss(0, wob * .15)) for t in [i / 7 for i in range(8)]]
        for i in range(7):
            self.line(pts[i:i + 2], w * r.uniform(.65, 1.3))

    def rough(self, amount=.9, seed=1):
        """Eat into the edges with fine noise."""
        s = np.asarray(self.m.filter(ImageFilter.GaussianBlur(amount * self.k * .55)), dtype="float32") / 255
        n = noise(self.m.width, self.m.height, 5 * self.k, seed, 3)
        a = np.clip((s - .5 + (n - .5) * .62) * 5 + .5, 0, 1)
        self.m = Image.fromarray((a * 255).astype("uint8"))
        self.d = ImageDraw.Draw(self.m)


def derrick(ink, cx, base, top, half, w, levels):
    """A lattice tower, gone over twice with the pen."""
    neck = half * .22
    at = lambda s, t: (cx + s * (half + (neck - half) * t), base + (top - base) * t)  # noqa: E731
    for go in range(2):
        j = lambda p: (p[0] + ink.r.gauss(0, .6), p[1] + ink.r.gauss(0, .5))  # noqa: E731
        for s in (-1, 1, -.35, .42):
            ink.pen(j(at(s, 0)), j(at(s, 1)), w * (1.15 if abs(s) == 1 else .7), .8, 3)
        for i in range(levels):
            t0, t1 = (i / levels) ** .86, ((i + 1) / levels) ** .86
            ink.pen(j(at(-1, t0)), j(at(1, t0)), w * .9, .5, 2)
            ink.pen(j(at(-1, t0)), j(at(1, t1)), w * .75, .5, 2)
            ink.pen(j(at(1, t0)), j(at(-1, t1)), w * .75, .5, 2)
    x0, y = at(-1, 1)
    ink.poly([(x0 - 2, y), (cx - neck * .7, y - half * .34), (cx + neck * .7, y - half * .34), (2 * cx - x0 + 2, y)])


def record(ink, x, y, r, squash, ang):
    """A record tumbling through the air: a filled ellipse with a few grooves and a hole left open."""
    ca, sa = math.cos(ang), math.sin(ang)

    def ring(q):
        return [(x + q * r * math.cos(t) * ca - q * r * squash * math.sin(t) * sa, y + q * r * math.cos(t) * sa + q * r * squash * math.sin(t) * ca) for t in [i * math.pi / 24 for i in range(49)]]
    ink.poly(ring(1))
    if r > 5:
        for q in (.80, .62):
            a = ring(q)
            k = ink.r.randrange(30)
            ink.line(a[k:k + 17], .75, 0)
        ink.poly(ring(.34), 0)
        ink.poly(ring(.12))


def field(box, k, well, floor):
    """The back plate (taupe): sky full of oil, the towers, the plain. well = (x, top) of the tower that struck."""
    x0, y0, x1, y1 = box
    W, H = x1, y1
    ink = Ink(W, H, k, 11)
    r = ink.r
    wx, wy = well
    # the cloud that hangs over it: solid patches with torn edges, heavier to the right
    n = noise(W * k // 2, H * k // 2, 62 * k // 2, 5, 5)
    yy, xx = np.mgrid[0:H * k // 2, 0:W * k // 2] * (2.0 / k)
    u, v = (xx - (wx + 66)) / 232, (yy - (y0 + 96)) / 142
    fall = 1.02 - np.sqrt(u * u + v * v)
    cloud = np.clip((fall * .62 + (n - .5) * 1.7 - .13) * 30, 0, 1)
    ink.m.paste(Image.fromarray((cloud * 255).astype("uint8")).resize(ink.m.size, Image.BICUBIC))
    # scribbled smoke round its edge
    for i in range(330):
        a = r.uniform(0, 2 * math.pi)
        q = r.gauss(1.0, .22)
        cx, cy = wx + 66 + 200 * q * math.cos(a), y0 + 96 + 112 * q * math.sin(a)
        if not (x0 + 4 < cx < x1 - 4 and y0 + 3 < cy < wy + 50):
            continue
        rad, t0, on = r.uniform(3, 14), r.uniform(0, 6.3), 255 if r.random() < .72 else 0
        ink.line([(cx + rad * (1 + .2 * math.sin(3 * t)) * math.cos(t0 + t), cy + rad * .8 * math.sin(t0 + t)) for t in [j * .32 for j in range(r.randrange(8, 18))]], r.uniform(.6, 1.2), on)
    # the column of oil and its spray
    for i in range(240):
        vx, vy = r.gauss(.30, .42), -r.uniform(1.6, 3.6)
        g, t1 = r.uniform(.020, .034), r.uniform(50, 118)
        p = [(wx + r.gauss(0, 1.6) + vx * t + .0011 * t * t, wy + vy * t + g * t * t) for t in [t1 * j / 14 for j in range(15)]]
        p = [q for q in p if x0 + 3 < q[0] < x1 - 3 and y0 + 3 < q[1] < floor - 6]
        for a, b, f in zip(p, p[1:], range(20)):
            ink.line([a, b], max(.5, 2.3 - f * .15) * r.uniform(.5, 1.2))
    for i in range(16):
        ink.pen((wx + r.gauss(0, 1.2), wy + 6), (wx + r.gauss(6, 5), y0 + 62), r.uniform(1.6, 3.4), 2)
    for i in range(170):                                                           # drops
        x, y = wx + r.gauss(40, 105), r.uniform(y0 + 30, floor - 40)
        s = r.uniform(.5, 1.7)
        if x0 + 4 < x < x1 - 4:
            ink.dot(x, y, s, s * r.uniform(1.2, 2.6))
    # towers
    derrick(ink, 72, floor - 6, 214, 33, 1.5, 9)
    derrick(ink, wx, floor - 2, wy, 27, 1.4, 9)
    for cx, h, s in ((152, 150, 17), (182, 92, 10), (232, 116, 13), (258, 70, 9), (290, 134, 15), (322, 74, 8), (470, 150, 17), (446, 84, 9)):
        derrick(ink, cx, floor - r.uniform(2, 10), floor - h, s, 1.0, 6)
    # the plain
    for i in range(300):
        x, y = r.uniform(x0, x1), floor + r.gauss(-4, 11)
        ln = r.expovariate(1 / 26.0) + 5
        ink.pen((max(x0 + 3, x - ln), y), (min(x1 - 3, x + ln), y + r.gauss(0, 2.2)), r.uniform(.6, 2.2), 1.3)
    ink.rough(.45, 3)
    # records among it all: after the tearing, so they stay readable
    for x, y, rad, sq, a in ((236, 298, 13, .45, -.5), (290, 274, 10, .7, .4), (196, 268, 9, .5, -.35), (264, 338, 8, .35, .9), (306, 318, 11, .6, -.9), (178, 312, 7, .45, .3),
                             (250, 262, 6, .8, .2), (156, 68, 8, .5, -.6), (264, 118, 8, .5, .7), (48, 170, 8, .6, .2), (214, 352, 7, .5, -.2)):
        ink.dot(x, y, rad + 2.2, on=0)
        record(ink, x, y, rad, sq, a)
    return ink.m


def person(ink, x, y, s, kind, turn=1):
    """Head and shoulders from behind. y = the chin; kinds: cap, brim, phones, afro, beanie."""
    p = lambda pts: ink.poly([(x + a * s * turn, y + b * s) for a, b in pts])  # noqa: E731
    p([(-34, 70), (-33, 30), (-25, 15), (-10, 8), (-7, -4), (8, -4), (10, 8), (26, 15), (34, 31), (36, 70)])
    if kind == "afro":
        for i in range(26):
            a = i / 26 * 2 * math.pi
            ink.dot(x + 13 * s * math.cos(a), y - 17 * s + 12.5 * s * math.sin(a), 7.5 * s * ink.r.uniform(.8, 1.15))
        ink.dot(x, y - 17 * s, 16 * s)
        return
    ink.dot(x, y - 13 * s, 12 * s, 14.5 * s)
    if kind == "cap":
        p([(-13, -15), (-12, -25), (-4, -31), (6, -30), (13, -23), (14, -17), (30, -14), (31, -11), (12, -12)])
    elif kind == "brim":
        p([(-26, -17), (-14, -21), (-12, -36), (-3, -39), (2, -36), (9, -39), (13, -34), (14, -21), (27, -18), (25, -14), (0, -17), (-25, -13)])
    elif kind == "beanie":
        p([(-13, -14), (-14, -26), (-6, -34), (6, -34), (14, -26), (13, -14)])
        ink.dot(x, y - 36 * s, 4.2 * s)
    elif kind == "phones":
        k = ink.k
        ink.d.arc([(x - 16 * s) * k, (y - 33 * s) * k, (x + 16 * s) * k, (y + 4 * s) * k], 180, 360, fill=255, width=int(4 * s * k))
        for e in (-1, 1):
            ink.dot(x + e * 14.5 * s, y - 13 * s, 5 * s, 8.5 * s)


def crate(ink, x, y, w, h, n):
    """A crate on a shoulder or the ground, records standing in it."""
    r = ink.r
    for i in range(n):
        u = x + 3 + (w - 6) * i / (n - 1)
        ink.poly([(u - 1.5, y + 3), (u - 1.5 + r.uniform(-3, 3), y - r.uniform(6, 14)), (u + 2 + r.uniform(-3, 3), y - r.uniform(5, 13)), (u + 1.6, y + 3)])
    ink.poly([(x, y), (x + w, y - 1), (x + w - 1, y + h), (x + 1, y + h)])
    for i in (1, 2):
        ink.line([(x + 3, y + h * i / 3), (x + w - 3, y + h * i / 3)], 1.1, 0)


def crowd(box, k, floor):
    """The front plate (black): the people who came to dig, and the dark ground that carries the name."""
    x0, y0, x1, y1 = box
    ink = Ink(x1, y1, k, 23)
    r = ink.r
    for x, y, s, kind, t in ((48, 474, .80, "beanie", 1), (150, 472, .84, "phones", 1), (194, 480, .66, "cap", -1), (240, 462, 1.02, "afro", 1), (298, 450, 1.16, "brim", 1),
                             (352, 476, .78, "phones", -1), (396, 482, .70, "cap", 1), (478, 470, .84, "cap", -1), (98, 484, .80, "cap", 1), (436, 484, .76, "beanie", 1)):
        person(ink, x, y, s, kind, t)
    crate(ink, 316, 428, 36, 22, 9)                                                  # on the tall one's shoulder
    ink.poly([(318, 450), (350, 450), (342, 480), (314, 480)])
    crate(ink, 166, 456, 30, 19, 8)
    ink.poly([(x0, 508)] + [(x, 500 + 5 * math.sin(x * .09) + r.gauss(0, 2.4)) for x in range(x0, x1 + 1, 5)] + [(x1, 508), (x1, y1), (x0, y1)])
    ink.rough(.55, 9)
    # dry brush: scratches of bare cream in the ground, away from the name
    for i in range(130):
        x, y = r.uniform(x0, x1), r.triangular(508, y1, y1)
        if 136 < x < 396 and 496 < y < 600 or y > 568 and (x < 165 or x > 370):
            continue
        ink.pen((x, y), (x + r.gauss(0, 16), y + r.uniform(-3, 5)), r.uniform(.5, 1.3), 1, 1)
        ln = r.uniform(4, 22)
        ink.line([(x, y), (x + ln, y + r.gauss(0, 1.6))], r.uniform(.5, 1.4), 0)
    return ink.m


def word(k, text, x, y, w, h, tilt=-3.0, seed=4):
    """The name in a loaded brush: a marker hand, gone over again and again, split at the ends. An "L" plate, page pixels x K."""
    f = ImageFont.truetype(BRUSH, 210)
    big = Image.new("L", (1500, 420), 0)
    d = ImageDraw.Draw(big)
    r, at = random.Random(seed), 60
    for i, c in enumerate(text):
        g = Image.new("L", (360, 420), 0)
        gd = ImageDraw.Draw(g)
        for go in range(4):                                                         # the same letter several times over, never quite in one place
            gd.text((80 + r.gauss(0, 2.4), 300 + r.gauss(0, 2.4)), c, font=f, fill=255, anchor="ls", stroke_width=r.choice((3, 5, 6)), stroke_fill=255)
        for go in range(2):
            gd.text((80 + r.gauss(0, 5), 300 + r.gauss(0, 5)), c, font=f, fill=255, anchor="ls", stroke_width=0)
        g = g.rotate(r.uniform(-4, 4), Image.BICUBIC, center=(140, 260))
        big.paste(255, (int(at - 80), int(r.gauss(0, 7))), g)
        at += f.getlength(c) * 1.0 + 16
    big = big.crop(big.getbbox()).rotate(tilt * -1, Image.BICUBIC, expand=True)
    big = big.crop(big.getbbox()).resize((int(w * k), int(h * k)), Image.LANCZOS)
    a = np.asarray(big, dtype="float32") / 255
    streak = np.asarray(Image.fromarray(noise(big.width // 6, big.height, 3 * k, seed, 3).astype("float32")).resize(big.size, Image.BICUBIC))
    a = np.clip((a - .5 + (noise(big.width, big.height, 3 * k, seed + 1, 3) - .5) * .5 - np.clip(streak - .66, 0, 1) * 3.4) * 5 + .5, 0, 1)
    return Image.fromarray((a * 255).astype("uint8"))


def keep_out(size, k, boxes, soft=3.0):
    """White where the art may go; a soft patch of bare cream round every word and part."""
    m = Image.new("L", size, 255)
    d = ImageDraw.Draw(m)
    for b in boxes:
        q = (b[0] - b[2], b[1] - b[2], b[0] + b[2], b[1] + b[2]) if len(b) == 3 else b
        (d.ellipse if len(b) == 3 else d.rounded_rectangle)([v * k for v in q], **({} if len(b) == 3 else {"radius": 6 * k}), fill=0)
    m = m.filter(ImageFilter.GaussianBlur(soft * k))
    a = np.asarray(m, dtype="float32") / 255
    n = noise(size[0] // 2, size[1] // 2, 5 * k, 77, 3)
    n = np.asarray(Image.fromarray(n.astype("float32")).resize(size, Image.BICUBIC))
    return Image.fromarray((np.clip((a - .5 + (n - .5) * .5) * 6 + .5, 0, 1) * 255).astype("uint8"))


def mul(a, b):
    return ImageChops.multiply(a, b)


def notes(kind, h=15.0):
    """The six note values as line drawings: lists of (x, y) strokes and heads round (0, 0), h px tall. kind 0..5 = 1/16, 1/16., 1/8, triplet, 1/8., 1/4."""
    n = {3: 3, 5: 1}.get(kind, 2)
    gap = 6.6 if n == 3 else 7.6
    xs = [(i - (n - 1) / 2) * gap for i in range(n)]
    foot, top = h / 2 - 2, -h / 2
    lines, dots = [], []
    for x in xs:
        dots.append((x - 1.5, foot, 2.5, 1.9) if n > 1 else (x - 1.8, foot, 3.4, 2.7))
        lines.append(((x + .8, foot), (x + .8, top), 1.35 if n > 1 else 2.0))
    if n > 1:
        for b in range(2 if kind in (0, 1) else 1):
            lines.append(((xs[0] + .2, top + 1 + b * 3.6), (xs[-1] + 1.4, top + 1 + b * 3.6), 2.3))
    if kind in (1, 4):
        dots.append((xs[-1] + 5.2, foot, 1.35, 1.35))
    return lines, dots
