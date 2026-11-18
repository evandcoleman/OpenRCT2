#!/usr/bin/env python3
"""Review sheets from an M11 showcase run (ZOO_UI_SHOWCASE_TOUR=m11).

Reads <dir>/walk.json and the screenshots beside it and writes:
  <prefix>crops-vet.png         the vet at zoom 0, 1 and 2, 4x nearest-neighbour
  <prefix>treatment-sheet.png   evenly spaced frames across the whole treatment, at native pixels
  <prefix>recapture-sheet.png   the same across the whole recapture
Every frame of a capture is cut from one screen window, the union of where its actors stood (the view does not
move during a capture). Needs ImageMagick's `magick` on PATH.
Usage: care_sheets.py <showcase dir> <out dir> [--prefix m11-] [--frames 12]

With --gate it reads the M13 walk instead (ZOO_UI_SHOWCASE_TOUR=m13): <dir>/gate.json and <dir>/gate/gate-NN.png,
and writes <prefix>gate-sheet.png, evenly spaced frames of the keeper crossing the pen gate, each cut from the same
window round the gate's screen position, at native pixels.
Usage: care_sheets.py --gate <showcase dir> <out dir> [--prefix m13-] [--frames 12]
"""

import argparse
import json
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from showcase_crops import SPRITE_BOX, box_at, sheet, step, union  # noqa: E402

COLUMNS = 4
# Room round the actors' union on a native-pixel sheet: the pen and path they walk between.
MARGIN = 48


def native_sheet(out, pieces, columns):
    """pieces: [(src, box)] at native pixels, laid out `columns` per row."""
    rows = [pieces[i:i + columns] for i in range(0, len(pieces), columns)]
    args = ["magick"]
    for row in rows:
        args.append("(")
        for src, (x, y, w, h) in row:
            args += ["(", src, "-crop", f"{w}x{h}+{x}+{y}", "+repage", "-bordercolor", "#202020", "-border", "2", ")"]
        args += ["+append", ")"]
    args += ["-background", "#202020", "-gravity", "NorthWest", "-append", "-flatten", out]
    subprocess.run(args, check=True)


def spaced(frames, count):
    if len(frames) <= count:
        return frames
    last = len(frames) - 1
    return [frames[round(i * last / (count - 1))] for i in range(count)]


def capture_sheet(showcase, capture, out, count):
    frames = capture["frames"]
    boxes = [box_at(at, SPRITE_BOX, 0) for fr in frames for role, at in fr.items()
             if role not in ("frame", "tick") and at]
    if not boxes:
        return False
    x, y, w, h = union(boxes)
    window = (max(0, x - MARGIN), max(0, y - MARGIN), w + 2 * MARGIN, h + 2 * MARGIN)
    pieces = [(os.path.join(showcase, capture["step"], fr["frame"]), window) for fr in spaced(frames, count)]
    native_sheet(out, pieces, COLUMNS)
    return True


# The gate sheet's window: the gate's screen position is the middle of the door's foot; the door and the keeper
# rise above it and walk either side of it.
GATE_HALF_WIDTH = 56
GATE_ABOVE = 72
GATE_BELOW = 24


def gate_window(gate_screen):
    x, y = gate_screen["x"] - GATE_HALF_WIDTH, gate_screen["y"] - GATE_ABOVE
    return (max(0, x), max(0, y), 2 * GATE_HALF_WIDTH, GATE_ABOVE + GATE_BELOW)


def gate_sheet(showcase, out, count):
    """The gate crossing at native pixels; False when the walk recorded no frames."""
    with open(os.path.join(showcase, "gate.json"), encoding="utf-8") as f:
        gate = json.load(f)
    frames = gate.get("frames", [])
    if not frames or "gateScreen" not in gate:
        return False
    window = gate_window(gate["gateScreen"])
    pieces = [(os.path.join(showcase, "gate", "gate-%02d.png" % fr["frame"]), window) for fr in spaced(frames, count)]
    native_sheet(out, pieces, COLUMNS)
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("showcase")
    parser.add_argument("out")
    parser.add_argument("--prefix", default="m11-")
    parser.add_argument("--frames", type=int, default=12)
    parser.add_argument("--gate", action="store_true", help="the M13 gate sheet instead of the M11 care sheets")
    args = parser.parse_args()
    if args.gate:
        os.makedirs(args.out, exist_ok=True)
        out = os.path.join(args.out, f"{args.prefix if args.prefix != 'm11-' else 'm13-'}gate-sheet.png")
        if not gate_sheet(args.showcase, out, args.frames):
            print("no gate frames recorded", file=sys.stderr)
            return 1
        print(f"wrote {out}")
        return 0
    with open(os.path.join(args.showcase, "walk.json"), encoding="utf-8") as f:
        walk = json.load(f)
    os.makedirs(args.out, exist_ok=True)
    written = []

    vets = [(zoom, step(walk, f"vet-z{zoom}")) for zoom in (0, 1, 2)]
    pieces = [(os.path.join(args.showcase, f"m11-vet-z{zoom}.png"), box_at(s["vet"], SPRITE_BOX, zoom))
              for zoom, s in vets if s and s.get("vet")]
    if pieces:
        out = os.path.join(args.out, f"{args.prefix}crops-vet.png")
        sheet(out, pieces, columns=len(pieces))
        written.append(out)

    for name in ("treatment", "recapture"):
        capture = step(walk, name)
        out = os.path.join(args.out, f"{args.prefix}{name}-sheet.png")
        if capture and capture["frames"] and capture_sheet(args.showcase, capture, out, args.frames):
            written.append(out)

    for path in written:
        print(f"wrote {path}")
    return 0 if len(written) == 3 else 1


if __name__ == "__main__":
    sys.exit(main())
