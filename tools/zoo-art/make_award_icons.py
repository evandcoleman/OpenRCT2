"""The zoo award icons (zoo awards update, plan step 6, D-3560..D-3563). Stdlib only, deterministic.

Ten procedural badges, one per zoo award, drawn on award_canvas in the game palette and lit from the upper left.
Each has its own silhouette and its own identity ramp (the most used ramp outside the shared greys and browns), so
two icons never differ only in colour (test_award_icons.py).

Where they go (D-3561): images 2..11 of `zoo.scenery_group.care`, after the group's tab icon and preview, in award id
order (AWARD_IMAGE_INDEX). Every zoo park loads that group (MinimalPark.cpp kMinimalParkExtraObjects, since M17), as
the aquarium carries its tank icons (D-3419). The art is generated here, not rendered, so `make_scenery_groups.py`
keeps these images when it rewrites the group.

Cell (D-3562): the park window's awards page draws each award sprite at its row origin, rows 32 px apart, with the
text 34 px to the right (Park.cpp onDrawAwards). RCT2's award badges fill at most 28 x 28 from that origin, so each
icon is packaged on a 28 x 28 cell: cropped to its pixels, with x/y its place in the cell.

    python3 -I tools/zoo-art/make_award_icons.py [--objects data/zoo/objects] [--sheet out.png]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from dataclasses import dataclass
from typing import Callable

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import award_canvas as ac  # noqa: E402
import zoo_common as zc  # noqa: E402
from award_canvas import Canvas  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
OBJECTS = os.path.join(ROOT, "data", "zoo", "objects")
TARGET = "zoo.scenery_group.care"
FIRST_IMAGE = 2  # after the group's tab icon (0) and object-selection preview (1)
IMAGE_PREFIX = "images/award_"
CELL = 28

# Palette ramps (zoo_palette): identity ramps, one per icon, and the shared neutrals any icon may use. Only 'normal'
# entries: ramp 3 (gold) and ramp 16 (pink) are the tertiary and secondary remap ranges, which the image importer
# never keeps in an object image (ImageImporter::GetPaletteIndexType), so the trophy is orange-gold and the heart red.
ORANGE, LIME, SAGE, TEAL, RED, YELLOW, BLUE, INDIGO, LEAF, PURPLE = 14, 7, 6, 15, 13, 1, 10, 9, 11, 12
GREY, PLASTER, MOSS = 0, 17, 5


@dataclass(frozen=True)
class AwardIcon:
    award_id: int  # AwardType value (ZooAwards.h: 17..21 the M10 awards, 22..25 this update, 26 gentle rides)
    name: str
    ramp: int  # the designed identity ramp
    draw: Callable[[], Canvas]


# ---- the designs (28 x 28, art inside [1, 27) so the outline fits) ---------------------------------------------------

def star(cx: float, cy: float, r_out: float, r_in: float):
    pts = []
    for k in range(10):
        a = -math.pi / 2 + k * math.pi / 5
        r = r_out if k % 2 == 0 else r_in
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return ac.polygon(pts)


def paw(c: Canvas, cx: float, cy: float, scale: float, colour: int) -> None:
    """A paw print: a pad and three toes."""
    c.fill(ac.ellipse(cx, cy + 1.6 * scale, 2.6 * scale, 2.0 * scale), colour)
    for dx, dy in ((-2.6, -1.6), (0.0, -2.8), (2.6, -1.6)):
        c.fill(ac.disc(cx + dx * scale, cy + dy * scale, 1.25 * scale), colour)


def best_zoo() -> Canvas:
    """An orange-gold cup with two handles on a dark plinth."""
    c = Canvas(CELL, CELL)
    c.fill(ac.rect(7, 20, 21, 26), ac.vertical(GREY, 4, 2, 20, 26))
    c.fill(ac.rect(6, 19, 22, 21), ac.flat(GREY, 6))
    c.fill(ac.rect(10, 22, 18, 24), ac.flat(ORANGE, 9))
    c.fill(ac.ellipse(14, 18.3, 4.6, 1.4), ac.flat(ORANGE, 6))
    c.fill(ac.polygon(((12, 13), (16, 13), (15, 18), (13, 18))), ac.horizontal(ORANGE, 10, 6, 12, 16))
    handles = ac.union(ac.minus(ac.ring(5.6, 8.5, 3.6, 1.7), ac.rect(7.5, 0, 21, 28)),
                       ac.minus(ac.ring(22.4, 8.5, 3.6, 1.7), ac.rect(7, 0, 20.5, 28)))
    c.fill(handles, ac.flat(ORANGE, 8))
    bowl = ac.union(ac.rect(6, 3, 22, 7), lambda x, y: y >= 7 and ac.ellipse(14, 7, 8, 7.5)(x, y))
    c.fill(bowl, ac.dome(ORANGE, 9.2, 14, 8, 8, spread=2.6))
    c.fill(ac.ellipse(14, 3.8, 7, 1.3), ac.flat(ORANGE, 6))
    c.fill(star(14, 9.6, 3.6, 1.6), ac.flat(ORANGE, 11))
    return c


def best_animal_care() -> Canvas:
    """A green rosette with two ribbon tails and a white cross."""
    c = Canvas(CELL, CELL)
    c.fill(ac.polygon(((10, 13), (14.5, 15), (11.5, 26), (9.5, 23.5), (6.5, 25.5))), ac.flat(LIME, 4))
    c.fill(ac.polygon(((18, 13), (13.5, 15), (16.5, 26), (18.5, 23.5), (21.5, 25.5))), ac.flat(LIME, 3))
    cx, cy = 14.0, 10.5

    def scallop(x: float, y: float) -> bool:
        a = math.atan2(y - cy, x - cx)
        return math.hypot(x - cx, y - cy) <= 8.4 + 1.3 * math.cos(10 * a)
    c.fill(scallop, ac.dome(LIME, 6.5, cx, cy, 9, spread=3.0, gloss=False))
    c.fill(ac.ring(cx, cy, 5.6, 1.0), ac.flat(LIME, 3))
    c.fill(ac.disc(cx, cy, 4.6), ac.dome(GREY, 10, cx, cy, 4.6, spread=1.5, gloss=False))
    c.fill(ac.union(ac.rect(13, 7.5, 15, 13.5), ac.rect(11, 9.5, 17, 11.5)), ac.flat(LIME, 5))
    return c


def worst_animal_care() -> Canvas:
    """A drab, chipped and cracked empty food bowl with stink lines and a fly over it: the negative variant."""
    c = Canvas(CELL, CELL)
    cx, cy = 13.5, 16.5
    chip = ac.polygon(((17.5, 12), (23.5, 12), (20.5, 17.5)))
    body = ac.minus(ac.union(lambda x, y: y >= cy and ac.ellipse(cx, cy, 11.5, 8)(x, y),
                             ac.ellipse(cx, cy, 11.5, 3)), chip)
    c.fill(body, ac.dome(SAGE, 6, 11, 18, 11, spread=3.0, gloss=False))
    c.fill(ac.minus(ac.ellipse(cx, cy, 9.8, 2.0), chip), ac.flat(SAGE, 1))
    for (x0, y0), (x1, y1) in zip(((20.5, 18), (19, 20.5), (20.5, 22.5)), ((19, 20.5), (20.5, 22.5), (19.5, 24.5))):
        c.fill(ac.segment(x0, y0, x1, y1, 1.0), ac.flat(SAGE, 0))
    for x in (8.5, 15.5):
        wave = ((x, 11.5), (x - 1.3, 9.5), (x, 7.5), (x - 1.3, 5.5), (x, 3.5))
        for (x0, y0), (x1, y1) in zip(wave, wave[1:]):
            c.fill(ac.segment(x0, y0, x1, y1, 1.0), ac.flat(SAGE, 3))
    c.fill(ac.union(ac.disc(21.2, 3.6, 1.1), ac.disc(23.8, 3.6, 1.1)), ac.flat(GREY, 10))
    c.fill(ac.disc(22.5, 5.5, 1.3), ac.flat(GREY, 1))
    return c


def best_animal_variety() -> Canvas:
    """A teal globe of the world's animals on a stand."""
    c = Canvas(CELL, CELL)
    c.fill(ac.ellipse(14, 25, 6, 1.6), ac.flat(GREY, 4))
    c.fill(ac.rect(13, 20, 15, 25), ac.flat(GREY, 6))
    c.fill(ac.minus(ac.ring(14, 11.5, 11.2, 1.6), ac.rect(0, 0, 15, 28)), ac.flat(GREY, 8))
    c.fill(ac.disc(14, 11.5, 9), ac.dome(TEAL, 6.5, 14, 11.5, 9, spread=3.5))
    land = ac.union(ac.ellipse(10.5, 8, 3.4, 2.3, 0.5), ac.ellipse(17.5, 13.5, 2.5, 3.6, -0.35),
                    ac.ellipse(10, 15.5, 1.8, 1.3))
    c.fill(lambda x, y: land(x, y) and ac.disc(14, 11.5, 8.6)(x, y), ac.dome(MOSS, 7, 14, 11.5, 9, spread=2.5,
                                                                          gloss=False))
    return c


