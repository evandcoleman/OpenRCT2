"""Stall readability and distinctness (M20). Stdlib only.

  python3 -I tools/zoo-art/stall_guards.py export build/zoo-art/<asset>/ --out test/tests/testdata/zoo/sign-truth/<id>.json

The guards measure the committed, quantised object PNGs (what the engine draws), never the Blender renders. Where the
sign is comes from the sign-mask render (render_sprites.render_sign_mask_to), exported per packaged slot as the
"sign truth": the glyph's and its field's pixels in that slot's image coordinates. The thresholds and the numbers they
were calibrated on are in test_stall_guards.py.
"""
import argparse
import colorsys
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OBJECTS = os.path.join(ROOT, "data", "zoo", "objects")
SIGN_TRUTH = os.path.join(ROOT, "test", "tests", "testdata", "zoo", "sign-truth")

# Wood, plaster and the grey ramp are shared by every stall (stall_parts.COLOURS), so they never decide its identity.
SHARED_RAMPS = (0, 2, 17)


# ---- sign truth -------------------------------------------------------------------------------------------------

def mask_class(r, g, b):
    if g >= 128 and r < 100 and b < 100:
        return "field"
    if r >= 128 and g < 100 and b < 100:
        return "glyph"
    return None


def runs(points):
    """[(x, y)] -> sorted [[y, x0, x1]] runs (x1 inclusive)."""
    out = []
    for x, y in sorted(points, key=lambda p: (p[1], p[0])):
        if out and out[-1][0] == y and out[-1][2] == x - 1:
            out[-1][2] = x
        else:
            out.append([y, x, x])
    return out


def points(run_list):
    return [(x, y) for y, x0, x1 in run_list for x in range(x0, x1 + 1)]


def ground_truth(img):
    """Where the model projects, relative to the paint origin (the tile's top corner), from the model's vertices in
    this view (render_sprites.geometry_stats), not from the sprite: the bottom of the lowest ground contact, and the
    left and right extremes of every vertex (an awning overhangs the contacts), in px (ZooStallAnchorTests.cpp)."""
    pts = [zc.project(cx, cy, 0.0) for cx, cy in img["geometry"]["contactsWorld"]]
    x0, _, x1, _ = img["geometry"]["bboxRel"]
    return {"bottom": round(max(y for _, y in pts), 3), "left": round(x0, 3), "right": round(x1, 3)}


def sign_truth(render_dir, manifest):
    """{slot: {"dir", "anim", "field", "glyph", "ground"}} per packaged body and door slot; field and glyph (body slots
    only) in the packaged image's pixel coordinates."""
    slots = {}
    for slot, img in enumerate(zc.stall_packaged_images(manifest)):
        if img["anim"] == "preview":
            continue
        ground = ground_truth(img)
        if img["anim"] == "door":
            slots[str(slot)] = {"dir": img["dir"], "anim": "door", "ground": ground}
            continue
        w, h, rows = zc.read_png(os.path.join(render_dir, img["file"]))
        x0, y0, _, _ = zc.opaque_bbox(w, h, rows)  # the crop package_parkobj.py makes
        mw, mh, mask = zc.read_png(os.path.join(render_dir, img["signMask"]))
        found = {"field": [], "glyph": []}
        for y in range(mh):
            for x in range(mw):
                if rows[y][x * 4 + 3] < zc.ALPHA_OPAQUE_MIN:
                    continue
                kind = mask_class(*mask[y][x * 4:x * 4 + 3])
                if kind:
                    found[kind].append((x - x0, y - y0))
        slots[str(slot)] = {"dir": img["dir"], "anim": "stall", "field": runs(found["field"]),
                            "glyph": runs(found["glyph"]), "ground": ground}
    return slots


# ---- measurements on packaged images ----------------------------------------------------------------------------

def load_object(object_id, objects=OBJECTS):
    path = os.path.join(objects, object_id)
    with open(os.path.join(path, "object.json")) as fh:
        return path, json.load(fh)


def load_image(object_dir, entry):
    """{(x, y): (r, g, b)} of the opaque pixels, in image coordinates."""
    w, h, rows = zc.read_png(os.path.join(object_dir, entry["path"]))
    return {(x, y): tuple(rows[y][x * 4:x * 4 + 3]) for y in range(h) for x in range(w)
            if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}


def luma(rgb):
    return zp.luma(rgb)


def readability(pixels, truth_slot):
    """(glyph px, field px, luma contrast, glyph px left by the worst zoom-1 point sampling) of one view."""
    glyph = [pixels[p] for p in points(truth_slot["glyph"]) if p in pixels]
    field = [pixels[p] for p in points(truth_slot["field"]) if p in pixels]
    if not glyph or not field:
        return len(glyph), len(field), 0.0, 0
    contrast = abs(sum(map(luma, glyph)) / len(glyph) - sum(map(luma, field)) / len(field))
    glyph_points = [p for p in points(truth_slot["glyph"]) if p in pixels]
    zoom1 = min(sum(1 for x, y in glyph_points if x % 2 == px and y % 2 == py) for px in (0, 1) for py in (0, 1))
    return len(glyph), len(field), contrast, zoom1


RAMP_OF = None


def ramp_of(rgb):
    """The palette ramp a quantised colour sits in, or None for a colour outside the 12-shade ramps."""
    global RAMP_OF
    if RAMP_OF is None:
        RAMP_OF = {}
        for index, colour in enumerate(zp.standard_palette()):
            if zp.RAMP_FIRST <= index < zp.RAMP_FIRST + zp.RAMP_SIZE * zp.RAMP_COUNT and zp.index_type(index) == "normal":
                RAMP_OF.setdefault(colour, (index - zp.RAMP_FIRST) // zp.RAMP_SIZE)
    return RAMP_OF.get(tuple(rgb))


def ramp_shares(pixels):
    counts = {}
    for rgb in pixels.values():
        ramp = ramp_of(rgb)
        counts[ramp] = counts.get(ramp, 0) + 1
    total = sum(counts.values()) or 1
    return {ramp: n / total for ramp, n in counts.items()}


def identity_ramp(pixels):
    """The most used ramp outside the shared wood, plaster and grey: the stall's colour."""
    shares = {r: s for r, s in ramp_shares(pixels).items() if r is not None and r not in SHARED_RAMPS}
    return max(sorted(shares), key=lambda r: shares[r]) if shares else None


def ramp_hue(ramp):
    """Hue in degrees of a ramp's middle shade."""
    r, g, b = zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * ramp + zp.RAMP_SIZE // 2]
    return colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)[0] * 360.0


def hue_gap(ramp_a, ramp_b):
    gap = abs(ramp_hue(ramp_a) - ramp_hue(ramp_b)) % 360.0
    return min(gap, 360.0 - gap)


def ramp_distance(a, b):
    """Half the L1 distance between two images' ramp distributions: 0 same colours, 1 nothing shared."""
    sa, sb = ramp_shares(a), ramp_shares(b)
    return 0.5 * sum(abs(sa.get(k, 0.0) - sb.get(k, 0.0)) for k in set(sa) | set(sb))


def placed(pixels, entry):
    """Opaque pixel positions relative to the paint origin (the tile corner), as the engine draws them."""
    return {(x + entry["x"], y + entry["y"]) for x, y in pixels}


def iou(a, b):
    return len(a & b) / len(a | b) if a | b else 1.0


def body_slots(obj):
    """Packaged slot of each body direction, from the object's own type (shop or facility)."""
    facility = obj["properties"]["type"] in ("toilets", "first_aid")
    return {d: slot for slot, (anim, d) in enumerate(zc.stall_slots(facility)) if anim == "stall"}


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
