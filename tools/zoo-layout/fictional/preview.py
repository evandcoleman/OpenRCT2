#!/usr/bin/env python3
"""Top-down previews of the fictional terrain styles (M31 S4): settled heights, water and the buildable plots, one PNG per style.

    python3 -I tools/zoo-layout/fictional/preview.py [out_dir] [--size 64] [--seed 1] [--scale 4]

Writes terrain-<style>.png into out_dir (default ~/.leo/agents/zoo-screenshots/m31; previews are never committed). Land is
shaded by height (green low, brown, then grey high) with light from the north-west; water is blue; plot outlines are gold.
Stdlib only.
"""
import argparse
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from fictional import terrain as ft  # noqa: E402

DEFAULT_OUT = os.path.expanduser("~/.leo/agents/zoo-screenshots/m31")
WATER = (52, 104, 176)
PLOT = (232, 190, 60)
RAMP = ((ft.WATER_LEVEL, (214, 200, 150)), (ft.BASE, (96, 150, 72)), (24, (120, 140, 70)), (36, (140, 110, 72)),
        (48, (150, 140, 130)), (ft.BUILD_CEILING, (235, 235, 235)))  # (height, colour) stops


def png_rgb(rows):
    """An 8-bit RGB PNG of `rows` (each a list of (r, g, b))."""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def land_colour(h):
    for (h0, c0), (h1, c1) in zip(RAMP, RAMP[1:]):
        if h <= h1:
            f = max(0.0, min(1.0, (h - h0) / ((h1 - h0) or 1)))
            return tuple(int(a + (b - a) * f) for a, b in zip(c0, c1))
    return RAMP[-1][1]


def shade(colour, factor):
    return tuple(max(0, min(255, int(c * factor))) for c in colour)


def tile_colours(t, size):
    """{tile: colour} of the settled terrain."""
    grid, _ = ft.settle(t, size)
    wet = ft.wet_tiles(t)
    out = {}
    for y in range(size):
        for x in range(size):
            if (x, y) in wet:
                out[(x, y)] = WATER
                continue
            up = grid[max(y - 1, 0)][max(x - 1, 0)]
            out[(x, y)] = shade(land_colour(grid[y][x]), 1.0 - 0.06 * (up - grid[y][x]))  # lit when it rises to the NW
    return out


def render(t, size, scale=4):
    """PNG bytes of terrain `t`, `scale` pixels a tile, with the plots outlined."""
    colours = tile_colours(t, size)
    rows = [[colours[(px // scale, py // scale)] for px in range(size * scale)] for py in range(size * scale)]
    for x0, y0, x1, y1 in t.plots:
        left, top, right, bottom = x0 * scale, y0 * scale, (x1 + 1) * scale - 1, (y1 + 1) * scale - 1
        for px in range(left, right + 1):
            rows[top][px] = rows[bottom][px] = PLOT
        for py in range(top, bottom + 1):
            rows[py][left] = rows[py][right] = PLOT
    return png_rgb(rows)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out_dir", nargs="?", default=DEFAULT_OUT)
    parser.add_argument("--size", type=int, default=64, choices=ft.SIZES)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--scale", type=int, default=4)
    args = parser.parse_args(argv)
    os.makedirs(args.out_dir, exist_ok=True)
    for style in ft.STYLES:
        t = ft.generate(style, args.size, args.seed)
        path = os.path.join(args.out_dir, f"terrain-{style}.png")
        with open(path, "wb") as f:
            f.write(render(t, args.size, args.scale))
        print(f"{path}: buildable {ft.buildable_share(t, args.size):.0%}, {len(t.plots)} plots")


if __name__ == "__main__":
    main()