def most_loved_animals() -> Canvas:
    """A red heart with a paw print."""
    c = Canvas(CELL, CELL)
    heart = ac.union(ac.disc(9.3, 9.3, 5.8), ac.disc(18.7, 9.3, 5.8),
                     ac.polygon(((3.8, 11), (14, 25), (24.2, 11), (14, 9))))
    c.fill(heart, ac.dome(RED, 6.5, 13, 11, 11, spread=3.0))
    paw(c, 14, 13.5, 1.15, ac.shade(RED, 11))
    return c


def best_breeding_programme() -> Canvas:
    """A yellow chick hatching from a cracked egg."""
    c = Canvas(CELL, CELL)
    c.fill(ac.disc(13.5, 11.5, 6.3), ac.dome(YELLOW, 10.4, 13.5, 11.5, 6.3, spread=1.6, gloss=False))
    c.fill(ac.ellipse(10.5, 14, 2.4, 1.5, 0.3), ac.flat(YELLOW, 8))
    c.fill(ac.polygon(((18.5, 10.5), (22.5, 12), (18.5, 13.5))), ac.flat(ORANGE, 6))
    c.dot(16, 9, ac.OUTLINE).dot(16, 10, ac.OUTLINE)

    def zig(x: float) -> float:
        return 16.0 + 1.6 * abs(((x - 6) % 3.0) - 1.5)
    c.fill(lambda x, y: y >= zig(x) and ac.ellipse(14, 19, 8, 7)(x, y), ac.dome(GREY, 9.5, 14, 19, 8, spread=2.0,
                                                                                gloss=False))
    c.fill(ac.polygon(((8, 7), (11, 4), (15, 3.5), (17.5, 5), (16, 6.5), (14.5, 5.5), (12.5, 7), (10.5, 6.2))),
           ac.flat(GREY, 10))
    return c


