"""Absolute sprite verification (PLAN 5.4, D-116). Stdlib only; run with `python3 -I`.

  python3 -I tools/zoo-art/verify_sprites.py --calibrate          # render + check the 1-tile cube
  python3 -I tools/zoo-art/verify_sprites.py build/zoo-art/*/manifest.json

Every check compares measured pixels against ground truth computed analytically from the engine's
projection (zoo_common.project), never against another sprite. Exit status 1 on any failure.
"""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_kind  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

BLENDER = os.environ.get("BLENDER", "/Applications/Blender.app/Contents/MacOS/Blender")
TOL = 1.0  # px
BOUNDS_WINDOW_PX = 100
CENTROID_STEP_MAX = {"walk": 3.0, "walking": 3.0, "swim": 3.0, "fly": 3.0}  # locomotion; anything else: <= 1 px
# A swim frame (M21b, D-3117) is cut at the water surface: its lowest point is the surface itself, not near it.
WATERLINE_TOL = 0.01  # world units
JUVENILE_PREFIX = "juvenile_"
# px: a juvenile's height, measured as D-1601 measures every species (the tallest view of the idle frames), is at
# least this, so a young animal is never a speck (D-1907)
JUVENILE_MIN_HEIGHT = 5.0
# Readability (M10, D-2008), measured on the quantised idle frame 0 of the tallest view (walking for the keeper) at
# every zoom: tall enough, at least two tone groups (palette ramp x dark/mid/light third of the ramp) that each
# cover a real share of the sprite, and a light-to-dark span, so an animal is a shape with markings, not a blob.
READABILITY_MIN_HEIGHT = {0: 8, 1: 4, 2: 2}  # px; zoom 0 is D-1601's floor, halved per level
READABILITY_MIN_GROUPS = 2
READABILITY_MIN_GROUP_SHARE = 0.15
READABILITY_MIN_LUMA_SPAN = 64.0  # Rec. 601 luma, max - min over opaque pixels
# Staff told apart at zoom 0 (M11, D-2113): on the readability frame, as rendered (uniform masks still grey, so the
# staff colours do not count), at least this share of the pixels must sit in different tone groups (half the L1
# distance between the two tone-group distributions).
DISTINCT_PAIRS = [("vet", "zookeeper")]
DISTINCT_MIN_SHARE = 0.25
FAILURES = []


def check(ok, message):
    if not ok:
        FAILURES.append(message)
        print(f"FAIL {message}")
    return ok


def near(a, b, tol=TOL):
    return abs(a - b) <= tol


def is_red(p):
    return p[3] >= zc.ALPHA_OPAQUE_MIN and p[0] > 200 and p[1] < 60 and p[2] < 60


def is_blue(p):
    return p[3] >= zc.ALPHA_OPAQUE_MIN and p[2] > 200 and p[0] < 60 and p[1] < 60


def bbox_where(w, h, rows, pred):
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        for x in range(w):
            if pred(rows[y][x * 4:x * 4 + 4]):
                x0, x1, y0, y1 = min(x0, x), max(x1, x), min(y0, y), max(y1, y)
    return None if x1 < 0 else (x0, y0, x1, y1)


def check_calibration(cube_png):
    """Cube 32x32x32 units centred on the origin: top face is a 64x32 diamond, vertical edges 32 px."""
    w, h, rows = zc.read_png(cube_png)
    ax, ay = w // 2, h // 2
    red = bbox_where(w, h, rows, is_red)
    check(red is not None, "calibration: no red top face pixels")
    if red is None:
        return
    # analytic: top face corners at z = 32 over the footprint corners
    corners = [zc.project(cx, cy, 32.0) for cx, cy in ((-16, -16), (-16, 16), (16, 16), (16, -16))]
    exp_x0 = ax + min(c[0] for c in corners)
    exp_x1 = ax + max(c[0] for c in corners)
    exp_y0 = ay + min(c[1] for c in corners)
    exp_y1 = ay + max(c[1] for c in corners)
    # bbox is inclusive pixel indices: continuous extent [x0, x1+1)
    check(near(red[0], exp_x0) and near(red[2] + 1, exp_x1), f"calibration: top diamond x extent {red[0]}..{red[2] + 1} != {exp_x0}..{exp_x1}")
    check(near(red[1], exp_y0) and near(red[3] + 1, exp_y1), f"calibration: top diamond y extent {red[1]}..{red[3] + 1} != {exp_y0}..{exp_y1}")
    check(near(red[2] + 1 - red[0], 64, 2.0) and near(red[3] + 1 - red[1], 32, 2.0), "calibration: top face is not 64x32 (tips lose <=1 px each side to centre sampling)")
    # vertical edges: the front corner column (x = ay centre) of the blue sides spans 32 px at x = ax - 1 / ax
    for col in (ax - 2, ax + 1):
        ys = [y for y in range(h) if is_blue(rows[y][col * 4:col * 4 + 4])]
        check(bool(ys), f"calibration: no side pixels at column {col}")
        if ys:
            span = ys[-1] + 1 - ys[0]
            check(near(span, 32, 2.0), f"calibration: vertical edge near column {col} spans {span} px, expected 32")
    print(f"calibration: top diamond bbox {red}, anchor ({ax},{ay})")


