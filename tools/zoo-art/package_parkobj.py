"""Package rendered sprites into an open JSON object (object.json + images/*.png), optionally a .parkobj zip.

  python3 -I tools/zoo-art/package_parkobj.py build/zoo-art/<asset>/ --object art/zoo/<asset>.object.json \
      --out data/zoo/objects/<id>/ [--zip]

Each PNG is cropped to its opaque bbox (alpha >= 128, matching ImageImporter.cpp:377), quantised to the
engine's StandardPalette (zoo_palette.py; the importer turns non-palette colours transparent) and gets
x = -(anchorX - cropX), y = -(anchorY - cropY): the engine draws image pixel (i, j) at
screen + (x + i, y + j), so pixel (anchorX, anchorY) of the render lands on the entity's screen point.
Image order is frame-major, direction-minor per animation (index = offset + frame*dirs + dir), with the
animation `offset` recorded in the object properties. Fails on any `$`-prefixed image reference.
Output is deterministic (fixed PNG compression, sorted JSON keys only where the template defines them).
"""
import argparse
import json
import os
import shutil
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402
import make_dung  # noqa: E402

JUVENILE_PREFIX = "juvenile_"
SPEC_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "art", "zoo")


def ramp_allowlist(manifest, anim=None):
    """The manifest's `rampAllowlist` as the quantiser takes it (a tuple of ramps), or None (M14, D-2403). An
    animation may carry its own (`animationRamps`, D-3610: the capybara's swim adds the foam's ramps to its coat's)."""
    ramps = manifest.get("animationRamps", {}).get(anim, manifest.get("rampAllowlist"))
    return None if ramps is None else tuple(ramps)


def table_order(anims, appended, dirs=4):
    return zc.table_order(anims, appended, dirs)


def table_offsets(anims, appended, dirs=4):
    return zc.table_offsets(anims, appended, dirs)


def crop(path, anchor, mask_path=None, ramps=None):
    """Crop to the opaque bbox and quantise; with a mask render, masked pixels go to their remap range (D-2012).
    `ramps` restricts unmasked pixels to those palette ramps (D-2403)."""
    w, h, rows = zc.read_png(path)
    bb = zc.opaque_bbox(w, h, rows)
    if bb is None:
        raise SystemExit(f"{path}: fully transparent image")
    x0, y0, x1, y1 = bb
    mask = None
    if mask_path is not None:
        mw, mh, mask = zc.read_png(mask_path)
        if (mw, mh) != (w, h):
            raise SystemExit(f"{mask_path}: {mw}x{mh} mask for a {w}x{h} image")
    # Snap to the game palette: the engine drops any pixel that is not an exact palette colour.
    cropped = [zp.quantise_row(bytes(rows[y][x0 * 4:(x1 + 1) * 4]), ramps) if mask is None else
               zp.quantise_masked_row(bytes(rows[y][x0 * 4:(x1 + 1) * 4]), bytes(mask[y][x0 * 4:(x1 + 1) * 4]), ramps)
               for y in range(y0, y1 + 1)]
    return (x1 - x0 + 1, y1 - y0 + 1, cropped), (-(anchor[0] - x0), -(anchor[1] - y0))


def place_preview(path, size, ramps=None):
    """The preview render cropped, quantised and centred on a transparent `size` x `size` canvas (D-3007): the
    new-ride window draws it at its cell corner with no offset, as a raw (not RLE) image so the cell mask applies."""
    (w, h, rows), _ = crop(path, (0, 0), None, ramps)
    if w > size or h > size:
        raise SystemExit(f"{path}: preview {w}x{h} does not fit a {size}x{size} cell")
    left, top = (size - w) // 2, (size - h) // 2
    canvas = [bytearray(size * 4) for _ in range(size)]
    for y, row in enumerate(rows):
        canvas[top + y][left * 4:(left + w) * 4] = row
    return canvas