def best_aquarium() -> Canvas:
    """A blue fish with bubbles."""
    c = Canvas(CELL, CELL)
    c.fill(ac.polygon(((18.5, 16), (26, 9.5), (24.5, 16), (26, 22.5))), ac.flat(BLUE, 5))
    c.fill(ac.polygon(((8, 11), (12.5, 6.5), (16.5, 10.5))), ac.flat(BLUE, 4))
    c.fill(ac.ellipse(12.5, 16, 9, 6.2), ac.dome(BLUE, 6.5, 12.5, 16, 8, spread=3.0))
    c.fill(ac.ellipse(12, 19, 6, 1.6), ac.flat(BLUE, 9))
    c.fill(ac.minus(ac.ring(11, 15.5, 4.2, 1.0), ac.rect(0, 0, 10.5, 28)), ac.flat(BLUE, 3))
    c.fill(ac.disc(7.5, 14.5, 1.6), ac.flat(GREY, 11))
    c.dot(7, 14, ac.OUTLINE)
    c.fill(ac.disc(21, 5.2, 1.8), ac.flat(BLUE, 9))
    c.fill(ac.disc(17, 2.6, 1.2), ac.flat(BLUE, 10))
    return c


def best_animal_encounters() -> Canvas:
    """An indigo encounter ticket with a paw print, tilted."""
    c = Canvas(CELL, CELL)
    angle = -0.38
    ticket = ac.minus(ac.rect(2.5, 8, 25.5, 20),
                      ac.union(ac.disc(2.5, 14, 2.3), ac.disc(25.5, 14, 2.3)))
    c.fill(ac.rotated(ticket, 14, 14, angle), ac.vertical(INDIGO, 8, 5, 5, 23))
    for y in (9.5, 12.5, 15.5, 18.5):
        c.fill(ac.rotated(ac.rect(19, y - 0.5, 20, y + 1), 14, 14, angle), ac.flat(INDIGO, 3))
    c.fill(ac.rotated(ac.rect(4.5, 10, 18, 18), 14, 14, angle), ac.flat(INDIGO, 7))
    toes = ac.union(ac.disc(7.6, 11.6, 1.4), ac.disc(11.0, 10.3, 1.4), ac.disc(14.4, 11.6, 1.4),
                    ac.ellipse(11, 15.2, 3.0, 2.2))
    c.fill(ac.rotated(toes, 14, 14, angle), ac.flat(GREY, 11))
    return c


