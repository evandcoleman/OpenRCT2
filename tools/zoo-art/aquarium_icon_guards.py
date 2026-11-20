"""Aquarium window icon guards (M24b, D-3419): measurements on the packaged icons, as the Tanks page draws them.
Stdlib only.

The four species icons are image 0 of each tank species object; the four tank icons are the aquarium object's last four
images, in TankKind order. Each is packaged on its window cell (x = y = 0), so the page draws it at the cell's corner.
The thresholds, and the numbers they were calibrated on, are in test_aquarium_icon_guards.py.
"""
import colorsys
import itertools
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_icon_parts as ip  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

AQUARIUM_ID = "zoo.ride.aquarium"
# The ride window's page is filled with its second colour's mid-light shade (Rectangle::fillInset); the default theme
# gives the ride window bordeaux red, palette ramp 4, whose mid-light is the ramp's shade 6.
PAGE_RAMP, PAGE_SHADE = 4, 6


def page_colour():
    return zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * PAGE_RAMP + PAGE_SHADE]


def icon_entry(icon, objects=sg.OBJECTS):
    """(object dir, image entry) the page draws for `icon`, or (dir, None) when it has none yet."""
    path, obj = sg.load_object(icon.target, objects)
    images = obj.get("images", [])
    if icon.slot == "image0":
        return path, (images[0] if images else None)
    tail = images[-len(ip.TANK_ORDER):]
    expected = f"images/icon_{icon.name}.png"
    return path, next((e for e in tail if e.get("path") == expected), None)


def is_placeholder(icon, objects=sg.OBJECTS):
    return bool(sg.load_object(icon.target, objects)[1].get("placeholderArt"))


def pixels(icon, objects=sg.OBJECTS):
    """{(x, y): rgb} of the icon's opaque pixels where the page draws them (cell coordinates), or None."""
    path, entry = icon_entry(icon, objects)
    if entry is None:
        return None
    return {(x + entry["x"], y + entry["y"]): rgb for (x, y), rgb in sg.load_image(path, entry).items()}


def extent(px):
    xs, ys = [x for x, _ in px], [y for _, y in px]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def identity_hue(px):
    """(ramp, hue) of the most used palette ramp outside the shared greys and browns."""
    ramp = sg.identity_ramp(px)
    return ramp, (None if ramp is None else sg.ramp_hue(ramp))


def hue_pairs(group, objects=sg.OBJECTS):
    """[(a, b, gap degrees)] over every pair of icons in `group`."""
    hues = {i.name: identity_hue(pixels(i, objects) or {})[0] for i in ip.ICONS if i.group == group}
    out = []
    for a, b in itertools.combinations(sorted(hues), 2):
        gap = 0.0 if hues[a] is None or hues[b] is None else sg.hue_gap(hues[a], hues[b])
        out.append((a, b, gap))
    return out


def iou_pairs(group, objects=sg.OBJECTS):
    shapes = {i.name: set(pixels(i, objects) or {}) for i in ip.ICONS if i.group == group}
    return [(a, b, sg.iou(shapes[a], shapes[b])) for a, b in itertools.combinations(sorted(shapes), 2)]


def edge(px):
    """The opaque pixels with a transparent (or off-image) 4-neighbour: what meets the page."""
    return [p for p in px if any((p[0] + dx, p[1] + dy) not in px for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]


def page_contrast(px):
    """|mean luma of the icon's edge - the page's luma|."""
    rim = edge(px)
    return abs(sum(zp.luma(px[p]) for p in rim) / len(rim) - zp.luma(page_colour())) if rim else 0.0


def colour_count(px):
    return len(set(px.values()))


def hue_of(rgb):
    return colorsys.rgb_to_hsv(*(c / 255 for c in rgb))[0] * 360.0
