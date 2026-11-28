"""Exhibit-house window icon guards (M26, D-3732, D-3735): measurements on the packaged icons, as the Displays page
draws them. Stdlib only.

A kind icon follows each house theme's building images, in the theme's order (house_guards.THEME_KINDS); a species
display icon is the last image of the species' object (an M27 display-only species' only image), and the object's `display.icon` points at it once track A's
display block exists. Each is packaged on its window cell (x = y = 0). The page colour, the outline and the
measurements are the aquarium icons' (aquarium_icon_guards.py); the thresholds are in test_house_icon_guards.py.
"""
import itertools
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_icon_guards as aig  # noqa: E402
import display_icon_parts as dip  # noqa: E402
import house_icon_parts as hip  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402

page_colour, extent, page_contrast, colour_count = aig.page_colour, aig.extent, aig.page_contrast, aig.colour_count

# Every display icon: M26's kinds and species, then the M27 display-only species (display_icon_parts.py), whose icon is
# their only image, so it is also their last.
ALL_ICONS = hip.ICONS + dip.ICONS


def icon_path(name):
    return f"images/icon_{name}.png"


def load_target(target, objects=sg.OBJECTS):
    """(dir, object) of a target: the object, or its stage while it does not exist (zoo_common.packaged_dir)."""
    folder = zc.packaged_dir(objects, target)
    return sg.load_object(os.path.basename(folder), os.path.dirname(folder))


def entry(name, target, objects=sg.OBJECTS):
    """(dir, image entry) of icon `name` in `target`, or (dir, None)."""
    folder, obj = load_target(target, objects)
    return folder, next((e for e in obj.get("images", []) if e.get("path") == icon_path(name)), None)


def pixels(name, target, objects=sg.OBJECTS):
    """{(x, y): rgb} of an icon's opaque pixels where the page draws them (cell coordinates), or None."""
    folder, e = entry(name, target, objects)
    if e is None:
        return None
    return {(x + e["x"], y + e["y"]): rgb for (x, y), rgb in sg.load_image(folder, e).items()}


def first_pixels(icon, objects=sg.OBJECTS):
    """An icon's pixels in its first target (a kind icon is the same PNG in every theme that shows it)."""
    return pixels(icon.name, icon.targets[0], objects) or {}


def display_misses(objects=sg.OBJECTS):
    """[(species, why)] for every display species whose icon is not its last image, or whose display block (when
    present) does not point at it."""
    out = []
    for icon in ALL_ICONS:
        if icon.group != "species":
            continue
        _, obj = load_target(icon.targets[0], objects)
        images = obj.get("images", [])
        if not images or images[-1].get("path") != icon_path(icon.name):
            out.append((icon.name, "not the last image"))
            continue
        display = obj.get("properties", {}).get("display")
        if display is not None and display.get("icon") != len(images) - 1:
            out.append((icon.name, f"display.icon is {display.get('icon')}, the icon is {len(images) - 1}"))
    return out


def group_pairs(group, measure, objects=sg.OBJECTS):
    """[(a, b, measure(pixels a, pixels b))] over every pair of icons in `group`."""
    px = {i.name: first_pixels(i, objects) for i in ALL_ICONS if i.group == group}
    return [(a, b, measure(px[a], px[b])) for a, b in itertools.combinations(sorted(px), 2)]


def hue_gap(a, b):
    ra, rb = sg.identity_ramp(a), sg.identity_ramp(b)
    return 0.0 if ra is None or rb is None else sg.hue_gap(ra, rb)


def silhouette_iou(a, b):
    return sg.iou(set(a), set(b))
