"""Zoo award icon guards (D-3563): measurements on the packaged icons, as the park window's awards page draws them.
Stdlib only.

The icons are images FIRST_IMAGE.. of zoo.scenery_group.care, in award id order (make_award_icons.py). Each entry's
x/y place it in its 28 x 28 cell, whose corner is where the page draws the award sprite. The thresholds, and the
numbers they were calibrated on, are in test_award_icons.py.
"""
from __future__ import annotations

import itertools
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_award_icons as mi  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

# The awards page is the park window's page background, filled with its secondary colour's midLight shade
# (Rectangle::fillInset). The default theme gives the park window dark yellow (Theme.cpp WC_PARK_INFORMATION); its
# shades are entries 243..254 of OpenRCT2's own palette map for that colour, and midLight is the seventh.
PAGE_MAP = os.path.join(mi.ROOT, "resources", "palettes", "map_base", "palette_map_dark_yellow.png")
REMAP_FIRST, MID_LIGHT = 243, 6
DIFF_RGB = 48.0  # about two shades of a ramp apart: a smaller change does not read as a different pixel
BODY_RGB = 60.0  # a body pixel this close to the page colour melts into it


def page_colour() -> tuple:
    _, _, rows = zc.read_png(PAGE_MAP)
    x = REMAP_FIRST + MID_LIGHT
    return tuple(rows[0][x * 4:x * 4 + 3])


def image_entries(objects: str = mi.OBJECTS) -> list:
    return sg.load_object(mi.TARGET, objects)[1].get("images", [])


def icon_entry(icon: mi.AwardIcon, objects: str = mi.OBJECTS):
    """(object dir, the image entry at the icon's index) or (dir, None) when the object has no such image."""
    path, obj = sg.load_object(mi.TARGET, objects)
    index = mi.AWARD_IMAGE_INDEX[icon.award_id]
    images = obj.get("images", [])
    return path, (images[index] if index < len(images) else None)


def pixels(icon: mi.AwardIcon, objects: str = mi.OBJECTS) -> dict:
    """{(x, y): rgb} of the icon's opaque pixels in cell coordinates; {} when it has no image."""
    path, entry = icon_entry(icon, objects)
    if entry is None:
        return {}
    return {(x + entry["x"], y + entry["y"]): rgb for (x, y), rgb in sg.load_image(path, entry).items()}


def extent(px: dict) -> tuple:
    xs, ys = [x for x, _ in px], [y for _, y in px]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def identity_ramp(px: dict):
    return sg.identity_ramp(px)


def hue_pairs(table: dict) -> list:
    """[(a, b, degrees)] between the identity ramps of every pair in {name: pixels}."""
    ramps = {name: identity_ramp(px) for name, px in table.items()}
    return [(a, b, 0.0 if ramps[a] is None or ramps[b] is None else sg.hue_gap(ramps[a], ramps[b]))
            for a, b in itertools.combinations(sorted(ramps), 2)]


def iou_pairs(table: dict) -> list:
    return [(a, b, sg.iou(set(table[a]), set(table[b]))) for a, b in itertools.combinations(sorted(table), 2)]


def pixel_difference(a: dict, b: dict, page: tuple) -> float:
    """Share of the cell's pixels that look different when the two icons are drawn on the page: a pixel differs
    when its colours are more than DIFF_RGB apart (a transparent pixel shows the page)."""
    cells = [(x, y) for y in range(mi.CELL) for x in range(mi.CELL)]
    return sum(1 for p in cells if rgb_distance(a.get(p, page), b.get(p, page)) > DIFF_RGB) / len(cells)



def difference_pairs(table: dict, page: tuple) -> list:
    return [(a, b, pixel_difference(table[a], table[b], page)) for a, b in itertools.combinations(sorted(table), 2)]


def rgb_distance(a: tuple, b: tuple) -> float:
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def edge(px: dict) -> list:
    """The opaque pixels with a transparent (or off-image) 4-neighbour: what meets the page."""
    return [p for p in px if any((p[0] + dx, p[1] + dy) not in px for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]


def page_contrast(px: dict, page: tuple) -> float:
    """|mean luma of the icon's edge - the page's luma|."""
    rim = edge(px)
    return abs(sum(zp.luma(px[p]) for p in rim) / len(rim) - zp.luma(page)) if rim else 0.0


def body_share_apart(px: dict, page: tuple) -> float:
    """Share of the icon's inner pixels (inside the outline) more than BODY_RGB from the page colour: an icon whose
    body melts into the page reads as an outline only."""
    rim = set(edge(px))
    body = [rgb for p, rgb in px.items() if p not in rim]
    return sum(1 for rgb in body if rgb_distance(rgb, page) > BODY_RGB) / len(body) if body else 0.0



def colour_count(px: dict) -> int:
    return len(set(px.values()))
