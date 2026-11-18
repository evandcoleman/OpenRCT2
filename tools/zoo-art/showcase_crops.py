#!/usr/bin/env python3
"""4x nearest-neighbour review crops from an M10 showcase run (ZOO_UI_SHOWCASE_TOUR=m10).

Reads <dir>/walk.json and the screenshots beside it and writes, per zoom level:
  <prefix>crops-animals-z<N>.png  every animal in the pen (adults then juveniles, by species) and the keeper; a cell
                                  whose box also holds another animal's anchor is outlined in red and named on stdout,
                                  because it shows two animals (judge those from sprite_sheet.py instead)
  <prefix>crops-fences-z<N>.png   every fence block (default colour row above, alternative colour row below)
  <prefix>crops-walk-z<N>.png     the 8 walk frames side by side, all cut from the same screen window
Needs ImageMagick's `magick` on PATH. Usage: showcase_crops.py <showcase dir> <out dir> [--prefix m10-]
"""

import argparse
import json
import os
import subprocess
import sys

SCALE = 4
# A zoom-0 sprite box around its world anchor: 40 wide, 32 above the anchor and 8 below it (the keeper, the
# tallest, is 18 px).
SPRITE_BOX = (40, 32, 8)
# A fence block (2x2 tiles) around its centre corner at zoom 0.
FENCE_BOX = (144, 72, 48)
BORDER = "#202020"
CROWDED_BORDER = "#e02020"


def box_at(at, box, zoom):
    w, up, down = (v >> zoom for v in box)
    return (at["x"] - w // 2, at["y"] - up, w, up + down)


def contains(box, point):
    x, y, w, h = box
    return x <= point["x"] < x + w and y <= point["y"] < y + h


def crowded_cells(anchors, box, zoom):
    """Indices of the anchors whose crop box also holds another anchor: those cells show more than one entity."""
    boxes = [box_at(a, box, zoom) for a in anchors]
    return {i for i, b in enumerate(boxes) if any(j != i and contains(b, other) for j, other in enumerate(anchors))}


def union(boxes):
    x0 = min(b[0] for b in boxes)
    y0 = min(b[1] for b in boxes)
    x1 = max(b[0] + b[2] for b in boxes)
    y1 = max(b[1] + b[3] for b in boxes)
    return (x0, y0, x1 - x0, y1 - y0)


def crop_args(src, box, border=BORDER):
    x, y, w, h = box
    return ["(", src, "-crop", f"{w}x{h}+{x}+{y}", "+repage", "-background", "none", "-extent", f"{w}x{h}",
            "-filter", "point", "-resize", f"{SCALE * 100}%", "-bordercolor", border, "-border", "2", ")"]


def sheet(out, pieces, columns, flagged=frozenset()):
    """pieces: [(src, box)], laid out `columns` per row, each scaled SCALE x nearest-neighbour; the pieces whose
    indices are in `flagged` get a CROWDED_BORDER outline."""
    indexed = list(enumerate(pieces))
    rows = [indexed[i:i + columns] for i in range(0, len(indexed), columns)]
    args = ["magick"]
    for row in rows:
        args.append("(")
        for index, (src, box) in row:
            args += crop_args(src, box, CROWDED_BORDER if index in flagged else BORDER)
        args += ["+append", ")"]
    args += ["-background", "#202020", "-gravity", "NorthWest", "-append", "-flatten", out]
    subprocess.run(args, check=True)


def step(walk, name):
    return next((s for s in walk["steps"] if s["step"] == name), None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("showcase")
    parser.add_argument("out")
    parser.add_argument("--prefix", default="m10-")
    args = parser.parse_args()
    with open(os.path.join(args.showcase, "walk.json"), encoding="utf-8") as f:
        walk = json.load(f)
    os.makedirs(args.out, exist_ok=True)
    written = []
    for zoom in (0, 1, 2):
        pen = step(walk, f"pen-z{zoom}")
        keeper = step(walk, f"keeper-z{zoom}")
        fences = step(walk, f"fences-z{zoom}")
        frames = step(walk, f"walk-z{zoom}")
        if pen:
            src = os.path.join(args.showcase, f"m10-pen-z{zoom}.png")
            animals = sorted((a for a in pen["animals"] if a["at"]), key=lambda a: (a["stage"], a["species"]))
            pieces = [(src, box_at(a["at"], SPRITE_BOX, zoom)) for a in animals]
            crowded = crowded_cells([a["at"] for a in animals], SPRITE_BOX, zoom)
            for i in sorted(crowded):
                print(f"z{zoom}: crowded cell {i}: {animals[i]['species']} {animals[i]['stage']} at "
                      f"{animals[i]['at']} shares its box with another animal")
            if keeper and keeper["keeper"]:
                pieces.append((os.path.join(args.showcase, f"m10-keeper-z{zoom}.png"),
                               box_at(keeper["keeper"], SPRITE_BOX, zoom)))
            out = os.path.join(args.out, f"{args.prefix}crops-animals-z{zoom}.png")
            sheet(out, pieces, columns=(len(animals) + 1) // 2 if animals else 1, flagged=crowded)
            written.append(out)
        if fences:
            src = os.path.join(args.showcase, f"m10-fences-z{zoom}.png")
            blocks = [b for b in fences["fences"] if b["at"]]
            ordered = [b for b in blocks if b["colour"] == "default"] + [b for b in blocks if b["colour"] != "default"]
            out = os.path.join(args.out, f"{args.prefix}crops-fences-z{zoom}.png")
            sheet(out, [(src, box_at(b["at"], FENCE_BOX, zoom)) for b in ordered], columns=max(1, len(ordered) // 2))
            written.append(out)
        if frames and frames["frames"]:
            window = union([box_at(fr["at"], SPRITE_BOX, zoom) for fr in frames["frames"] if fr["at"]])
            pieces = [(os.path.join(args.showcase, "walk", fr["frame"]), window) for fr in frames["frames"]]
            out = os.path.join(args.out, f"{args.prefix}crops-walk-z{zoom}.png")
            sheet(out, pieces, columns=len(pieces))
            written.append(out)
    for path in written:
        print(f"wrote {path}")
    return 0 if written else 1


if __name__ == "__main__":
    sys.exit(main())
