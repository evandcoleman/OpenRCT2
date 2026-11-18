"""Packs cropped sprites into PNG sheets and builds manifest sprite records."""
import os

import zoo_common
from . import palette

SHEET_WIDTH = 1024
GUTTER = 1


def pack(named, directory, filename, raw=False):
    """named: ordered {id: (rows, w, h, xo, yo)}. Writes directory/filename; returns {id: record}.

    Empty sprites (w == 0) get a None record: the engine keeps its blank element. `raw` imports the sheet's sprites
    without RLE: masked draws (terrain edge smoothing) only work on raw images (Drawing.Sprite.cpp).
    """
    placed, x, y, row_h = {}, 0, 0, 0
    for name, (rows, w, h, xo, yo) in named.items():
        if w == 0:
            placed[name] = None
            continue
        if x + w > SHEET_WIDTH:
            x, y, row_h = 0, y + row_h + GUTTER, 0
        placed[name] = (x, y, rows, w, h, xo, yo)
        x, row_h = x + w + GUTTER, max(row_h, h)
    height = y + row_h
    canvas = [bytearray(SHEET_WIDTH * 4) for _ in range(max(height, 1))]
    records = {}
    for name, item in placed.items():
        if item is None:
            records[name] = None
            continue
        sx, sy, rows, w, h, xo, yo = item
        for ry, row in enumerate(rows):
            line = canvas[sy + ry]
            for rx, index in enumerate(row):
                if index is not None:
                    r, g, b = palette.PALETTE[index]
                    line[(sx + rx) * 4:(sx + rx) * 4 + 4] = bytes((r, g, b, 255))
        records[name] = {"sheet": f"sheets/{filename}", "srcX": sx, "srcY": sy, "srcWidth": w, "srcHeight": h,
                         "x": xo, "y": yo}
        if raw:
            records[name]["format"] = "raw"
    os.makedirs(os.path.join(directory, "sheets"), exist_ok=True)
    zoo_common.write_png(os.path.join(directory, "sheets", filename), SHEET_WIDTH, max(height, 1), canvas)
    return records
