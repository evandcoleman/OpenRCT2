"""Contact sheet of every packaged frame/rotation, drawn as the engine would (anchor + x/y offsets) over
the analytic footprint diamond and anchor cross. Stdlib only.

  python3 -I tools/zoo-art/contact_sheet.py --objects data/zoo/objects --renders build/zoo-art \
      --out docs/zoo/screenshots/art-contact-sheet.png
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

BG = (58, 66, 58, 255)
GRID = (74, 84, 74, 255)
DIAMOND = (255, 214, 64, 255)
ANCHOR = (255, 64, 64, 255)
ZOOM = 2
TILE_W, TILE_H = 80, 76          # source px; anchor at (TILE_W/2, TILE_H - 20)
ANCHOR_IN_TILE = (TILE_W // 2, TILE_H - 22)
IDS = {"capybara": "zoo.animal.capybara", "zookeeper": "zoo.peep_animations.zookeeper", "fence_wood": "zoo.wall.fence_wood",
       "water_trough": "zoo.scenery_small.water_trough", "enrichment_log": "zoo.scenery_small.enrichment_log"}


def new_canvas(w, h, colour):
    return [bytearray(bytes(colour) * w) for _ in range(h)]


def put(canvas, x, y, colour):
    if 0 <= y < len(canvas) and 0 <= x < len(canvas[0]) // 4:
        canvas[y][x * 4:x * 4 + 4] = bytes(colour)


def line(canvas, p0, p1, colour):
    (x0, y0), (x1, y1) = p0, p1
    n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
    for i in range(n + 1):
        t = i / n
        put(canvas, int(round(x0 + (x1 - x0) * t)), int(round(y0 + (y1 - y0) * t)), colour)


def draw_tile(obj_dir, entry, anchor_world, tiles, wall_anchor_tile=None):
    canvas = new_canvas(TILE_W, TILE_H, BG)
    ax, ay = ANCHOR_IN_TILE
    corners = zc.footprint_corners_px((ax, ay), tuple(anchor_world), tuple(tiles))
    for a, b in zip(corners, corners[1:] + corners[:1]):
        line(canvas, a, b, DIAMOND)
    w, h, rows = zc.read_png(os.path.join(obj_dir, entry["path"]))
    ox, oy = ax + entry["x"], ay + entry["y"]
    for j in range(h):
        for i in range(w):
            px = rows[j][i * 4:i * 4 + 4]
            if px[3] >= zc.ALPHA_OPAQUE_MIN:
                put(canvas, ox + i, oy + j, (px[0], px[1], px[2], 255))
    for d in range(-2, 3):
        put(canvas, ax + d, ay, ANCHOR)
        put(canvas, ax, ay + d, ANCHOR)
    return canvas


def zoom(canvas, factor):
    out = []
    for row in canvas:
        line_bytes = bytearray()
        for x in range(len(row) // 4):
            line_bytes += row[x * 4:x * 4 + 4] * factor
        out.extend(bytearray(line_bytes) for _ in range(factor))
    return out


def blit(dst, src, ox, oy):
    for j, row in enumerate(src):
        if 0 <= oy + j < len(dst):
            dst[oy + j][ox * 4:ox * 4 + len(row)] = row


def asset_blocks(obj_dir, manifest):
    obj = json.load(open(os.path.join(obj_dir, "object.json")))
    imgs = zc.ordered_manifest_images(manifest)
    blocks = {}
    for entry, img in zip(obj["images"], imgs):
        blocks.setdefault(img["anim"], {}).setdefault(img["dir"], {})[img["frame"]] = (entry, img)
    return blocks


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--objects", required=True)
    ap.add_argument("--renders", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    tw, th = TILE_W * ZOOM, TILE_H * ZOOM
    sections = []
    for asset, oid in IDS.items():
        manifest = json.load(open(os.path.join(args.renders, asset, "manifest.json")))
        sections.append((asset, manifest, asset_blocks(os.path.join(args.objects, oid), manifest), os.path.join(args.objects, oid)))
    cols = max(len(frames) for _, _, blocks, _ in sections for dirs in blocks.values() for frames in dirs.values())
    gap = 16
    height = sum(sum(len(dirs) for dirs in blocks.values()) * th + len(blocks) * gap for _, _, blocks, _ in sections)
    sheet = new_canvas(cols * tw, height, (28, 32, 28, 255))
    y = 0
    for asset, manifest, blocks, obj_dir in sections:
        for anim, dirs in blocks.items():
            for d in sorted(dirs):
                for f, (entry, img) in sorted(dirs[d].items()):
                    tile = draw_tile(obj_dir, entry, img["anchorWorld"], manifest["footprintTiles"])
                    blit(sheet, zoom(tile, ZOOM), f * tw, y)
                y += th
            y += gap
    zc.write_png(args.out, cols * tw, height, sheet)
    print(f"wrote {args.out} ({cols * tw}x{height})")


main()
