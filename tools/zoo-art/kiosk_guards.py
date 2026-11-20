"""Encounter kiosk readability, distinctness and shape (M23b, D-3349). Stdlib only.

  python3 -I tools/zoo-art/kiosk_guards.py export build/zoo-art/encounter_kiosk/ \
      --out test/tests/testdata/zoo/sign-truth/zoo.wall.encounter_kiosk.json

Like the M20 stall guards, the measurements are taken on the committed, quantised object PNGs (what the engine draws).
Where the sign is comes from the sign-mask render of each wall variant, exported per packaged image as the "sign
truth". A wall has one image per edge axis and the engine picks it by the edge's direction on screen (Paint.Wall.cpp,
PaintWallWall: directions 1 and 3 draw image 0, directions 0 and 2 image 1, plus 6 for directions 1 and 2 of a
double-sided wall). So "every view and both faces" is the four screen directions: a hatch seen from the pen and from the
path in any rotation is one of them. The thresholds and the numbers they were calibrated on are in
test_kiosk_guards.py.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402

KIOSK_ID = "zoo.wall.encounter_kiosk"
FENCE_IDS = ("zoo.wall.fence_steel", "zoo.wall.fence_gate")

# Where PaintWallWall puts a flat wall's image in each screen direction, as a world offset (x, y) from the tile's
# corner, and which image index it draws (single-sided). The offset projects to the image's screen origin.
PAINT_OFFSET = {0: (0, 0), 1: (1, 31), 2: (31, 0), 3: (2, 1)}
FLAT_IMAGE = {0: 1, 1: 0, 2: 1, 3: 0}
DOUBLE_SIDED_EXTRA = {1: 6, 2: 6}

# A door is drawn as two images, leaf and lintel (PaintWallDoor); the closed frame's pair per screen direction
# (Paint.Wall.cpp DirectionToDoorImageOffset[d][0]).
DOOR_CLOSED = {0: 2, 1: 0, 2: 2, 3: 0}

# The palette ramp a recolourable wall shows in its default colour. Grey is achromatic (it has no hue to clash with);
# saturated brown is drawn from the brown ramp, 2 (RCT2's palette map for COLOUR_SATURATED_BROWN).
DEFAULT_COLOUR_RAMP = {"grey": None, "saturated_brown": 2}


# ---- sign truth -------------------------------------------------------------------------------------------------

def sign_truth(render_dir, manifest):
    """{image index: {"variant", "field", "glyph"}} per packaged wall image, in the packaged image's pixel coords."""
    slots = {}
    for index, img in enumerate(manifest["images"]):
        w, h, rows = zc.read_png(os.path.join(render_dir, img["file"]))
        x0, y0, _, _ = zc.opaque_bbox(w, h, rows)  # the crop package_parkobj.py makes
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
                    found[kind].append((x - x0, y - y0))
        slots[str(index)] = {"variant": img["anim"], "field": sg.runs(found["field"]), "glyph": sg.runs(found["glyph"])}
    return slots


def load_truth(object_id=KIOSK_ID, truth_dir=sg.SIGN_TRUTH):
    with open(os.path.join(truth_dir, f"{object_id}.json")) as fh:
        return json.load(fh)


# ---- what the engine draws --------------------------------------------------------------------------------------

def painted_image(obj, d):
    """Image index PaintWallWall draws for a flat wall in screen direction d."""
    extra = DOUBLE_SIDED_EXTRA.get(d, 0) if obj["properties"].get("isDoubleSided") else 0
    return FLAT_IMAGE[d] + extra


def screen_origin(d):
    """Screen offset of the image origin from the tile's top corner in screen direction d."""
    ox, oy = PAINT_OFFSET[d]
    return oy - ox, (ox + oy) // 2  # the engine's integer projection (Translate3DTo2DWithZ)


def on_tile(pixels, entry, d):
    """Opaque pixel positions relative to the tile's top corner, as the engine places the wall in direction d."""
    sx, sy = screen_origin(d)
    return {(x + entry["x"] + sx, y + entry["y"] + sy) for x, y in pixels}


def wall_views(object_id, objects=sg.OBJECTS):
    """{d: (pixels, image entry, image index)} for the four screen directions of a flat wall."""
    object_dir, obj = sg.load_object(object_id, objects)
    out = {}
    for d in range(4):
        index = painted_image(obj, d)
        entry = obj["images"][index]
        out[d] = (sg.load_image(object_dir, entry), entry, index)
    return out


def door_views(object_id, objects=sg.OBJECTS):
    """{d: (pixels, None, None)} for a door's closed frame, leaf and lintel merged and placed on the tile."""
    object_dir, obj = sg.load_object(object_id, objects)
    out = {}
    for d in range(4):
        merged = set()
        for index in (DOOR_CLOSED[d], DOOR_CLOSED[d] + 1):
            entry = obj["images"][index]
            merged |= on_tile(sg.load_image(object_dir, entry), entry, d)
        out[d] = merged
    return out


def fence_ramp(object_id, objects=sg.OBJECTS):
    """The ramp a fence shows in its default colour (None when achromatic)."""
    _, obj = sg.load_object(object_id, objects)
    colour = obj["properties"].get("colourSettings", {}).get("defaultPrimary")
    if colour not in DEFAULT_COLOUR_RAMP:
        raise ValueError(f"{object_id}: no ramp known for default colour {colour!r}")
    return DEFAULT_COLOUR_RAMP[colour]


def bounds(pixels):
    """(x0, y0, x1, y1) inclusive of a pixel set."""
    xs, ys = [x for x, _ in pixels], [y for _, y in pixels]
    return min(xs), min(ys), max(xs), max(ys)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    ex = sub.add_parser("export")
    ex.add_argument("render_dir")
    ex.add_argument("--out", required=True)
    args = ap.parse_args()
    with open(os.path.join(args.render_dir, "manifest.json")) as fh:
        manifest = json.load(fh)
    truth = {"asset": manifest["asset"], "slots": sign_truth(args.render_dir, manifest)}
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as fh:
        json.dump(truth, fh, indent=1, sort_keys=True)
        fh.write("\n")
    print(f"sign truth: {args.out}")


if __name__ == "__main__":
    main()