def run_calibration_render():
    out = os.path.join("build", "zoo-art", "_calibration")
    cmd = [BLENDER, "-b", "-P", os.path.join(HERE, "render_sprites.py"), "--", "--calibrate", "--out", out]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print(res.stdout[-2000:], res.stderr[-2000:])
        sys.exit(2)
    return os.path.join(out, "cube.png")


def marker_ok(manifest_dir, manifest, marker, tag):
    """Footprint marker diamond corners must match the analytic projection relative to the anchor."""
    w, h, rows = zc.read_png(os.path.join(manifest_dir, marker["file"]))
    ax, ay = manifest["anchorPx"]
    bb = zc.opaque_bbox(w, h, rows)
    if not check(bb is not None, f"{tag}: empty footprint marker"):
        return
    corners = zc.footprint_corners_px((ax, ay), tuple(marker["anchorWorld"]), tuple(manifest["footprintTiles"]))
    top, right, bottom, left = corners
    exp = {"x0": left[0], "x1": right[0], "y0": top[1], "y1": bottom[1]}
    got = {"x0": bb[0], "x1": bb[2] + 1, "y0": bb[1], "y1": bb[3] + 1}
    for key in exp:
        check(near(got[key], exp[key]), f"{tag}: marker {key} {got[key]} != analytic {exp[key]:.2f}")
    # top / bottom vertex columns and left / right vertex rows
    def row_extent(y):
        xs = [x for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN]
        return (xs[0], xs[-1] + 1) if xs else None
    mid = row_extent(int(round(left[1])))
    check(mid is not None and near(mid[0], left[0]) and near(mid[1], right[0]), f"{tag}: marker mid-row extent {mid} != ({left[0]:.1f},{right[0]:.1f})")


