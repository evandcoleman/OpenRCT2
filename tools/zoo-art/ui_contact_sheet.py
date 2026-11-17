#!/usr/bin/env python3
"""Contact sheet of the open UI sprites (toolbar, buttons, tabs, tile selection) at 3x on a window-grey ground.

    python3 -I tools/zoo-art/ui_contact_sheet.py [out.png]

Selection sprites are shown the way the engine recolours them: the scenery marker palette (blocks B..E -> ramp,
block A untouched) over the flat grass tile diamond. Anchors: icons at the widget top-left, selection at the tile origin.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import zoo_common  # noqa: E402
from base_gfx import highlight, palette, terrain, ui_gfx  # noqa: E402

SCALE = 3
BG = (192, 196, 204)
CELL = 34
COLUMNS = 22


def blit(canvas, sprite, ax, ay, remap=None):
    rows, w, h, xo, yo = sprite
    for y, row in enumerate(rows):
        for x, index in enumerate(row):
            if index is None:
                continue
            r, g, b = palette.PALETTE[remap(index) if remap else index]
            for dy in range(SCALE):
                for dx in range(SCALE):
                    px, py = (ax + xo + x) * SCALE + dx, (ay + yo + y) * SCALE + dy
                    if 0 <= py < len(canvas) and 0 <= px * 4 < len(canvas[0]):
                        canvas[py][px * 4:px * 4 + 4] = bytes((r, g, b, 255))


def scenery_marker(index):
    """resources/palettes/marker/palette_scenery_ground_marker.png: blocks B..E (22..69) -> grey ramp 10..21."""
    return 10 + (index - 22) % 12 if index >= 22 else index


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "docs", "zoo", "screenshots",
                                                              "ui-icons-contact-sheet.png")
    named, ranges = ui_gfx.build()
    icons = [(r["start"], named[n]) for r in ranges for n in dict.fromkeys(r["sprites"])
             if not n.startswith(("sel.", "tab.5")) or n.startswith("tab.52")]
    icons = [(s, sp) for s, sp in icons if sp[1] > 0]
    rows_n = (len(icons) + COLUMNS - 1) // COLUMNS
    tiles = [("corner", 0), ("corner", 15), ("edge", 0), ("quarter", 0), ("corner", 3), ("corner", 16)]
    height = (rows_n * CELL + 120) * SCALE
    width = COLUMNS * CELL * SCALE
    canvas = [bytearray(bytes(BG + (255,)) * (width)) for _ in range(height)]
    for i, (_, sprite) in enumerate(icons):
        blit(canvas, sprite, (i % COLUMNS) * CELL + 1, (i // COLUMNS) * CELL + 1)
    y0 = rows_n * CELL + 50
    grass = terrain.render(0, terrain.tones()[0])
    for i, (family, offset) in enumerate(tiles):
        ax, ay = 70 + i * 120, y0
        if offset not in (16, 3):
            blit(canvas, grass, ax, ay)
        blit(canvas, getattr(highlight, family)(offset), ax, ay, scenery_marker)
    zoo_common.write_png(out, width, height, canvas)
    print(f"{len(icons)} icons + {len(tiles)} selection tiles -> {out}")


if __name__ == "__main__":
    main()
