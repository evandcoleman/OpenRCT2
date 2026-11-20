"""Aquarium house readability, distinctness and tiling (M24c, D-3420). Stdlib only.

  python3 -I tools/zoo-art/aquarium_guards.py export build/zoo-art/aquarium/ \
      --out test/tests/testdata/zoo/sign-truth/zoo.ride.aquarium.json

The measurements are taken on the committed, quantised object PNGs (what the engine draws). The house is packaged as
nine tile slices per view (zoo_common.building_slots), every slice anchored on the centre tile's top corner, so a view
is the nine slices drawn back to front at their offsets: what the engine shows. Where the sign is comes from the
sign-mask render of each whole view, exported per view as the "sign truth" in the same anchor-relative pixels.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402

AQUARIUM_ID = "zoo.ride.aquarium"
ICON_SLOTS = 4  # the tank icons after the slices (D-3419)


# ---- what the engine draws ----------------------------------------------------------------------------------------

def load(objects=sg.OBJECTS):
    return sg.load_object(AQUARIUM_ID, objects)


def slice_pixels(object_dir, obj, view, tile):
    """{(x, y): rgb} of one slice relative to the centre tile's top corner (the paint anchor)."""
    entry = obj["images"][zc.building_slot(view, tile)]
    return {(x + entry["x"], y + entry["y"]): rgb for (x, y), rgb in sg.load_image(object_dir, entry).items()}


def view_pixels(object_dir, obj, view):
    """One view as the engine draws it: the slices back to front, a nearer one over a farther one."""
    out = {}
    for tile in zc.building_draw_order():
        out.update(slice_pixels(object_dir, obj, view, tile))
    return out


def column_misses(pixels, tile):
    """Pixels of a slice outside its tile's screen column or below its tile's bottom vertex."""
    x0, x1, bottom = zc.building_tile_column(tile)
    return [(x, y) for x, y in pixels if x < x0 or x >= x1 or y >= bottom]


def bottom_row_gap(pixels, tile):
    """How far the slice's lowest opaque row is from the row above its tile's bottom vertex (px, signed)."""
    _, _, bottom = zc.building_tile_column(tile)
    return max(y for _, y in pixels) + 1 - bottom


# ---- sign truth ---------------------------------------------------------------------------------------------------

def sign_truth(render_dir, manifest):
    """{view: {"field", "glyph"}} from each whole view's sign mask, in anchor-relative pixels."""
    ax, ay = manifest["anchorPx"]
    views = {}
    for img in manifest["images"]:
        if img["anim"] != "whole":
            continue
        w, h, rows = zc.read_png(os.path.join(render_dir, img["file"]))
        mw, mh, mask = zc.read_png(os.path.join(render_dir, img["signMask"]))
        if (mw, mh) != (w, h):
            raise SystemExit(f"{img['signMask']}: {mw}x{mh} mask for a {w}x{h} image")
        found = {"field": [], "glyph": []}
        for y in range(h):
            for x in range(w):
                if rows[y][x * 4 + 3] < zc.ALPHA_OPAQUE_MIN:
                    continue
                kind = sg.mask_class(*mask[y][x * 4:x * 4 + 3])
                if kind:
                    found[kind].append((x - ax, y - ay))
        views[str(img["dir"])] = {"field": sg.runs(found["field"]), "glyph": sg.runs(found["glyph"])}
    return views


def load_truth(truth_dir=sg.SIGN_TRUTH):
    with open(os.path.join(truth_dir, f"{AQUARIUM_ID}.json")) as fh:
        return json.load(fh)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    ex = sub.add_parser("export")
    ex.add_argument("render_dir")
    ex.add_argument("--out", required=True)
    args = ap.parse_args()
    with open(os.path.join(args.render_dir, "manifest.json")) as fh:
        manifest = json.load(fh)
    truth = {"asset": manifest["asset"], "views": sign_truth(args.render_dir, manifest)}
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as fh:
        json.dump(truth, fh, indent=1, sort_keys=True)
        fh.write("\n")
    print(f"sign truth: {args.out}")


if __name__ == "__main__":
    main()