def package_stall(manifest, render_dir, img_dir):
    """A stall's image entries in the slot order the paint code reads (zoo_common.stall_slots)."""
    anchor, ramps = tuple(manifest["anchorPx"]), ramp_allowlist(manifest)
    entries, written = [], {}
    for img in zc.stall_packaged_images(manifest):
        name = f"{manifest['asset']}_{img['anim']}_f{img['frame']:02d}_d{img['dir']}.png"
        source = os.path.join(render_dir, img["file"])
        if img["anim"] == "preview":
            if name not in written:
                size = zc.STALL_PREVIEW_SIZE
                zc.write_png(os.path.join(img_dir, name), size, size, place_preview(source, size, ramps))
                written[name] = {"path": f"images/{name}", "x": 0, "y": 0, "format": "raw"}
        elif name not in written:
            (w, h, rows), (x, y) = crop(source, anchor, None, ramps)
            zc.write_png(os.path.join(img_dir, name), w, h, rows)
            written[name] = {"path": f"images/{name}", "x": x, "y": y}
        entries.append(dict(written[name]))
    return entries


def rider_difference(path, base_path):
    """A rider render less the structure render under it (M22a): pixels that equal the structure's become transparent,
    so whatever of the structure stands in front of a rider keeps hiding it when the engine draws the rider image
    over the structure frame. Written next to the render as `diff_<file>`; returns that path."""
    w, h, rows = zc.read_png(path)
    bw, bh, base = zc.read_png(base_path)
    if (bw, bh) != (w, h):
        raise SystemExit(f"{path}: {w}x{h} render over a {bw}x{bh} structure render")
    out = []
    for row, under in zip(rows, base):
        line = bytearray(row)
        for x in range(w):
            if row[x * 4:x * 4 + 4] == under[x * 4:x * 4 + 4]:
                line[x * 4:x * 4 + 4] = b"\x00\x00\x00\x00"
        out.append(line)
    diff = os.path.join(os.path.dirname(path), "diff_" + os.path.basename(path))
    zc.write_png(diff, w, h, out)
    return diff


def package_flatride(manifest, render_dir, img_dir):
    """A flat ride's image entries in the slot order MerryGoRound.cpp reads (zoo_common.flatride_slots)."""
    anchor, ramps = tuple(manifest["anchorPx"]), ramp_allowlist(manifest)
    try:
        images = zc.flatride_packaged_images(manifest)
    except ValueError as error:
        raise SystemExit(str(error))
    entries, preview_entry = [], None
    for img in images:
        if img["anim"] == "preview":
            if preview_entry is None:
                name = f"{manifest['asset']}_preview.png"
                size = zc.STALL_PREVIEW_SIZE
                zc.write_png(os.path.join(img_dir, name), size, size,
                             place_preview(os.path.join(render_dir, img["file"]), size, ramps))
                preview_entry = {"path": f"images/{name}", "x": 0, "y": 0, "format": "raw"}
            entries.append(dict(preview_entry))
            continue
        source = os.path.join(render_dir, img["file"])
        if img["anim"] == "riders":
            source = rider_difference(source, os.path.join(render_dir, img["base"]))
        mask = os.path.join(render_dir, img["mask"]) if "mask" in img else None
        (w, h, rows), (x, y) = crop(source, anchor, mask, ramps)
        name = f"{manifest['asset']}_{img['anim']}_f{img['frame']:02d}.png"
        zc.write_png(os.path.join(img_dir, name), w, h, rows)
        entries.append({"path": f"images/{name}", "x": x, "y": y})
    return entries


def opaque_pixels(path, anchor):
    """{anchor-relative (x, y): rgb} of a render's pixels the importer keeps."""
    w, h, rows = zc.read_png(path)
    return {(x - anchor[0], y - anchor[1]): bytes(rows[y][x * 4:x * 4 + 3])
            for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}


def union_misses(whole, slices):
    """Pixels where the slices drawn back to front (`slices` in draw order) differ from the whole render with no match
    within 1 px either way: a seam's or an edge's off-by-one is tolerated, a slice out of place is not."""
    drawn = {}
    for pixels in slices:
        drawn.update(pixels)
    misses = []
    for k in set(whole) | set(drawn):
        want, got = whole.get(k), drawn.get(k)
        if want == got:
            continue
        near = [(k[0] + dx, k[1] + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)]
        if not any(whole.get(n) == got or drawn.get(n) == want for n in near):
            misses.append(k)
    return misses


