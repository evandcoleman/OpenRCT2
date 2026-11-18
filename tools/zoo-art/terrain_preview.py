#!/usr/bin/env python3
"""Compose a small heightmap of open terrain sprites into one PNG, for a native-pixel look (M15 step 3).

    python3 -I tools/zoo-art/terrain_preview.py OUT.png [--scale 3] [--surface sand|grass|mixed]

Tiles are placed from ground truth (tile x, y and base z through the engine projection) and drawn back to front,
the order the engine paints them. The slope of each tile comes from a corner heightmap, so neighbours share
corners. Upscaled with nearest neighbour only.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
import zoo_common  # noqa: E402

# corner heightmap (z steps) on a 7x7 grid of corners -> 6x6 tiles
CORNERS = [
    [0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 1, 1, 0, 0],
    [0, 0, 1, 1, 1, 0, 0],
    [0, 0, 1, 1, 1, 1, 0],
    [0, 0, 0, 1, 1, 0, 0],
    [0, 0, 0, 0, 0, 0, 0],
    [0, 0, 0, 0, 0, 0, 0],
]
SLOPE_BITS = {"bottom": 1, "left": 2, "top": 4, "right": 8}  # kSlopeRelativeCornerHeights[1, 2, 4, 8]
BYTE97B444 = [0, 2, 1, 3, 8, 10, 9, 11, 4, 6, 5, 7, 12, 14, 13, 15]
SURFACE_START = {"grass": 1915, "sand": 2086}


def tile_slope(i, j):
    """Slope bits and base height of tile (i, j): top = corner (i, j), right = (i, j+1), bottom = (i+1, j+1),
    left = (i+1, j) (world x = 32 i, y = 32 j)."""
    h = {"top": CORNERS[i][j], "right": CORNERS[i][j + 1], "bottom": CORNERS[i + 1][j + 1], "left": CORNERS[i + 1][j]}
    base = min(h.values())
    if max(h.values()) - base > 1:
        raise ValueError("steep tiles are not composed here")
    return sum(bit for name, bit in SLOPE_BITS.items() if h[name] > base), base


def compose(surface_of, scale):
    gfx = g1_open.default_set()
    canvas = {}
    tiles = sorted(((i, j) for i in range(6) for j in range(6)), key=lambda t: t[0] + t[1])
    for i, j in tiles:
        slope, base = tile_slope(i, j)
        index = SURFACE_START[surface_of(i, j)] + BYTE97B444[slope]
        ax, ay = (32 * j - 32 * i), (32 * i + 32 * j) // 2 - base * 16
        for (x, y), rgba in gfx.g1_pixels(index).items():
            canvas[(x + ax, y + ay)] = rgba
    xs, ys = [k[0] for k in canvas], [k[1] for k in canvas]
    x0, y0, w, h = min(xs) - 4, min(ys) - 4, max(xs) - min(xs) + 9, max(ys) - min(ys) + 9
    rows = [bytearray([40, 40, 48, 255] * (w * scale)) for _ in range(h * scale)]
    for (x, y), rgba in canvas.items():
        for dy in range(scale):
            row = rows[(y - y0) * scale + dy]
            for dx in range(scale):
                row[((x - x0) * scale + dx) * 4:((x - x0) * scale + dx) * 4 + 4] = bytes(rgba)
    return w * scale, h * scale, rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("out")
    parser.add_argument("--scale", type=int, default=3)
    parser.add_argument("--surface", default="mixed", choices=("sand", "grass", "mixed"))
    args = parser.parse_args()
    pick = {"sand": lambda i, j: "sand", "grass": lambda i, j: "grass",
            "mixed": lambda i, j: "sand" if 1 <= i <= 4 and 1 <= j <= 4 else "grass"}[args.surface]
    w, h, rows = compose(pick, args.scale)
    zoo_common.write_png(args.out, w, h, rows)
    print("wrote", args.out, w, h)


if __name__ == "__main__":
    main()
