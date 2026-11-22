"""Zoom-level sprites (M10, D-2004): a zoom-1 and a zoom-2 image for every rendered frame. Stdlib only.

  python3 -I tools/zoo-art/zoom_sprites.py render  build/zoo-art/<asset>/ --spec art/zoo/<asset>.sprite.json
  python3 -I tools/zoo-art/zoom_sprites.py package build/zoo-art/<asset>/ --out data/zoo/objects/<id>/

`render` box-filters each zoom-0 render (same camera, same anchor, so the anchor world point still lands on the
top-left corner of pixel (W/2^n / 2, H/2^n / 2)) into `z<n>_<file>`, and lists them in the manifest as `zoomImages`.
A zoom-n pixel is opaque when any sample of its 2^n x 2^n block is, coloured with the mean of those opaque samples:
a leg or bill narrower than a zoom-n pixel stays drawn instead of vanishing the way the engine's point-sampled
downscale (or a half-coverage rule) drops it, and the drawn extent stays within 1 zoom-n px of the geometry.

`package` runs last (after make_dung.py), crops and quantises the zoom images exactly as package_parkobj.py does,
appends the zoom-1 set and then the zoom-2 set after every existing image (D-2010: no index before them moves),
and links each image to its variant with the engine's signed `zoom` offset: at zoom n > 0 the engine draws
`index - zoom` one zoom level down at half the coordinates (Drawing.Sprite.cpp, GfxDrawSpritePaletteSetSoftware).
Idempotent: a re-run drops the previous zoom entries first.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402
from package_parkobj import crop, ramp_allowlist  # noqa: E402

LEVELS = (1, 2)  # the chain 0 -> 1 -> 2; zoom 3 downsamples the zoom-2 sprite
ZOOM_PATH = re.compile(r"_z[12]_")


def zoom_levels(spec: dict, spec_path: str) -> list:
    levels = spec.get("zoomSprites", [])
    if levels not in ([], [1], [1, 2]):
        raise SystemExit(f"{spec_path}: zoomSprites must be [], [1] or [1, 2], got {levels!r}")
    if levels and spec["kind"] not in ("animal", "peep"):
        raise SystemExit(f"{spec_path}: only animals and the keeper have zoom sprites (D-2004)")
    size = spec["renderSize"]
    for level in levels:
        if any(v % (2 << level) for v in size):
            raise SystemExit(f"{spec_path}: renderSize {size} does not halve evenly to zoom {level}")
    return levels


# Mask render colours per channel (render_sprites.MASK_COLOURS); a tie between channels in a block goes to the
# remap channel listed first, so a uniform keeps its colour at zoom 2.
MASK_RGB = {"primary": (255, 0, 0), "secondary": (0, 255, 0), "tertiary": (0, 0, 255), None: (0, 0, 0)}
CHANNEL_PRIORITY = ("primary", "secondary", "tertiary", None)


def downsample(width: int, height: int, rows: list, factor: int, mask: list = None) -> tuple:
    """Box filter `factor` x `factor` blocks of an RGBA image: mean RGB of the opaque samples, opaque when any is.
    With a mask render, a block takes its most common mask channel and averages only the samples in it, so a
    recolourable part is never shaded with its neighbour's colour; returns (w, h, rows, mask rows or None)."""
    out_w, out_h = width // factor, height // factor
    out, out_mask = [], [] if mask is not None else None
    for oy in range(out_h):
        line, mline = bytearray(out_w * 4), bytearray(out_w * 4)
        for ox in range(out_w):
            samples = {}
            for y in range(oy * factor, (oy + 1) * factor):
                for x in range(ox * factor, (ox + 1) * factor):
                    px = rows[y][x * 4:x * 4 + 4]
                    if px[3] >= zc.ALPHA_OPAQUE_MIN:
                        channel = zp.mask_channel(mask[y][x * 4:x * 4 + 4]) if mask is not None else None
                        samples.setdefault(channel, []).append(px)
            if not samples:
                continue
            channel = max(samples, key=lambda c: (len(samples[c]), -CHANNEL_PRIORITY.index(c)))
            chosen, n = samples[channel], len(samples[channel])
            mean = [(sum(px[i] for px in chosen) + n // 2) // n for i in range(3)]
            line[ox * 4:ox * 4 + 4] = bytes((*mean, 255))
            mline[ox * 4:ox * 4 + 4] = bytes((*MASK_RGB[channel], 255))
        out.append(line)
        if out_mask is not None:
            out_mask.append(mline)
    return out_w, out_h, out, out_mask


def zoom_file(level: int, file: str) -> str:
    return f"z{level}_{file}"


def render(render_dir: str, spec_path: str) -> None:
    spec = json.load(open(spec_path))
    levels = zoom_levels(spec, spec_path)
    manifest_path = os.path.join(render_dir, "manifest.json")
    manifest = json.load(open(manifest_path))
    entries = []
    for level in levels:
        factor = 1 << level
        for img in zc.ordered_manifest_images(manifest):
            w, h, rows = zc.read_png(os.path.join(render_dir, img["file"]))
            mask = zc.read_png(os.path.join(render_dir, img["mask"]))[2] if "mask" in img else None
            zw, zh, zrows, zmask = downsample(w, h, rows, factor, mask)
            name = zoom_file(level, img["file"])
            zc.write_png(os.path.join(render_dir, name), zw, zh, zrows)
            entry = {"file": name, "source": img["file"], "zoom": level, "anim": img["anim"],
                     "frame": img["frame"], "dir": img["dir"]}
            if zmask is not None:
                entry["mask"] = zoom_file(level, img["mask"])
                zc.write_png(os.path.join(render_dir, entry["mask"]), zw, zh, zmask)
            entries.append(entry)
    manifest["zoomLevels"] = levels
    manifest["zoomImages"] = entries
    with open(manifest_path, "w") as fh:
        json.dump(manifest, fh, indent=2)
    print(f"{manifest['asset']}: {len(entries)} zoom images (levels {levels})")


def packaged_name(asset: str, anim: str, frame: int, direction: int, level: int = 0) -> str:
    zoom = f"z{level}_" if level else ""
    return f"images/{asset}_{zoom}{anim}_f{frame:02d}_d{direction}.png"


def package(render_dir: str, out: str) -> None:
    manifest = json.load(open(os.path.join(render_dir, "manifest.json")))
    obj_path = os.path.join(out, "object.json")
    obj = json.load(open(obj_path))
    asset = manifest["asset"]
    img_dir = os.path.join(out, "images")
    for name in sorted(os.listdir(img_dir)):
        if ZOOM_PATH.search(name):
            os.remove(os.path.join(img_dir, name))
    images = [{k: v for k, v in e.items() if k != "zoom"} for e in obj["images"] if not ZOOM_PATH.search(e["path"])]
    index = {e["path"]: i for i, e in enumerate(images)}
    anchor = tuple(manifest["anchorPx"])
    previous = {}  # (anim, frame, dir) -> index of the image one zoom level up
    for level in manifest.get("zoomLevels", []):
        factor = 1 << level
        current = {}
        for img in manifest["zoomImages"]:
            if img["zoom"] != level:
                continue
            key = (img["anim"], img["frame"], img["dir"])
            mask = os.path.join(render_dir, img["mask"]) if "mask" in img else None
            (w, h, rows), (x, y) = crop(os.path.join(render_dir, img["file"]), (anchor[0] // factor, anchor[1] // factor),
                                        mask, ramp_allowlist(manifest, img["anim"]))
            path = packaged_name(asset, *key, level=level)
            zc.write_png(os.path.join(out, path), w, h, rows)
            current[key] = len(images)
            images.append({"path": path, "x": x, "y": y})
            parent = previous.get(key, index.get(packaged_name(asset, *key)))
            if parent is None:
                raise SystemExit(f"{asset}: zoom {level} image {path} has no zoom-{level - 1} image")
            images[parent]["zoom"] = parent - current[key]
        previous = current
    obj["images"] = images
    with open(obj_path, "w") as fh:
        fh.write(json.dumps(obj, indent=2) + "\n")
    print(f"{asset}: {len(images)} images after zoom packaging -> {out}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("command", choices=("render", "package"))
    ap.add_argument("render_dir")
    ap.add_argument("--spec")
    ap.add_argument("--out")
    args = ap.parse_args()
    if args.command == "render":
        if not args.spec:
            ap.error("render needs --spec")
        render(args.render_dir, args.spec)
    else:
        if not args.out:
            ap.error("package needs --out")
        package(args.render_dir, args.out)


if __name__ == "__main__":
    main()
