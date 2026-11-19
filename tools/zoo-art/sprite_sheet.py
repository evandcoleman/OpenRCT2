"""Isolation sheet of every animal (adult and juvenile) and both staff at zoom 0, from the packaged images (M14).

  python3 -I tools/zoo-art/sprite_sheet.py docs/zoo/screenshots/m14-sprites-z0.png

One row per sprite set, one column per view (d0..d3), each sprite drawn alone on flat grass with its ground anchor at
the same point of every cell, scaled x4 nearest-neighbour and labelled. Animals show idle frame 0; staff have no idle
animation, so they show walking frame 0 (the frame the readability check judges). Remap pixels show the palette's
own remap ramp, not an object colour. Stdlib only; labels use a built-in 3x5 font.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_guards as ag  # noqa: E402
import zoo_palette as zp  # noqa: E402
from zoo_common import write_png  # noqa: E402

SCALE = 4
GRASS = (72, 104, 40)
LABEL_RGB = (240, 240, 230)
GAP_RGB = (24, 28, 24)
MARGIN = 4      # native pixels of grass round the largest sprite
GAP = 2         # sheet pixels between cells
FONT_SCALE = 2  # each font pixel is FONT_SCALE x FONT_SCALE sheet pixels
LABEL_H = 5 * FONT_SCALE + 4
STAFF = ("zookeeper", "vet")

# 3x5 glyphs, rows top to bottom, '#' = ink; only the characters the labels use
FONT = {
    "a": (".#.", "#.#", "###", "#.#", "#.#"), "b": ("##.", "#.#", "##.", "#.#", "##."),
    "c": (".##", "#..", "#..", "#..", ".##"), "d": ("##.", "#.#", "#.#", "#.#", "##."),
    "e": ("###", "#..", "##.", "#..", "###"), "f": ("###", "#..", "##.", "#..", "#.."),
    "g": (".##", "#..", "#.#", "#.#", ".##"), "h": ("#.#", "#.#", "###", "#.#", "#.#"),
    "i": ("###", ".#.", ".#.", ".#.", "###"), "j": ("..#", "..#", "..#", "#.#", ".#."),
    "k": ("#.#", "#.#", "##.", "#.#", "#.#"), "l": ("#..", "#..", "#..", "#..", "###"),
    "m": ("#.#", "###", "###", "#.#", "#.#"), "n": ("##.", "#.#", "#.#", "#.#", "#.#"),
    "o": (".#.", "#.#", "#.#", "#.#", ".#."), "p": ("##.", "#.#", "##.", "#..", "#.."),
    "r": ("##.", "#.#", "##.", "#.#", "#.#"), "s": (".##", "#..", ".#.", "..#", "##."),
    "t": ("###", ".#.", ".#.", ".#.", ".#."), "u": ("#.#", "#.#", "#.#", "#.#", "###"),
    "v": ("#.#", "#.#", "#.#", "#.#", ".#."), "w": ("#.#", "#.#", "###", "###", "#.#"), "y": ("#.#", "#.#", ".#.", ".#.", ".#."),
    "z": ("###", "..#", ".#.", "#..", "###"), "0": ("###", "#.#", "#.#", "#.#", "###"),
    "1": (".#.", "##.", ".#.", ".#.", "###"), "2": ("##.", "..#", ".#.", "#..", "###"),
    "3": ("##.", "..#", ".#.", "..#", "##."), "_": ("...", "...", "...", "...", "###"),
    " ": ("...", "...", "...", "...", "..."),
}


def glyph(char: str) -> list:
    """Rows of booleans for `char`; a character without a glyph draws as a filled box, so a gap is visible."""
    rows = FONT.get(char, ("###",) * 5)
    return [[c == "#" for c in row] for row in rows]


def rows_of_sets() -> list:
    """(label, asset, age, anim) per sheet row: each animal adult then juvenile, then the staff."""
    rows = []
    for asset in ag.zc.ASSET_IDS:
        if ag.asset_kind(asset) != "animal":
            continue
        rows.append((asset, asset, "adult", ag.readability_anim("animal")))
        if ag.has_juvenile(asset):
            rows.append((f"{asset} juv", asset, ag.JUVENILE, ag.readability_anim("animal")))
    rows += [(asset, asset, "adult", ag.readability_anim("peep")) for asset in STAFF]
    return rows


def load_cells(rows: list) -> list:
    """For each row, the four views as Sprites (pixels keyed by anchor-relative position)."""
    return [[ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, anim, 0, d, age)) for d in ag.DIRECTIONS]
            for _label, asset, age, anim in rows]


def cell_geometry(cells: list) -> tuple:
    """(width, height, anchor_x, anchor_y) in native pixels that fit every sprite with MARGIN all round."""
    xs = [x for row in cells for s in row for x, _ in s.pixels]
    ys = [y for row in cells for s in row for _, y in s.pixels]
    width = max(xs) - min(xs) + 1 + 2 * MARGIN
    height = max(ys) - min(ys) + 1 + 2 * MARGIN
    return width, height, MARGIN - min(xs), MARGIN - min(ys)


def text_width(text: str) -> int:
    """Sheet pixels a label takes (3-pixel glyphs plus 1 pixel of spacing, at FONT_SCALE)."""
    return (len(text) * 4 - 1) * FONT_SCALE


def cell_size(cells: list, rows: list) -> tuple:
    """(width, height) of one cell in sheet pixels: the scaled sprite area or the widest label, plus the label strip."""
    cw, ch, _ax, _ay = cell_geometry(cells)
    widest = max(text_width(f"{label} d0") for label, *_ in rows) + 4
    return max(cw * SCALE, widest), ch * SCALE + LABEL_H


def build_sheet(rows: list, cells: list) -> tuple:
    """(width, height, RGBA rows) of the sheet: a label strip under each scaled cell."""
    palette = zp.standard_palette()
    _cw, ch, ax, ay = cell_geometry(cells)
    cell_w, cell_h = cell_size(cells, rows)
    # the sprite area is centred in the cell when a label makes the cell wider than the scaled sprite
    inset = (cell_w - _cw * SCALE) // 2
    width = len(ag.DIRECTIONS) * (cell_w + GAP) + GAP
    height = len(rows) * (cell_h + GAP) + GAP
    canvas = [bytearray(bytes(GAP_RGB) + b"\xff") * width for _ in range(height)]

    def fill(x0, y0, w, h, rgb):
        """Paint a rectangle, clipped to the canvas so a row never changes length."""
        x0, x1 = max(0, x0), min(width, x0 + w)
        for y in range(max(0, y0), min(height, y0 + h)):
            if x1 > x0:
                canvas[y][x0 * 4:x1 * 4] = (bytes(rgb) + b"\xff") * (x1 - x0)

    for r, ((label, *_rest), views) in enumerate(zip(rows, cells)):
        for d, sprite in enumerate(views):
            ox, oy = GAP + d * (cell_w + GAP), GAP + r * (cell_h + GAP)
            fill(ox, oy, cell_w, ch * SCALE, GRASS)
            for (x, y), index in sprite.pixels.items():
                fill(ox + inset + (ax + x) * SCALE, oy + (ay + y) * SCALE, SCALE, SCALE, palette[index])
            draw_text(fill, f"{label} d{d}", ox + 2, oy + ch * SCALE + 2)
    return width, height, canvas


def draw_text(fill, text: str, x: int, y: int) -> None:
    for i, char in enumerate(text.lower()):
        for gy, line in enumerate(glyph(char)):
            for gx, ink in enumerate(line):
                if ink:
                    fill(x + (i * 4 + gx) * FONT_SCALE, y + gy * FONT_SCALE, FONT_SCALE, FONT_SCALE, LABEL_RGB)


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out")
    args = parser.parse_args(argv)
    rows = rows_of_sets()
    write_png(args.out, *build_sheet(rows, load_cells(rows)))
    print(f"wrote {args.out} ({len(rows)} rows x {len(ag.DIRECTIONS)} views)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