def package_building(manifest, render_dir, img_dir):
    """A building's image entries (M24c, D-3420) in the slot order the aquarium's paint reads
    (zoo_common.building_slots): the preview three times, then each view's nine tile slices, every slice anchored on
    the centre tile's top corner. Refuses slices that do not give back each view's whole render."""
    anchor, ramps = tuple(manifest["anchorPx"]), ramp_allowlist(manifest)
    try:
        images = zc.building_packaged_images(manifest)
    except ValueError as error:
        raise SystemExit(str(error))
    order = zc.building_draw_order()
    for whole in (img for img in manifest["images"] if img["anim"] == "whole"):
        view = whole["dir"]
        by_tile = {img["tile"]: img for img in manifest["images"] if img["anim"] == "slice" and img["dir"] == view}
        slices = [opaque_pixels(os.path.join(render_dir, by_tile[t]["file"]), anchor) for t in order]
        misses = union_misses(opaque_pixels(os.path.join(render_dir, whole["file"]), anchor), slices)
        if misses:
            raise SystemExit(f"{manifest['asset']}: view {view}'s slices miss the whole render at {len(misses)} px, "
                             f"e.g. {sorted(misses)[:3]}")
    entries, preview_entry = [], None
    for img in images:
        if img["anim"] == "preview":
            if preview_entry is None:
                name = f"{manifest['asset']}_preview.png"
                size = zc.STALL_PREVIEW_SIZE
                zc.write_png(os.path.join(img_dir, name), size, size,
                             place_preview(os.path.join(render_dir, img["file"]), size, ramps))
                preview_entry = {"path": f"images/{name}", "x": 0, "y": 0, "format": "raw"}
            entries.append(dict(preview_entry))
            continue
        (w, h, rows), (x, y) = crop(os.path.join(render_dir, img["file"]), anchor, None, ramps)
        name = f"{manifest['asset']}_v{img['dir']}_t{img['tile']}.png"
        zc.write_png(os.path.join(img_dir, name), w, h, rows)
        entries.append({"path": f"images/{name}", "x": x, "y": y})
    return entries


def merge_building(manifest, render_dir, objects_root):
    """A house (M26, D-3746): its building images become the first images of its object, which keeps every other field
    and its window icons (after them, `package_icons`); the object's other PNGs are replaced. The object is the
    theme's ride object when it exists, else its stage (zoo_common.merge_target)."""
    object_id = zc.ASSET_IDS[manifest["asset"]]
    folder, obj = zc.merge_target(objects_root, object_id)
    img_dir = os.path.join(folder, "images")
    icons = [e for e in obj.get("images", []) if e.get("path", "").startswith(ICON_PREFIX)]
    for entry in obj.get("images", []):
        path = os.path.normpath(os.path.join(folder, entry.get("path", "")))
        if entry in icons or os.path.dirname(path) != os.path.normpath(img_dir):
            continue  # an icon, or a placeholder borrowed from another object
        if os.path.isfile(path):
            os.remove(path)
    os.makedirs(img_dir, exist_ok=True)
    merged = {**obj, "images": package_building(manifest, render_dir, img_dir) + icons}
    merged.pop("placeholderArt", None)
    text = json.dumps(merged, indent=2) + "\n"
    if '"$' in text:
        raise SystemExit(f"{object_id}: contains a '$' reference")
    with open(os.path.join(folder, "object.json"), "w", encoding="utf-8") as fh:
        fh.write(text)
    print(f"merged {len(merged['images']) - len(icons)} building images -> {folder}")