def best_walk_through_exhibits() -> Canvas:
    """A leafy arch over a path, a bird flying through."""
    c = Canvas(CELL, CELL)
    frame = ac.minus(ac.union(ac.rect(3.5, 12, 24.5, 26), ac.disc(14, 12, 10.5)),
                     ac.union(ac.rect(8.5, 12, 19.5, 26), ac.disc(14, 12, 5.5)))
    opening = ac.union(ac.rect(8.5, 12, 19.5, 26), ac.disc(14, 12, 5.5))
    c.fill(frame, ac.dome(LEAF, 6, 12, 12, 12, spread=3.0, gloss=False))
    for k in range(9):
        a = math.pi * (1 + k / 8)
        c.fill(ac.disc(14 + 8.2 * math.cos(a), 12 + 8.2 * math.sin(a), 1.4), ac.flat(LEAF, 8 if k % 2 else 4))
    for y in (16, 20, 24):
        c.fill(ac.disc(5.7, y, 1.3), ac.flat(LEAF, 8)).fill(ac.disc(22.3, y - 2, 1.3), ac.flat(LEAF, 4))
    c.fill(opening, ac.flat(LEAF, 1))
    c.fill(ac.polygon(((12.5, 17), (15.5, 17), (19.5, 26), (8.5, 26))), ac.vertical(PLASTER, 6, 9, 17, 26))
    for (x0, y0), (x1, y1) in (((11, 10), (14, 12.2)), ((14, 12.2), (17, 10))):
        c.fill(ac.segment(x0, y0, x1, y1, 1.3), ac.flat(GREY, 11))
    return c


def best_gentle_rides() -> Canvas:
    """A carousel: a purple-and-white striped canopy over a horse."""
    c = Canvas(CELL, CELL)
    c.fill(ac.ellipse(14, 24, 11.5, 2.4), ac.flat(PLASTER, 5))
    c.fill(ac.ellipse(14, 23, 11.5, 2.2), ac.flat(PLASTER, 8))
    for x in (5, 22):
        c.fill(ac.rect(x, 10, x + 1.5, 23), ac.flat(GREY, 9))
    c.fill(ac.rect(12.5, 10, 15.5, 22), ac.flat(GREY, 6))
    horse = ac.union(ac.ellipse(13.5, 17, 4.3, 2.1), ac.segment(17, 16.2, 19, 13.4, 2.4),
                     ac.segment(11, 18, 10, 21.2, 1.2), ac.segment(16, 18, 17, 21.2, 1.2),
                     ac.segment(9.6, 16.5, 8.2, 18.5, 1.2))
    c.fill(horse, ac.flat(GREY, 10))
    canopy = ac.polygon(((14, 1.5), (26, 9.8), (2, 9.8)))

    def stripes(x: float, y: float) -> int:
        band = int(math.floor(math.atan2(x - 14, y - 1.5) / 0.32 + 0.5)) % 2
        return ac.shade(PURPLE, 6.5 - (y - 1.5) * 0.25) if band == 0 else ac.shade(GREY, 10.5 - (y - 1.5) * 0.15)
    c.fill(canopy, stripes)
    valance = ac.union(ac.rect(2, 9.5, 26, 11), *(ac.disc(3.5 + 3 * k, 11, 1.5) for k in range(8)))
    c.fill(valance, ac.flat(PURPLE, 4))
    return c


ICONS = (
    AwardIcon(17, "best_zoo", ORANGE, best_zoo),
    AwardIcon(18, "best_animal_care", LIME, best_animal_care),
    AwardIcon(19, "worst_animal_care", SAGE, worst_animal_care),
    AwardIcon(20, "best_animal_variety", TEAL, best_animal_variety),
    AwardIcon(21, "most_loved_animals", RED, most_loved_animals),
    AwardIcon(22, "best_breeding_programme", YELLOW, best_breeding_programme),
    AwardIcon(23, "best_aquarium", BLUE, best_aquarium),
    AwardIcon(24, "best_animal_encounters", INDIGO, best_animal_encounters),
    AwardIcon(25, "best_walk_through_exhibits", LEAF, best_walk_through_exhibits),
    AwardIcon(26, "best_gentle_rides", PURPLE, best_gentle_rides),
)
# Award id -> image index in TARGET (step 7 adds the object's image base). Ids follow ZooAwards.h and D-3548.
AWARD_IMAGE_INDEX = {icon.award_id: FIRST_IMAGE + k for k, icon in enumerate(ICONS)}


