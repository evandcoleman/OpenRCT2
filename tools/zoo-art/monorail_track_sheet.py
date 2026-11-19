#!/usr/bin/env python3
"""Native-pixel review sheets for the monorail's g1 slots (M22b step 15): every image, and the D-3202 pieces laid as
a loop in the 4 view rotations, placed from the paint truth alone.

    python3 -I tools/zoo-art/monorail_track_sheet.py [--out docs/zoo/screenshots]

m22b-track-sheet.png: each slot the monorail drawers own, at 1:1 on a light cell, its anchor marked in red and its g1
id written under it. m22b-track-loop.png: a closed loop of all 12 pieces. Each piece follows the last where the
previous path ends (truth "paths": the exit edge, heading and height), and every image is drawn where the truth puts
it: the tile's view-top corner (session.SpritePosition) at the track base, plus the use's anchor, plus the g1 offsets
from the shipped manifest. Nothing is aligned by eye, so a seam in the loop is a seam in the art.
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import track_guards  # noqa: E402
import zoo_common  # noqa: E402
from base_gfx import monorail, palette, track_kind  # noqa: E402

OUT = os.path.join(HERE, "..", "..", "docs", "zoo", "screenshots")
BACKGROUND = (214, 222, 206)
CELL_BACKGROUND = (236, 240, 230)
ANCHOR = (220, 30, 30)
INK = (40, 40, 40)
TILE = track_kind.TILE

# A closed loop with every D-3202 piece: the station, a climb and a descent, five right turns and one left.
LOOP = ("beginStation", "middleStation", "endStation", "flat", "rightQuarterTurn3Tiles", "flatToUp25", "up25",
        "up25ToFlat", "rightQuarterTurn3Tiles", "flatToDown25", "down25", "down25ToFlat", "rightQuarterTurn3Tiles",
        "leftQuarterTurn3Tiles", "rightQuarterTurn3Tiles", "rightQuarterTurn3Tiles", "flat", "flat")
Z_STEP = 8                 # track bases sit on whole height steps


DIGITS = {  # 3 x 5
    "0": "111101101101111", "1": "010110010010111", "2": "111001111100111", "3": "111001111001111",
    "4": "101101111001001", "5": "111100111001111", "6": "111100111101111", "7": "111001001001001",
    "8": "111101111101111", "9": "111101111001111", "r": "000110100100100", " ": "000000000000000",
}


class Canvas:
    def __init__(self, width, height, colour):
        self.w, self.h = width, height
        self.rows = [bytearray(bytes((*colour, 255)) * width) for _ in range(height)]

    def put(self, x, y, rgb):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.rows[y][x * 4:x * 4 + 4] = bytes((*rgb, 255))

    def rect(self, x0, y0, x1, y1, rgb):
        for y in range(y0, y1):
            for x in range(x0, x1):
                self.put(x, y, rgb)

    def sprite(self, pix, x, y):
        for (sx, sy), index in pix.items():
            self.put(x + sx, y + sy, palette.PALETTE[index])

    def text(self, s, x, y, rgb=INK):
        for i, ch in enumerate(s):
            glyph = DIGITS.get(ch, DIGITS[" "])
            for k, bit in enumerate(glyph):
                if bit == "1":
                    self.put(x + i * 4 + k % 3, y + k // 3, rgb)

    def save(self, path):
        zoo_common.write_png(path, self.w, self.h, self.rows)


def contact_sheet(ids, art, columns=10, pad=6):
    boxes = {g: (min(x for x, _ in art[g]), min(y for _, y in art[g]), max(x for x, _ in art[g]),
                 max(y for _, y in art[g])) for g in ids}
    cw = max(b[2] - b[0] for b in boxes.values()) + 1 + 2 * pad
    ch = max(b[3] - b[1] for b in boxes.values()) + 1 + 2 * pad + 8
    rows = math.ceil(len(ids) / columns)
    canvas = Canvas(columns * (cw + 2) + 2, rows * (ch + 2) + 2, BACKGROUND)
    for i, gid in enumerate(ids):
        cx, cy = 2 + (i % columns) * (cw + 2), 2 + (i // columns) * (ch + 2)
        canvas.rect(cx, cy, cx + cw, cy + ch, CELL_BACKGROUND)
        x0, y0, x1, y1 = boxes[gid]
        ax = cx + pad - x0 + (cw - 2 * pad - (x1 - x0 + 1)) // 2
        ay = cy + pad - y0
        canvas.sprite(art[gid], ax, ay)
        for d in (-2, -1, 1, 2):
            canvas.put(ax + d, ay, ANCHOR)
            canvas.put(ax, ay + d, ANCHOR)
        canvas.text(str(gid), cx + 2, cy + ch - 7)
    return canvas


# ---- the loop -------------------------------------------------------------------------------------------------------

UNIT = {0: (-1, 0), 1: (0, 1), 2: (1, 0), 3: (0, -1)}     # the way each element direction runs (flat/<d> paths)


def heading(path):
    """The element direction the path leaves in."""
    (x0, y0), (x1, y1) = path[-2][:2], path[-1][:2]
    dx, dy = x1 - x0, y1 - y0
    step = (int(math.copysign(1, dx)), 0) if abs(dx) >= abs(dy) else (0, int(math.copysign(1, dy)))
    return {v: k for k, v in UNIT.items()}[step]


def lay_loop(truth, loop=LOOP):
    """[(piece, direction, origin tile corner (x, y), base z)]: each piece starts on the tile next to the one holding
    the last path point of the piece before, the way that path leaves, at the height step that continues it."""
    placed, x, y, z, direction = [], 0, 0, 0, 0
    for piece in loop:
        path = truth["paths"][f"{piece}/{direction}"]
        if placed:
            last_piece, last_dir, (lx, ly), lz = placed[-1]
            last = truth["paths"][f"{last_piece}/{last_dir}"]
            ux, uy = UNIT[direction]
            x = math.floor((lx + last[-1][0]) / TILE) * TILE + TILE * ux
            y = math.floor((ly + last[-1][1]) / TILE) * TILE + TILE * uy
            # the joining path points are a unit apart: the base is the height step nearest the continued path
            z = round((lz + last[-1][2] - path[0][2]) / Z_STEP) * Z_STEP
        placed.append((piece, direction, (x, y), z))
        direction = heading(path)
    return placed


def project(rotation, x, y, z):
    rx, ry = track_kind.rotate_xy(x, y, rotation)
    return (ry - rx, ((rx + ry) >> 1) - z)


def open_side_only(gid, use):
    """Station slots the loop's station (no entrance beside it: both sides fenced, the light red) does not paint: the
    green light, the open first platform and the end pieces drawn only beside an entrance or exit."""
    green = {**monorail.PLATFORM_GREEN_LIGHT, **monorail.PLATFORM_FENCED_GREEN_LIGHT}
    open_first = {**monorail.PLATFORM, **monorail.PLATFORM_BEGIN, **monorail.PLATFORM_RED_LIGHT}
    open_end = {**monorail.FENCE_SMALL, **monorail.LIGHT_BACK}
    return (gid in green or (gid in open_first and use.paint[:2] == (0, 0))
            or (gid in open_end and use.bbox_offset[:2] in ((31, 23), (23, 31))))


def loop_draws(truth, art, placed, rotation):
    """[(depth, order, screen x, screen y, pixels)] for every track and station image of the loop in `rotation`."""
    by_key = {}
    for gid, raws in truth["g1"].items():
        if raws[0]["kind"] not in ("track", "station"):
            continue
        for raw in raws:
            u = track_kind.use_of(raw)
            if u.rotation == rotation:
                by_key.setdefault((u.piece, u.direction), []).append((int(gid), u))
    draws = []
    for piece, direction, (ox, oy), z in placed:
        seen = set()
        for gid, u in by_key.get((piece, direction), []):
            if u.kind == "station" and open_side_only(gid, u):
                continue
            located = track_kind.locate(truth, u)
            if located is None:
                continue
            _path, (tx, ty) = located
            key = (gid, tx, ty, u.paint)
            if key in seen:
                continue
            seen.add(key)
            cx, cy = track_kind.VIEW_TOP_CORNER[rotation]
            sx, sy = project(rotation, ox + tx + cx, oy + ty + cy, z)
            wx, wy = track_kind.rotate_xy(ox + tx, oy + ty, rotation)
            # within a tile, as the engine's bounding boxes sort them: the slab, the beam, then what stands higher
            order = {22428: 0, 22429: 0}.get(gid, 1 if u.kind == "track" else 2)
            draws.append(((wx + wy, order, u.bbox_offset[2]), sx + u.anchor[0], sy + u.anchor[1], art[gid]))
    return sorted(draws, key=lambda d: d[0])


def loop_sheet(truth, art):
    placed = lay_loop(truth)
    panels = []
    for rotation in range(4):
        draws = loop_draws(truth, art, placed, rotation)
        xs = [x + px for _k, x, _y, pix in draws for px, _ in pix]
        ys = [y + py for _k, _x, y, pix in draws for _, py in pix]
        panels.append((draws, min(xs), min(ys), max(xs), max(ys)))
    pad = 12
    width = sum(p[3] - p[1] + 1 + 2 * pad for p in panels)
    height = max(p[4] - p[2] + 1 for p in panels) + 2 * pad + 8
    canvas = Canvas(width, height, BACKGROUND)
    left = 0
    for rotation, (draws, x0, y0, x1, _y1) in enumerate(panels):
        for _key, x, y, pix in draws:
            canvas.sprite(pix, left + pad - x0 + x, pad - y0 + y)
        canvas.text(f"r{rotation}", left + 4, height - 8)
        left += x1 - x0 + 1 + 2 * pad
    return canvas, placed


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=OUT)
    parser.add_argument("--g1-open", default=track_guards.G1_OPEN)
    args = parser.parse_args()
    truth = track_kind.load_truth(track_guards.TRUTH)
    art = track_guards.load_g1_open(args.g1_open)
    owned = sorted(int(g) for g, raws in truth["g1"].items()
                   if raws[0]["kind"] in monorail.drawers(truth).kinds())
    os.makedirs(args.out, exist_ok=True)
    contact_sheet(owned, art).save(os.path.join(args.out, "m22b-track-sheet.png"))
    canvas, placed = loop_sheet(truth, art)
    canvas.save(os.path.join(args.out, "m22b-track-loop.png"))
    end_piece, end_dir, (ex, ey), ez = placed[-1]
    print(f"{len(owned)} images; loop of {len(placed)} pieces, last {end_piece}/{end_dir} at ({ex}, {ey}, {ez})")


if __name__ == "__main__":
    main()