def package_vehicle(manifest, render_dir, img_dir):
    """A vehicle's image entries in the order RideObject.cpp allocates them (vehicle_kind.packaged_images): three
    previews, then each car's 104 images. A rear cab's entries point at the front cab's PNGs (D-3209)."""
    anchor, ramps = tuple(manifest["anchorPx"]), ramp_allowlist(manifest)
    try:
        images = vk.packaged_images(manifest)
    except ValueError as error:
        raise SystemExit(str(error))
    entries, written = [], {}
    for img in images:
        if img["file"] not in written:
            source = os.path.join(render_dir, img["file"])
            if img["anim"] == "preview":
                name = f"{manifest['asset']}_preview.png"
                size = zc.STALL_PREVIEW_SIZE
                zc.write_png(os.path.join(img_dir, name), size, size, place_preview(source, size, ramps))
                written[img["file"]] = {"path": f"images/{name}", "x": 0, "y": 0, "format": "raw"}
            else:
                mask = os.path.join(render_dir, img["mask"]) if "mask" in img else None
                (w, h, rows), (x, y) = crop(source, anchor, mask, ramps)
                name = f"{manifest['asset']}_{img['anim']}_{img['group']}_r{img['rank']}_y{img['yaw']:02d}.png"
                zc.write_png(os.path.join(img_dir, name), w, h, rows)
                written[img["file"]] = {"path": f"images/{name}", "x": x, "y": y}
        entries.append(dict(written[img["file"]]))
    return entries


# The outline round a window icon (M24b): palette index 10, the darkest grey, so the icon reads on any window colour.
ICON_OUTLINE = (23, 35, 35, 255)
ICON_PREFIX = "images/icon_"