# ---- packaging -------------------------------------------------------------------------------------------------------

def render(icon: AwardIcon) -> Canvas:
    return icon.draw().outlined()


def entry_path(icon: AwardIcon) -> str:
    return f"{IMAGE_PREFIX}{icon.name}.png"


def merged_images(images: list, entries: list) -> list:
    """`images` without any earlier award icons, then `entries` from FIRST_IMAGE on."""
    own = [e for e in images if not e.get("path", "").startswith(IMAGE_PREFIX)]
    if len(own) != FIRST_IMAGE:
        raise SystemExit(f"{TARGET}: expected {FIRST_IMAGE} images of its own before the award icons, found {len(own)}")
    return own + entries


def package(objects: str = OBJECTS) -> list:
    """Write every icon's PNG into TARGET and set its image entries; returns the entries."""
    folder = os.path.join(objects, TARGET)
    with open(os.path.join(folder, "object.json"), encoding="utf-8") as fh:
        obj = json.load(fh)
    img_dir = os.path.join(folder, "images")
    os.makedirs(img_dir, exist_ok=True)
    keep = {os.path.basename(entry_path(i)) for i in ICONS}
    for stale in os.listdir(img_dir):
        if stale.startswith("award_") and stale not in keep:
            os.remove(os.path.join(img_dir, stale))
    entries = []
    for icon in ICONS:
        canvas = render(icon)
        x0, y0, x1, y1 = canvas.bbox()
        zc.write_png(os.path.join(folder, entry_path(icon)), x1 - x0, y1 - y0, canvas.rgba_rows((x0, y0, x1, y1)))
        entries.append({"path": entry_path(icon), "x": x0, "y": y0})
    merged = dict(obj, images=merged_images(obj.get("images", []), entries))
    with open(os.path.join(folder, "object.json"), "w", encoding="utf-8") as fh:
        json.dump(merged, fh, indent=2)
        fh.write("\n")
    return entries


# ---- contact sheet ---------------------------------------------------------------------------------------------------

def contact_sheet(path: str, page_rgb: tuple, scale: int = 4) -> None:
    """Left: the icons at 1x as the awards page stacks them (32 px rows on the page colour). Right: each at `scale`x,
    five to a row, on the same colour."""
    import zoo_palette as zp
    palette = zp.standard_palette()
    rendered = [render(i) for i in ICONS]
    pad, row = 4, 32
    left_w, left_h = 4 + CELL + 4, 4 + row * len(ICONS)
    cols = 5
    big = CELL * scale + 8
    right_w, right_h = cols * big + 8, ((len(ICONS) + cols - 1) // cols) * big + 8
    w, h = left_w + pad + right_w, max(left_h, right_h)
    rows = [bytearray(bytes(page_rgb) + b"\xff") * w for _ in range(h)]

    def put(x: int, y: int, index: int, size: int) -> None:
        rgb = bytes(palette[index][:3]) + b"\xff"
        for yy in range(y, y + size):
            for xx in range(x, x + size):
                rows[yy][xx * 4:xx * 4 + 4] = rgb

    for k, canvas in enumerate(rendered):
        for y in range(CELL):
            for x in range(CELL):
                index = canvas.px[y][x]
                if index is None:
                    continue
                put(4 + x, 4 + row * k + y, index, 1)
                bx, by = left_w + pad + 8 + (k % cols) * big, 8 + (k // cols) * big
                put(bx + x * scale, by + y * scale, index, scale)
    zc.write_png(path, w, h, rows)


def main(argv: list | None = None) -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--objects", default=OBJECTS)
    parser.add_argument("--sheet", help="also write a 1x + 4x contact sheet PNG here")
    args = parser.parse_args(argv)
    entries = package(args.objects)
    print(f"packaged {len(entries)} award icons -> {os.path.join(args.objects, TARGET)}")
    if args.sheet:
        import award_icon_guards as guards
        contact_sheet(args.sheet, guards.page_colour())
        print(f"contact sheet -> {args.sheet}")


if __name__ == "__main__":
    main()
