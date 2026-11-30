#!/usr/bin/env python3
"""Top-down previews of fictional zoo layouts (M31 S5): the levelled terrain with the paths, queues, pens, houses, stalls,
entrance and the player's free plot drawn on it.

    python3 -I tools/zoo-layout/fictional/layout_preview.py <recipe.json ...> [--out DIR] [--scale 8]

Writes layout-<style>.png (layout-<size>-<level>.png off the 64 map) into DIR (default ~/.leo/agents/zoo-screenshots/m31; previews are never committed). Stdlib only.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from fictional import layout as fl, recipe  # noqa: E402
from fictional.preview import DEFAULT_OUT, WATER, land_colour, png_rgb, shade  # noqa: E402

PATH = (205, 200, 190)
QUEUE = (90, 170, 220)
PEN = {"zoo.wall.fence_wood": (150, 100, 50), "zoo.wall.fence_steel": (110, 115, 125)}
GATE = (255, 255, 255)
HOUSE = (170, 70, 160)
SHOP = (230, 60, 50)
ENTRANCE = (30, 30, 30)
FREE = (255, 215, 0)
TREES = (40, 90, 40)


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


def path_tiles(layout, queue):
    out = set()
    for p in layout["paths"]:
        if bool(p.get("queue")) == queue:
            (x0, y0), (x1, y1) = p["from"], p["to"]
            out |= set(rect_tiles((min(x0, x1), min(y0, y1), max(x0, x1), max(y0, y1))))
    return out


def render(layout, site, free_plots, scale=8):
    """PNG bytes of a layout on its settled site."""
    n = site.size
    colours = {}
    for y in range(n):
        for x in range(n):
            if (x, y) in site.wet:
                colours[(x, y)] = WATER
                continue
            up = site.grid[max(y - 1, 0)][max(x - 1, 0)]
            colour = shade(land_colour(site.grid[y][x]), 1.0 - 0.06 * (up - site.grid[y][x]))
            colours[(x, y)] = colour if not site.slopes.get((x, y)) else shade(colour, 0.85)
    for s in layout.get("scatter", []):
        for r in s["region"]["rects"]:
            for t in rect_tiles(r):
                if (t[0] + t[1]) % 3 == 0 and t not in site.wet:
                    colours[t] = TREES
    for pen in layout["pens"]:
        for r in pen["rects"]:
            for t in rect_tiles(r):
                colours[t] = shade(PEN[pen["barrier"]], 1.0 if (t[0] + t[1]) % 2 else 0.9)
        colours[tuple(pen["gate"]["tile"])] = GATE
    for t in path_tiles(layout, False):
        colours[t] = PATH
    for t in path_tiles(layout, True):
        colours[t] = QUEUE
    for h in layout["houses"]:
        x, y = h["tile"]
        for t in rect_tiles((x, y, x + 2, y + 2)):
            colours[t] = HOUSE
    for s in layout["shops"]:
        colours[tuple(s["tile"])] = SHOP
    for e in layout["entrances"]:
        x, y = e["tile"]
        for t in ((x - 1, y), (x, y), (x + 1, y)) if e["facing"] in ("north", "south") else ((x, y - 1), (x, y), (x, y + 1)):
            colours[t] = ENTRANCE
    rows = [[colours[(px // scale, py // scale)] for px in range(n * scale)] for py in range(n * scale)]
    for x0, y0, x1, y1 in free_plots:
        left, top, right, bottom = x0 * scale, y0 * scale, (x1 + 1) * scale - 1, (y1 + 1) * scale - 1
        for px in range(left, right + 1):
            rows[top][px] = rows[top + 1][px] = rows[bottom][px] = rows[bottom - 1][px] = FREE
        for py in range(top, bottom + 1):
            rows[py][left] = rows[py][left + 1] = rows[py][right] = rows[py][right - 1] = FREE
    return png_rgb(rows)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("recipes", nargs="+")
    parser.add_argument("--out", default=DEFAULT_OUT)
    parser.add_argument("--scale", type=int, default=8)
    args = parser.parse_args(argv)
    os.makedirs(args.out, exist_ok=True)
    for path in args.recipes:
        r = recipe.load(path)
        layout, site, plan = fl.make(r)
        name = f"layout-{r.style}.png" if r.size == 64 else f"layout-{r.size}-{r.level}.png"
        out = os.path.join(args.out, name)
        with open(out, "wb") as f:
            f.write(render(layout, site, plan.free_plots, args.scale))
        print(out)


if __name__ == "__main__":
    main()