def outlined_icon(path, ramps):
    """An icon render quantised to its ramps, with a 1 px outline on every transparent pixel that touches it (4-way).
    The render is the cell; the renderer left the margin the outline takes."""
    w, h, rows = zc.read_png(path)
    quantised = [bytearray(zp.quantise_row(bytes(row), ramps)) for row in rows]

    def opaque(x, y):
        return 0 <= x < w and 0 <= y < h and quantised[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN

    if not any(opaque(x, y) for y in range(h) for x in range(w)):
        raise SystemExit(f"{path}: fully transparent icon")
    out = [bytearray(row) for row in quantised]
    for y in range(h):
        for x in range(w):
            if opaque(x, y):
                continue
            out[y][x * 4:x * 4 + 4] = (bytes(ICON_OUTLINE) if any(opaque(x + dx, y + dy) for dx, dy in
                                                                  ((1, 0), (-1, 0), (0, 1), (0, -1)))
                                       else b"\x00\x00\x00\x00")
    return w, h, out


def merge_icon_entries(obj, slot, entries):
    """`obj` with its icon images set: a species' only image (image 0), the aquarium's or a house's tail (after its own
    images, replacing any earlier icons), or an entity species' display icon (M26, D-3733: after every other image,
    with `display.icon` pointing at it when the species has a display block). An object whose only image is the icon
    is final art, so its placeholder flag goes; the aquarium keeps its own (its building is another asset's)."""
    merged = dict(obj)
    kept = [e for e in obj.get("images", []) if not e.get("path", "").startswith(ICON_PREFIX)]
    if slot == "image0":
        if len(entries) != 1:
            raise SystemExit(f"{obj['id']}: {len(entries)} icons for image 0")
        merged.pop("placeholderArt", None)
        merged["images"] = entries
    elif slot == "tail":
        merged["images"] = kept + entries
    elif slot == "display":
        if len(entries) != 1:
            raise SystemExit(f"{obj['id']}: {len(entries)} display icons")
        merged["images"] = kept + entries
        display = obj.get("properties", {}).get("display")
        if display is not None:
            merged["properties"] = {**obj["properties"], "display": {**display, "icon": len(kept)}}
    else:
        raise SystemExit(f"{obj['id']}: unknown icon slot {slot!r}")
    return merged


def package_icons(manifest, render_dir, objects_root):
    """Window icons (M24b, D-3419), merged into their target objects in render order: each target keeps its other
    images and every other field; its old icon PNGs are replaced."""
    by_target = {}
    for img in manifest["images"]:
        by_target.setdefault(img["target"], []).append(img)
    for target, imgs in by_target.items():
        # a target that does not exist yet (an M26 house theme) is staged (zoo_common.merge_target); a species must
        # exist, its icon going after its own images
        folder, obj = zc.merge_target(objects_root, target)
        img_dir = os.path.join(folder, "images")
        os.makedirs(img_dir, exist_ok=True)
        slots = {img["slot"] for img in imgs}
        if len(slots) != 1:
            raise SystemExit(f"{target}: icons for more than one slot {sorted(slots)}")
        if slots == {"image0"}:
            for old in obj.get("images", []):
                stale = os.path.join(folder, old["path"])
                if os.path.isfile(stale):
                    os.remove(stale)
        entries = []
        for img in imgs:
            w, h, rows = outlined_icon(os.path.join(render_dir, img["file"]), tuple(img["rampAllowlist"]))
            name = f"icon_{img['anim']}.png"
            zc.write_png(os.path.join(img_dir, name), w, h, rows)
            entries.append({"path": f"images/{name}", "x": 0, "y": 0})
        merged = merge_icon_entries(obj, slots.pop(), entries)
        text = json.dumps(merged, indent=2) + "\n"
        if '"$' in text:
            raise SystemExit(f"{target}: contains a '$' reference")
        with open(os.path.join(folder, "object.json"), "w", encoding="utf-8") as fh:
            fh.write(text)
        print(f"packaged {len(entries)} icons -> {folder}")


def apply_sprite_groups(props, car_count, asset):
    """Give each of the template's cars the new-style `spriteGroups` and drop the legacy `frames` (RideObject.cpp:
    927-941 reads `spriteGroups` only when `frames` is absent). `cars` may be one object or a list of `car_count`."""
    cars = props.get("cars")
    listed = isinstance(cars, list)
    if cars is None or (listed and len(cars) != car_count) or (not listed and car_count != 1):
        raise SystemExit(f"{asset}: the template has {len(cars) if listed else 'no' if cars is None else 1} car "
                         f"entries but the render has {car_count} cars")
    for car in (cars if listed else [cars]):
        car.pop("frames", None)
        car["spriteGroups"] = dict(vk.SPRITE_GROUPS)


def ordered_images(manifest):
    """Group images by animation preserving manifest order: {anim: {frame: {dir: img}}}."""
    anims = {}
    for img in manifest["images"]:
        anims.setdefault(img["anim"], {}).setdefault(img["frame"], {})[img["dir"]] = img
    return anims


REQUIRED_ANIMAL_SLOTS = ("walk", "idle", "eat")
OPTIONAL_ANIMAL_SLOTS = ("swim", "fly")  # M21: absent means the engine falls back to the walk frames (D-3104)


def animal_slots(offsets, asset):
    """(adult animations, juvenile animations or None) for an animal's object.json. The required slots always, an
    optional one when its frames were rendered. Juveniles (M9, D-1907) are rendered after the adult set as
    `juvenile_<anim>` and must mirror every adult slot frame for frame."""
    slots = list(REQUIRED_ANIMAL_SLOTS) + [s for s in OPTIONAL_ANIMAL_SLOTS if s in offsets]

    def entry(anim):
        return {"offset": offsets[anim]["offset"], "frameOffsets": list(range(offsets[anim]["frames"]))}

    adult = {slot: entry(slot) for slot in slots}
    juvenile = {slot: f"{JUVENILE_PREFIX}{slot}" for slot in slots}
    if not any(anim in offsets for anim in juvenile.values()):
        return adult, None
    missing = [anim for anim in juvenile.values() if anim not in offsets]
    if missing:
        raise SystemExit(f"{asset}: juvenile set lacks {', '.join(missing)}")
    for slot, anim in juvenile.items():
        if offsets[anim]["frames"] != offsets[slot]["frames"]:
            raise SystemExit(f"{asset}: {anim} has {offsets[anim]['frames']} frames, the adult {slot} "
                             f"{offsets[slot]['frames']}")
    return adult, {slot: entry(anim) for slot, anim in juvenile.items()}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("render_dir")
    ap.add_argument("--object", help="the object.json template (not with --merge)")
    ap.add_argument("--merge", action="store_true",
                    help="a building (M26 house): set the images of the object at --out, keeping everything else")
    ap.add_argument("--out", required=True)
    ap.add_argument("--zip", action="store_true")
    args = ap.parse_args()

    manifest = json.load(open(os.path.join(args.render_dir, "manifest.json")))
    if manifest["kind"] == "icon":
        # merged into existing objects, not packaged from a template (M24b): --out is any object dir under the root
        package_icons(manifest, args.render_dir, os.path.dirname(os.path.normpath(args.out)))
        return
    if args.merge:
        if manifest["kind"] != "building":
            raise SystemExit(f"{manifest['asset']}: only a building merges its images into its object")
        merge_building(manifest, args.render_dir, os.path.dirname(os.path.normpath(args.out)))
        return
    if not args.object:
        raise SystemExit("package_parkobj: --object is required without --merge")
    obj = json.load(open(args.object))
    anchor = tuple(manifest["anchorPx"])
    anims = ordered_images(manifest)

    img_dir = os.path.join(args.out, "images")
    shutil.rmtree(img_dir, ignore_errors=True)
    os.makedirs(img_dir)

    entries, offsets = [], {}
    if manifest["kind"] == "stall":
        entries, anims = package_stall(manifest, args.render_dir, img_dir), {}
    elif manifest["kind"] == "flatride":
        entries, anims = package_flatride(manifest, args.render_dir, img_dir), {}
    elif manifest["kind"] == "building":
        entries, anims = package_building(manifest, args.render_dir, img_dir), {}
    elif manifest["kind"] == "vehicle":
        entries, anims = package_vehicle(manifest, args.render_dir, img_dir), {}
    order, dung = zc.table_order([(a, len(f)) for a, f in anims.items()], set(manifest.get("appended", [])))
    for anim in order:
        frames = anims[anim]
        if len(entries) == dung:  # appended animations follow the dung pile (D-3610); make_dung keeps this slot
            entries.append(make_dung.write_pile(args.out, manifest["asset"]))
        offsets[anim] = {"offset": len(entries), "frames": len(frames)}
        for frame in sorted(frames):
            for d in sorted(frames[frame]):
                img = frames[frame][d]
                mask = os.path.join(args.render_dir, img["mask"]) if "mask" in img else None
                (w, h, rows), (x, y) = crop(os.path.join(args.render_dir, img["file"]), anchor, mask,
                                            ramp_allowlist(manifest, anim))
                name = f"{manifest['asset']}_{anim}_f{frame:02d}_d{d}.png"
                zc.write_png(os.path.join(img_dir, name), w, h, rows)
                entries.append({"path": f"images/{name}", "x": x, "y": y})

    obj["images"] = entries
    kind = manifest["kind"]
    props = obj.setdefault("properties", {})
    if kind == "animal":
        adult, juvenile = animal_slots(offsets, manifest["asset"])
        props["animations"] = adult
        props.pop("juvenileAnimations", None)
        if juvenile is not None:
            props["juvenileAnimations"] = juvenile
    elif kind == "vehicle":
        apply_sprite_groups(props, len(manifest["cars"]), manifest["asset"])
    elif kind == "peep":
        group = obj["animationGroups"][0]["animations"]
        for anim, info in offsets.items():
            group[anim] = {"offset": info["offset"], "sequence": list(range(info["frames"]))}
    # walls: images are in spec variant order (image 0 = panel_x, image 1 = panel_y); nothing to record.

    text = json.dumps(obj, indent=2) + "\n"
    if "$" in "".join(e["path"] for e in entries) or '"$' in text:
        raise SystemExit("object contains a '$' image/object reference, which is forbidden for open objects")
    with open(os.path.join(args.out, "object.json"), "w") as fh:
        fh.write(text)
    print(f"packaged {len(entries)} images -> {args.out}")

    if args.zip:
        zpath = os.path.join(os.path.dirname(os.path.normpath(args.out)), obj["id"] + ".parkobj")
        with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as zf:
            fixed = (1980, 1, 1, 0, 0, 0)
            for rel in ["object.json"] + sorted(e["path"] for e in entries):
                info = zipfile.ZipInfo(rel, fixed)
                info.compress_type = zipfile.ZIP_DEFLATED
                with open(os.path.join(args.out, rel), "rb") as fh:
                    zf.writestr(info, fh.read())
        print(f"wrote {zpath}")


if __name__ == "__main__":
    main()
