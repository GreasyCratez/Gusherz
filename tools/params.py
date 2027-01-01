#!/usr/bin/env python3
"""params.py - Gusherz's parameters for the skin (order, names, defaults, demo texts; src/Gusherz.cpp is the master and make_skin.py compares). For standalone skin previews this file writes build/params.json, which the SDK's build would otherwise get from the plugin.

    python tools/params.py [out.json]
Order and ids are permanent once released.
MIT, (c) 2026 GreasyCratez.
"""
import json
import math
import os
import sys

NAME, UID = "Gusherz", "Gshz"


def lin(lo, hi, v):
    return (v - lo) / (hi - lo)


def log(lo, hi, v):
    return math.log(v / lo) / math.log(hi / lo)


def num(id, name, lo, hi, default, unit, text, curve=lin, whole=True):
    return dict(id=id, name=name, label=unit, display=text, default=round(curve(lo, hi, default), 6), kind="int" if whole else "float", choices=[], min=lo, max=hi)


def pick(id, name, choices, default=0, kind="choice"):
    return dict(id=id, name=name, label="", display=choices[default], default=round(default / (len(choices) - 1), 6), kind=kind, choices=list(choices))


PARAMS = [
    num("level", "Level", -24, 12, 0, "dB", "0.0", whole=False),
    num("dry", "Dry", 0, 100, 100, "%", "100"),
    num("wet", "Wet", 0, 100, 62, "%", "62"),
    num("rate", "Rate", .1, 12, .8, "Hz", "0.80", log, whole=False),
    num("depth", "Depth", 0, 100, 34, "%", "34"),
    num("tone", "Tone", 0, 100, 54, "%", "54"),
    num("grit", "Grit", 0, 100, 32, "%", "32"),
    num("time_l", "Time L", 30, 1000, 30 * (1000 / 30) ** (4.5 / 6), "", "1/8.", log, whole=False),
    num("feedback", "Feedback", 0, 100, 38, "%", "38"),
    num("time_r", "Time R", 30, 1000, 30 * (1000 / 30) ** (2.5 / 6), "", "1/8", log, whole=False),
    num("space", "Space", 0, 100, 50, "", "Wide 100"),
    pick("tap", "Tap", ("Off", "On"), 0, "bool"),
    pick("on", "On", ("Off", "On"), 1, "bool"),
    pick("voice", "Voice", ("Gusher", "Modern", "Organ", "Vintage")),
    pick("route", "Route", ("Mono", "Miso", "Stereo"), 2),
    pick("sync", "Sync", ("Free", "Tap", "MPC"), 2),
    num("oil", "Oil", 0, 100, 40, "%", "40"),
    # BENT
    num("b_slip", "Slip", 0, 100, 0, "%", "0"),
    num("b_drag", "Drag", 0, 100, 0, "%", "0"),
    num("b_leak", "Leak", 0, 100, 0, "%", "0"),
    num("b_spark", "Spark", 0, 100, 0, "%", "0"),
    num("b_flood", "Flood", 0, 100, 0, "%", "0"),
    num("b_swap", "Swap", 0, 100, 0, "%", "0"),
    pick("b_gear", "Gear", ("Back", "Half", "Double")),
    pick("b_bend", "Bend", ("Off", "On"), 0, "bool"),
    # where the finger is on the TAP / HOLD key
    num("touch_x", "Touch X", 0, 1, 0, "", "0.00", whole=False),
    num("touch", "Touch", 0, 1, 0, "", "0.00", whole=False),
]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: (p["display"] + (" " + p["label"] if p["label"] else "")) for p in PARAMS}

# the Q-Link columns, top to bottom: PEDAL, then BENT
COLUMNS = [["Time L", "Time R", "Feedback", "Tap"], ["Rate", "Depth", "Oil", "Voice"], ["Tone", "Grit", "Space", "Route"], ["Dry", "Wet", "Sync", "On"]]
BENT = [["Slip", "Drag", "Leak", "Spark"], ["Flood", "Swap", "Gear", "Bend"]]


def write(path):
    keys = ("index", "id", "name", "label", "display", "default", "automatable", "kind", "choices", "min", "max")
    rows = []
    for i, p in enumerate(PARAMS):
        p = dict(p, index=i, automatable=True)
        rows.append({k: p[k] for k in keys if k in p and not (k in ("min", "max") and p["kind"] == "float")})
    data = dict(name=NAME, vendor="GreasyCratez", uid=UID, uidInt=int.from_bytes(UID.encode(), "big"), version=1, isInstrument=False, numInputs=2, numOutputs=2,
                numPrograms=0, mpe=False, programs=[], params=rows)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
    write(out)
    print("params: %d written to %s" % (len(PARAMS), out))