def sprite_checks(manifest_dir, manifest, img, tag):
    w, h, rows = zc.read_png(os.path.join(manifest_dir, img["file"]))
    ax, ay = manifest["anchorPx"]
    bb = zc.opaque_bbox(w, h, rows)
    if not check(bb is not None, f"{tag}: empty sprite"):
        return None
    marker = manifest["markers"][img["marker"]]
    corners = zc.footprint_corners_px((ax, ay), tuple(marker["anchorWorld"]), tuple(manifest["footprintTiles"]))
    check(bb[0] >= 0 and bb[1] >= 0 and bb[2] < w and bb[3] < h and
          not (bb[0] == 0 or bb[1] == 0 or bb[2] == w - 1 or bb[3] == h - 1), f"{tag}: sprite touches the canvas edge (clipped)")
    # A tall canvas (the 112-unit aviary net, M21c D-3125) widens the window to its own half-size; the clipped check
    # above still holds the sprite inside the canvas.
    window = max(BOUNDS_WINDOW_PX, max(w, h) // 2)
    check(max(ax - bb[0], bb[2] + 1 - ax, ay - bb[1], bb[3] + 1 - ay) <= window,
          f"{tag}: sprite exceeds the +/-{window} px bounds window")
    geo = img["geometry"]
    # silhouette bbox must equal the analytic projection of the model's vertices (+-1 px)
    gx0, gy0, gx1, gy1 = (ax + geo["bboxRel"][0], ay + geo["bboxRel"][1], ax + geo["bboxRel"][2], ay + geo["bboxRel"][3])
    check(near(bb[0], gx0) and near(bb[1], gy0) and near(bb[2] + 1, gx1) and near(bb[3] + 1, gy1),
          f"{tag}: sprite bbox ({bb[0]},{bb[1]},{bb[2] + 1},{bb[3] + 1}) != analytic ({gx0:.1f},{gy0:.1f},{gx1:.1f},{gy1:.1f})")
    # feet on the ground: lowest model z within 0.6 units of the footprint plane (not floating, not sunk)
    # (a vehicle pitched on a slope dips below its anchor; vehicle_guards.py checks its bogies on the pitched rail plane)
    if manifest["kind"] != "vehicle":
        check(abs(geo["zMin"]) <= 0.6, f"{tag}: lowest model z {geo['zMin']:.2f} is not on the ground plane")
    half_w, half_h = manifest["footprintTiles"][0] * 16.0, manifest["footprintTiles"][1] * 16.0
    if manifest["kind"] in ("animal", "peep", "scenery", "stall"):
        for cwx, cwy in geo["contactsWorld"]:
            cpx, cpy = ax + zc.project(cwx, cwy, 0.0)[0], ay + zc.project(cwx, cwy, 0.0)[1]
            # contact verts lie inside the footprint tile (contacts are anchor-relative; the footprint is centred on
            # the tile, so add the anchor back)
            tx, ty = cwx + img["anchorWorld"][0], cwy + img["anchorWorld"][1]
            check(abs(tx) <= half_w + 0.01 and abs(ty) <= half_h + 0.01, f"{tag}: contact ({tx:.1f},{ty:.1f}) outside footprint")
            # ... and the sprite has opaque pixels where those contacts project (within 1 px)
            hit = any(0 <= int(cpx) + dx < w and 0 <= int(cpy) + dy < h and
                      rows[int(cpy) + dy][(int(cpx) + dx) * 4 + 3] >= zc.ALPHA_OPAQUE_MIN
                      for dx in (-1, 0, 1) for dy in (-2, -1, 0, 1))
            check(hit, f"{tag}: no opaque pixel at projected ground contact ({cpx:.1f},{cpy:.1f})")
    if manifest["kind"] in ("scenery", "stall"):
        scenery_checks(manifest, img, geo, tag)
    # weighted centroid, anchor relative
    sx = sy = n = 0
    for y, row in enumerate(rows):
        for x in range(w):
            if row[x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN:
                sx += x + 0.5
                sy += y + 0.5
                n += 1
    return (sx / n - ax, sy / n - ay)


def preview_checks(manifest_dir, img, tag):
    """A stall preview render: drawn, unclipped and small enough for the 112 px new-ride cell."""
    w, h, rows = zc.read_png(os.path.join(manifest_dir, img["file"]))
    bb = zc.opaque_bbox(w, h, rows)
    if not check(bb is not None, f"{tag}: empty preview"):
        return
    check(bb[0] > 0 and bb[1] > 0 and bb[2] < w - 1 and bb[3] < h - 1, f"{tag}: preview touches the canvas edge")
    size = zc.STALL_PREVIEW_SIZE
    check(bb[2] - bb[0] + 1 <= size and bb[3] - bb[1] + 1 <= size, f"{tag}: preview larger than {size}x{size}")


def scenery_checks(manifest, img, geo, tag):
    """Full-tile small scenery is painted at tile-local offset paintOffset (Paint.SmallScenery.cpp: {15,15}
    for occupiesFullTile without vOffsetCentre), so the render anchor must be that point, and the model's
    ground contacts must be centred on the tile centre (0,0) +-1 unit with the lowest vertex on the terrain."""
    want = zc.tile_local_to_centered(*manifest["paintOffset"])
    check(near(img["anchorWorld"][0], want[0], 0.01) and near(img["anchorWorld"][1], want[1], 0.01),
          f"{tag}: anchorWorld {img['anchorWorld'][:2]} != engine paint offset {want}")
    cs = geo["contactsWorld"]
    check(bool(cs), f"{tag}: no ground-contact vertices")
    if cs:
        # anchor-relative contacts, back on the tile centre
        cx = (min(c[0] for c in cs) + max(c[0] for c in cs)) / 2.0 + img["anchorWorld"][0]
        cy = (min(c[1] for c in cs) + max(c[1] for c in cs)) / 2.0 + img["anchorWorld"][1]
        check(near(cx, 0.0) and near(cy, 0.0), f"{tag}: ground contacts centred at ({cx:.2f},{cy:.2f}), not the tile centre")


def juvenile_checks(manifest, name):
    """A juvenile set mirrors the adult one frame for frame, and is never a speck: its idle height (analytic geometry,
    tallest view, as D-1601) is at least JUVENILE_MIN_HEIGHT px."""
    frames = {}
    for img in manifest["images"]:
        frames.setdefault(img["anim"], set()).add((img["frame"], img["dir"]))
    juveniles = [anim for anim in frames if anim.startswith(JUVENILE_PREFIX)]
    if not juveniles:
        return
    for anim in frames:
        if anim.startswith(JUVENILE_PREFIX):
            continue
        check(frames.get(JUVENILE_PREFIX + anim) == frames[anim], f"{name}/{JUVENILE_PREFIX}{anim}: frames differ from {anim}")
    idle = [img["geometry"]["bboxRel"] for img in manifest["images"] if img["anim"] == JUVENILE_PREFIX + "idle"]
    height = max((box[3] - box[1] for box in idle), default=0.0)
    check(height >= JUVENILE_MIN_HEIGHT, f"{name}/{JUVENILE_PREFIX}idle: height {height:.2f}px < {JUVENILE_MIN_HEIGHT}px")
    print(f"{name}: juvenile idle height {height:.2f}px")


def zoom_geometry(img, factor):
    """Analytic bbox (anchor relative, zoom-n px) and projected ground contacts of a zoom-0 image at zoom n."""
    geo = img["geometry"]
    box = [v / factor for v in geo["bboxRel"]]
    contacts = [tuple(c / factor for c in zc.project(x, y, 0.0)) for x, y in geo["contactsWorld"]]
    return box, contacts


def zoom_checks(manifest_dir, manifest, name):
    """Zoom-n sprites (D-2004) against the same analytic geometry divided by 2^n, within 1 zoom-n px: bbox, feet
    row and ground contacts, never clipped by the canvas."""
    sources = {img["file"]: img for img in manifest["images"]}
    for zimg in manifest.get("zoomImages", []):
        factor = 1 << zimg["zoom"]
        tag = f"{name}/{zimg['file']}"
        w, h, rows = zc.read_png(os.path.join(manifest_dir, zimg["file"]))
        ax, ay = manifest["anchorPx"][0] // factor, manifest["anchorPx"][1] // factor
        bb = zc.opaque_bbox(w, h, rows)
        if not check(bb is not None, f"{tag}: empty sprite"):
            continue
        check(not (bb[0] == 0 or bb[1] == 0 or bb[2] == w - 1 or bb[3] == h - 1), f"{tag}: sprite touches the canvas edge")
        box, contacts = zoom_geometry(sources[zimg["source"]], factor)
        gx0, gy0, gx1, gy1 = ax + box[0], ay + box[1], ax + box[2], ay + box[3]
        check(near(bb[0], gx0) and near(bb[1], gy0) and near(bb[2] + 1, gx1) and near(bb[3] + 1, gy1),
              f"{tag}: sprite bbox ({bb[0]},{bb[1]},{bb[2] + 1},{bb[3] + 1}) != analytic ({gx0:.1f},{gy0:.1f},{gx1:.1f},{gy1:.1f})")
        for cx, cy in contacts:
            px, py = int(ax + cx), int(ay + cy)
            hit = any(0 <= px + dx < w and 0 <= py + dy < h and rows[py + dy][(px + dx) * 4 + 3] >= zc.ALPHA_OPAQUE_MIN
                      for dx in (-1, 0, 1) for dy in (-2, -1, 0, 1))
            check(hit, f"{tag}: no opaque pixel at projected ground contact ({ax + cx:.1f},{ay + cy:.1f})")
    levels = manifest.get("zoomLevels", [])
    if levels:
        check(len(manifest["zoomImages"]) == len(levels) * len(manifest["images"]),
              f"{name}: {len(manifest['zoomImages'])} zoom images for {len(manifest['images'])} images x {levels}")
        print(f"{name}: {len(manifest['zoomImages'])} zoom images checked (levels {levels})")


def verify_zoom_package(obj, object_dir, render_dir, manifest, rendered_count):
    """Each packaged zoom-0 image links (engine `zoom` offset: drawn index = index - zoom) to its own zoom-1 image,
    that one to its zoom-2 image, all after every older image (D-2010), and each variant is drawn where the
    geometry projects at that zoom."""
    name = manifest["asset"]
    levels = manifest.get("zoomLevels", [])
    images = obj["images"]
    zoomed = [i for i, e in enumerate(images) if is_zoom_path(e["path"])]
    if not levels:
        check(not zoomed and all("zoom" not in e for e in images), f"{name} package: zoom images without zoomSprites")
        return
    check(zoomed == list(range(len(images) - len(zoomed), len(images))), f"{name} package: zoom images are not last")
    check(len(zoomed) == len(levels) * rendered_count, f"{name} package: {len(zoomed)} zoom images, expected "
          f"{len(levels)} x {rendered_count}")
    ax, ay = manifest["anchorPx"]
    zoom_entries = {(z["anim"], z["frame"], z["dir"], z["zoom"]): z for z in manifest.get("zoomImages", [])}
    for i, img in zip(zc.packaged_indices(manifest), zc.ordered_manifest_images(manifest)):
        index = i
        linked = True
        for level in levels:
            factor = 1 << level
            entry = images[index]
            tag = f"{name} package/{entry['path']} zoom {level}"
            if not check("zoom" in entry, f"{tag}: no zoom variant"):
                linked = False
                break
            index = index - entry["zoom"]
            if not check(rendered_count <= index < len(images), f"{tag}: variant index {index} out of range"):
                linked = False
                break
            variant = images[index]
            want = f"_z{level}_{img['anim']}_f{img['frame']:02d}_d{img['dir']}.png"
            check(variant["path"].endswith(want), f"{tag}: variant {variant['path']} is not {want}")
            zimg = zoom_entries.get((img["anim"], img["frame"], img["dir"], level), {})
            remap_checks(object_dir, variant, render_dir, zimg.get("mask"), (ax // factor, ay // factor),
                         f"{tag} variant", 0)
            w, h, _rows = zc.read_png(os.path.join(object_dir, variant["path"]))
            box, _contacts = zoom_geometry(img, factor)
            px0, py0 = variant["x"], variant["y"]
            check(near(px0, box[0]) and near(py0, box[1]) and near(px0 + w, box[2]) and near(py0 + h, box[3]),
                  f"{tag}: drawn extent ({px0},{py0},{px0 + w},{py0 + h}) != analytic "
                  f"({box[0]:.1f},{box[1]:.1f},{box[2]:.1f},{box[3]:.1f})")
        if linked:
            check("zoom" not in images[index], f"{name} package: zoom-{levels[-1]} image {index} links further")


def tone_group(index):
    """(ramp, third) for the 12-shade ramps 10..225; every other palette index is its own group."""
    if 10 <= index <= 225:
        return ((index - 10) // 12, ((index - 10) % 12) // 4)
    return (index, None)


def luma(rgb):
    return 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]


def allowlist(manifest):
    ramps = manifest.get("rampAllowlist")
    return None if ramps is None else tuple(ramps)


def tone_shares(width, rows, ramps=None):
    """{tone group: share of opaque pixels} and the opaque pixels of an RGBA sprite as the engine imports it (with
    the asset's palette ramp allowlist, D-2403)."""
    index_of = {rgb: i for i, rgb in enumerate(zp.standard_palette())}
    quantised = [zp.quantise_row(bytes(row), ramps) for row in rows]
    pixels = [tuple(row[x * 4:x * 4 + 3]) for row in quantised for x in range(width) if row[x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN]
    counts = {}
    for rgb in pixels:
        group = tone_group(index_of[rgb])
        counts[group] = counts.get(group, 0) + 1
    return {group: n / len(pixels) for group, n in counts.items()} if pixels else {}, pixels, quantised


def readability(width, height, rows, ramps=None):
    """(height px, tone-group shares largest first, luma span) of an RGBA sprite as the engine imports it."""
    by_group, pixels, quantised = tone_shares(width, rows, ramps)
    if not pixels:
        return 0, [], 0.0
    bb = zc.opaque_bbox(width, height, quantised)
    shares = sorted(by_group.values(), reverse=True)
    lumas = [luma(rgb) for rgb in pixels]
    return bb[3] - bb[1] + 1, shares, max(lumas) - min(lumas)


def readability_frame(manifest):
    """The image readability is judged on: frame 0 of idle (walking for a peep, the scenery pose for scenery, M14)
    in its tallest view."""
    anim = {"peep": "walking", "scenery": "scenery"}.get(manifest["kind"], "idle")
    frames = [img for img in manifest["images"] if img["anim"] == anim and img["frame"] == 0]
    return max(frames, key=lambda img: (img["geometry"]["bboxRel"][3] - img["geometry"]["bboxRel"][1], -img["dir"]))


def distinct_checks(manifest_paths):
    """D-2113: each pair of staff sprites differs at zoom 0 in at least DISTINCT_MIN_SHARE of its tone groups."""
    by_asset = {}
    for path in manifest_paths:
        manifest = json.load(open(path))
        if manifest.get("kind") == "peep":
            by_asset[manifest["asset"]] = (os.path.dirname(path), manifest)
    for a, b in DISTINCT_PAIRS:
        if a not in by_asset or b not in by_asset:
            continue
        shares = []
        for asset in (a, b):
            mdir, manifest = by_asset[asset]
            width, _, rows = zc.read_png(os.path.join(mdir, readability_frame(manifest)["file"]))
            shares.append(tone_shares(width, rows, allowlist(manifest))[0])
        groups = set(shares[0]) | set(shares[1])
        differ = sum(abs(shares[0].get(g, 0.0) - shares[1].get(g, 0.0)) for g in groups) / 2
        summary = f"{a} vs {b} at zoom 0: {differ:.2f} of the pixels in different tone groups"
        if differ >= DISTINCT_MIN_SHARE:
            print(f"{summary}: ok")
        else:
            check(False, f"{summary} < {DISTINCT_MIN_SHARE}")


def readability_checks(manifest_dir, manifest, name):
    if manifest["kind"] not in ("animal", "peep", "scenery"):  # scenery from M14 (D-2414), zoom 0 only
        return
    if manifest["kind"] == "scenery" and manifest["asset"] not in zc.ASSET_IDS:
        return  # test fixtures (remap_cube) are not art
    tallest = readability_frame(manifest)
    for level in [0] + manifest.get("zoomLevels", []):
        file = tallest["file"] if level == 0 else f"z{level}_{tallest['file']}"
        height, shares, span = readability(*zc.read_png(os.path.join(manifest_dir, file)), allowlist(manifest))
        groups = sum(1 for share in shares if share >= READABILITY_MIN_GROUP_SHARE)
        problems = []
        if height < READABILITY_MIN_HEIGHT[level]:
            problems.append(f"height {height}px < {READABILITY_MIN_HEIGHT[level]}px")
        if groups < READABILITY_MIN_GROUPS:
            problems.append(f"{groups} tone group(s) >= {READABILITY_MIN_GROUP_SHARE:.0%}")
        if span < READABILITY_MIN_LUMA_SPAN:
            problems.append(f"luma span {span:.1f} < {READABILITY_MIN_LUMA_SPAN:.0f}")
        summary = (f"{name} readability zoom {level} ({file}): height {height}px, tone groups "
                   f"{[round(v, 2) for v in shares[:4]]}, luma span {span:.1f}")
        if not problems:
            print(f"{summary}: ok")
        else:
            check(False, f"{summary}: {'; '.join(problems)}")


REMAP_MIN_MASKED_PX = 4  # a zoom-0 image of a masked asset recolours at least this many pixels
CHANNEL_INDEX_TYPE = {"primary": "primaryRemap", "secondary": "secondaryRemap", "tertiary": "tertiaryRemap",
                      None: "normal"}


def remap_checks(object_dir, entry, render_dir, mask_file, anchor, tag, min_masked):
    """Recolour masks (D-2012), on the packaged image as the engine imports it: a pixel is in a remap range exactly
    when the mask render marks it with that channel, and every other pixel is a normal palette index."""
    index_of = {rgb: i for i, rgb in enumerate(zp.standard_palette())}
    w, h, rows = zc.read_png(os.path.join(object_dir, entry["path"]))
    mask = zc.read_png(os.path.join(render_dir, mask_file))[2] if mask_file else None
    masked = wrong = 0
    for j in range(h):
        for i in range(w):
            px = rows[j][i * 4:i * 4 + 4]
            if px[3] < zc.ALPHA_OPAQUE_MIN:
                continue
            channel = None
            if mask is not None:
                rx, ry = anchor[0] + entry["x"] + i, anchor[1] + entry["y"] + j
                channel = zp.mask_channel(mask[ry][rx * 4:rx * 4 + 4])
            masked += channel is not None
            index = index_of.get(tuple(px[:3]))
            wrong += index is None or zp.index_type(index) != CHANNEL_INDEX_TYPE[channel]
    check(wrong == 0, f"{tag}: {wrong} pixel(s) whose palette range does not match the recolour mask")
    if mask is not None:
        check(masked >= min_masked, f"{tag}: {masked} masked pixel(s) < {min_masked}")
    return masked


def is_zoom_path(path):
    """Packaged zoom images are `images/<asset>_z<n>_<anim>_f<frame>_d<dir>.png` (zoom_sprites.py)."""
    return re.search(r"_z[12]_", path) is not None


def verify_package(object_dir, render_dir, manifest):
    """Check the packaged object as the engine reads it: draw each cropped image at anchor + (x, y) and
    compare its footprint with the analytic projection of the model geometry (+-1 px)."""
    name = manifest["asset"]
    obj = json.load(open(os.path.join(object_dir, "object.json")))
    imgs = (zc.stall_packaged_images(manifest) if manifest["kind"] == "stall"
            else zc.flatride_packaged_images(manifest) if manifest["kind"] == "flatride"
            else vehicle_kind.packaged_images(manifest) if manifest["kind"] == "vehicle"
            else zc.ordered_manifest_images(manifest))
    # The dung pile and the shadow are drawn by make_dung.py and make_shadow.py, not rendered: not checked here. An
    # animation appended after the dung pile (D-3610) sits one past it, where packaged_indices places it.
    props = obj.get("properties", {})
    drawn = {props.get("dungImage"), props.get("shadowImage")}
    rendered = [e for k, e in enumerate(obj["images"]) if not is_zoom_path(e["path"]) and k not in drawn]
    check(len(rendered) == len(imgs), f"{name} package: {len(rendered)} images != {len(imgs)} rendered")
    indices = zc.packaged_indices(manifest) if manifest.get("appended") else range(len(imgs))
    entries = [obj["images"][k] for k in indices if k < len(obj["images"])]
    text = open(os.path.join(object_dir, "object.json")).read()
    check('"$' not in text, f"{name} package: contains a $-prefixed reference")
    ax, ay = manifest["anchorPx"]
    masked_px = 0
    for entry, img in zip(entries, imgs):
        w, h, rows = zc.read_png(os.path.join(object_dir, entry["path"]))
        if img.get("preview"):
            size = zc.STALL_PREVIEW_SIZE
            check((w, h, entry["x"], entry["y"], entry.get("format")) == (size, size, 0, 0, "raw"),
                  f"{name} package/{entry['path']}: preview is {w}x{h} at ({entry['x']},{entry['y']}) "
                  f"format {entry.get('format')}, not {size}x{size} raw at (0,0)")
            continue
        if img.get("base"):
            # a flat ride's rider image is the difference from the structure under it (M22a): its placement against
            # the seats is carousel_guards.py's check, against the model's numbers, not the whole scene's extent
            masked_px += remap_checks(object_dir, entry, render_dir, img.get("mask"), (ax, ay),
                                      f"{name} package/{entry['path']}", 0)
            continue
        gx0, gy0, gx1, gy1 = (ax + img["geometry"]["bboxRel"][0], ay + img["geometry"]["bboxRel"][1],
                              ax + img["geometry"]["bboxRel"][2], ay + img["geometry"]["bboxRel"][3])
        # engine: image pixel (i, j) is drawn at anchor + (x + i, y + j) relative to the render's anchor pixel
        px0, py0 = ax + entry["x"], ay + entry["y"]
        tag = f"{name} package/{entry['path']}"
        check(near(px0, gx0) and near(py0, gy0) and near(px0 + w, gx1) and near(py0 + h, gy1),
              f"{tag}: drawn extent ({px0},{py0},{px0 + w},{py0 + h}) != analytic ({gx0:.1f},{gy0:.1f},{gx1:.1f},{gy1:.1f})")
        if manifest["kind"] in ("animal", "peep"):
            check(near(py0 + h, ay + img["geometry"]["bboxRel"][3]) , f"{tag}: feet row mismatch")
        masked_px += remap_checks(object_dir, entry, render_dir, img.get("mask"), (ax, ay), tag, REMAP_MIN_MASKED_PX)
    verify_zoom_package(obj, object_dir, render_dir, manifest, len(imgs))
    masks = f", {masked_px} recolourable px at zoom 0" if any("mask" in img for img in imgs) else ""
    print(f"{name}: package {object_dir}: {len(obj['images'])} images checked{masks}")


def verify_icons(mdir, manifest, objects_root):
    """Window icons (M24b): each render is its cell, opaque somewhere and clear of the 1 px outline margin; packaged, each
    is in its target object at (0, 0), the cell's size, with an outline (aquarium_icon_guards measures the rest)."""
    name = manifest["asset"]
    for img in manifest["images"]:
        tag = f"{name}/{img['file']}"
        w, h, rows = zc.read_png(os.path.join(mdir, img["file"]))
        check([w, h] == img["cell"], f"{tag}: render {w}x{h} is not its {img['cell']} cell")
        bb = zc.opaque_bbox(w, h, rows)
        check(bb is not None, f"{tag}: blank")
        if bb is not None:
            check(bb[0] >= 1 and bb[1] >= 1 and bb[2] <= w - 2 and bb[3] <= h - 2, f"{tag}: touches the outline margin")
        if objects_root is None:
            continue
        folder = zc.packaged_dir(objects_root, img["target"])
        obj = json.load(open(os.path.join(folder, "object.json")))
        entry = next((e for e in obj["images"] if e["path"] == f"images/{img['file']}"), None)
        check(entry is not None, f"{tag}: not packaged in {img['target']}")
        if entry is None:
            continue
        pw, ph, _ = zc.read_png(os.path.join(folder, entry["path"]))
        check((entry["x"], entry["y"], [pw, ph]) == (0, 0, img["cell"]), f"{tag}: packaged at ({entry['x']},"
              f"{entry['y']}) {pw}x{ph}, not its cell at (0, 0)")
    print(f"{name}: {len(manifest['images'])} icons checked")


def verify_building(mdir, manifest, object_dir):
    """A building (M24c): each whole view against the model's analytic projection like any sprite; each slice inside
    its tile's screen column with its lowest row on the tile's bottom vertex (+-1 px); packaged, the previews raw at
    the cell corner and every slice where its render put it (aquarium_guards measures the rest)."""
    name = manifest["asset"]
    ax, ay = manifest["anchorPx"]
    for mi, marker in enumerate(manifest["markers"]):
        marker_ok(mdir, manifest, marker, f"{name} marker{mi}")
    for img in manifest["images"]:
        tag = f"{name}/{img['file']}"
        if img.get("preview"):
            preview_checks(mdir, img, tag)
        elif img["anim"] == "whole":
            sprite_checks(mdir, manifest, {**img, "marker": 0}, tag)
        else:
            w, h, rows = zc.read_png(os.path.join(mdir, img["file"]))
            bb = zc.opaque_bbox(w, h, rows)
            if not check(bb is not None, f"{tag}: empty slice"):
                continue
            x0, x1, bottom = zc.building_tile_column(img["tile"])
            check(bb[0] - ax >= x0 and bb[2] + 1 - ax <= x1, f"{tag}: x {bb[0] - ax}..{bb[2] + 1 - ax} leaves the "
                  f"tile column {x0}..{x1}")
            check(near(bb[3] + 1 - ay, bottom), f"{tag}: bottom row {bb[3] + 1 - ay} is not the tile's bottom vertex "
                  f"{bottom}")
    print(f"{name}: {len(manifest['images'])} images, {len(manifest['markers'])} markers checked")
    if not object_dir:
        return
    obj = json.load(open(os.path.join(object_dir, "object.json")))
    imgs = zc.building_packaged_images(manifest)
    check(len(obj["images"]) >= len(imgs), f"{name} package: {len(obj['images'])} images < {len(imgs)} rendered")
    for entry, img in zip(obj["images"], imgs):
        w, h, rows = zc.read_png(os.path.join(object_dir, entry["path"]))
        tag = f"{name} package/{entry['path']}"
        if img.get("preview"):
            size = zc.STALL_PREVIEW_SIZE
            check((w, h, entry["x"], entry["y"], entry.get("format")) == (size, size, 0, 0, "raw"),
                  f"{tag}: preview is {w}x{h} at ({entry['x']},{entry['y']}), not {size}x{size} raw at (0,0)")
            continue
        rw, rh, rrows = zc.read_png(os.path.join(mdir, img["file"]))
        bx0, by0, bx1, by1 = zc.opaque_bbox(rw, rh, rrows)
        check((entry["x"], entry["y"], w, h) == (bx0 - ax, by0 - ay, bx1 - bx0 + 1, by1 - by0 + 1),
              f"{tag}: packaged at ({entry['x']},{entry['y']}) {w}x{h}, not where its render put it")
    print(f"{name}: package {object_dir}: {len(imgs)} building images checked")


def verify_manifest(path, object_dir=None, objects_root=None):
    manifest = json.load(open(path))
    if manifest.get("kind") == "calibration":
        check_calibration(os.path.join(os.path.dirname(path), manifest["cube"]))
        return
    if manifest.get("kind") == "icon":
        # an icon asset's targets resolve from the objects root (a staged primary target is not where the rest live)
        verify_icons(os.path.dirname(path), manifest, objects_root)
        return
    if manifest.get("kind") == "building":
        verify_building(os.path.dirname(path), manifest, object_dir)
        return
    mdir = os.path.dirname(path)
    name = manifest["asset"]
    for mi, marker in enumerate(manifest["markers"]):
        marker_ok(mdir, manifest, marker, f"{name} marker{mi}")
    track = {}
    for img in manifest["images"]:
        tag = f"{name}/{img['file']}"
        if img.get("preview"):  # a stall's new-ride preview is a close-up, not placed in the world (D-3007)
            preview_checks(mdir, img, tag)
            continue
        c = sprite_checks(mdir, manifest, img, tag)
        if img["anim"] in manifest.get("waterline", []):
            z_min = img["geometry"]["zMin"]
            check(abs(z_min) <= WATERLINE_TOL, f"{tag}: swim frame's lowest point z {z_min:.3f} is not the water surface")
        if c is not None:
            track.setdefault((img["anim"], img["dir"]), {})[img["frame"]] = c
    # (c) per-animation centroid stability per direction; a juvenile animation has its adult one's limit
    for (anim, d), frames in track.items():
        if manifest["kind"] in ("wall", "vehicle"):  # a vehicle's slots are poses, not an animation
            continue
        order = sorted(frames)
        base = anim[len(JUVENILE_PREFIX):] if anim.startswith(JUVENILE_PREFIX) else anim
        limit = manifest.get("centroidStepMax", {}).get(base, CENTROID_STEP_MAX.get(base, 1.0))
        for f0, f1 in zip(order, order[1:] + order[:1]):
            step = max(abs(frames[f0][0] - frames[f1][0]), abs(frames[f0][1] - frames[f1][1]))
            check(step <= limit, f"{name}/{anim} dir{d}: centroid jumps {step:.2f}px between frames {f0}->{f1} (limit {limit})")
    juvenile_checks(manifest, name)
    zoom_checks(mdir, manifest, name)
    readability_checks(mdir, manifest, name)
    print(f"{name}: {len(manifest['images'])} images, {len(manifest['markers'])} markers checked")
    if object_dir:
        verify_package(object_dir, mdir, manifest)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--calibrate", action="store_true")
    ap.add_argument("--objects", default=None,
                    help="root dir of packaged objects; also verify data/zoo/objects/<id> for each manifest")
    ap.add_argument("manifests", nargs="*")
    args = ap.parse_args()
    if args.calibrate:
        check_calibration(run_calibration_render())
    for m in args.manifests:
        object_dir = None
        if args.objects:
            asset = os.path.basename(os.path.dirname(os.path.abspath(m)))
            object_dir = zc.object_dir(args.objects, asset)
        verify_manifest(m, object_dir, args.objects)
    distinct_checks(args.manifests)
    if FAILURES:
        print(f"{len(FAILURES)} check(s) failed")
        sys.exit(1)
    print("OK")


main()
