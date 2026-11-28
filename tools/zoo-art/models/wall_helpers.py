"""Shared pieces of the panel fences (M10, D-2009). A panel fence has two flat variants, panel_x along x at y in [0, 2]
and panel_y along y at x in [0, 2], authored in tile-local units (0..32) and shifted so the Blender origin is the
tile centre, as fence_wood does.

M25b: a pen fence also has four sloped variants, the engine's wall images 2..5 (Paint.Wall.cpp, PaintWallWall): 2 / 4
are x-runs one land step higher at the x = 0 / x = 32 end, 3 / 5 are y-runs higher at y = 0 / y = 32. A sloped variant
is the flat panel built again and sheared: every vertex rises by the ground's height under it along the edge, so posts
stay vertical, rails follow the run and both ends stand on the ground. The anchor (z = 0) is the low end, where the
engine puts the wall's base."""
import json
import os

import bpy

from models.blender_helpers import box, empty

TILE = 32.0
TILE_HALF = 16.0
EDGE_DEPTH_CENTRE = 1.0  # the panel sits in the first 2 units in from the tile edge
LAND_STEP = 16.0  # game z units: a sloped edge rises one land step from end to end
SPECS = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "art", "zoo"))

# variant -> (runs along x, the tile-local coordinate of its high end along the run, or None when flat), in image order
VARIANTS = {"panel_x": (True, None), "panel_y": (False, None),
            "slope_x_a": (True, 0.0), "slope_y_a": (False, 0.0),
            "slope_x_b": (True, TILE), "slope_y_b": (False, TILE)}

# Per-object slope behaviour (custom property `zoo_slope`): "shear" (the default) follows the ground; "level" keeps
# its shape and rises a whole step, so it stays level over the high end; "ground" stretches from the ground under its
# lowest vertices up to a whole step above its authored top (a post or skirt under a level part).
SLOPE_MODE = "zoo_slope"


def centred(v):
    return v - TILE_HALF


def panel(name, root):
    return empty(name, (0, 0, 0), root)


def edge_box(name, parent, along_x, a_centre, length, depth, height, z_bottom, mat, depth_centre=EDGE_DEPTH_CENTRE):
    """A box `length` long along the edge, centred at `a_centre` (tile-local), `depth` across it, from `z_bottom` up."""
    size = (length, depth, height) if along_x else (depth, length, height)
    a, c = centred(a_centre), centred(depth_centre)
    loc = (a, c, z_bottom + height / 2) if along_x else (c, a, z_bottom + height / 2)
    return box(name, size, loc, mat, parent)


def model_z_scale(asset):
    """The z scale the asset's sprite spec renders it at: authored units are game units divided by it."""
    with open(os.path.join(SPECS, f"{asset}.sprite.json")) as fh:
        scale = json.load(fh).get("modelScale", 1.0)
    return float(scale[2] if isinstance(scale, list) else scale)


def slope_rise(asset):
    """One land step in the asset's authored units."""
    return LAND_STEP / model_z_scale(asset)


def ground_lift(a, high, rise):
    """Ground height above the low end at tile-local `a` along a run one `rise` higher at `high`."""
    a = min(max(a, 0.0), TILE)
    return rise * (1.0 - abs(a - high) / TILE)


def ground_under(variant):
    """(centred x, y in game units) -> the ground's height under a sloped wall variant (any prefix, e.g. glass_), or
    None for a flat or unknown variant."""
    match = next((VARIANTS[name] for name in VARIANTS if variant.endswith(name)), (None, None))
    along_x, high = match
    if high is None:
        return None
    return lambda x, y: ground_lift((x if along_x else y) + TILE_HALF, high, LAND_STEP)


def _descendants(obj):
    for child in obj.children:
        yield child
        yield from _descendants(child)


def shear(parent, root, along_x, high, rise):
    """Lift every mesh under `parent` onto a run `rise` higher at `high` (in the root's authored frame)."""
    bpy.context.view_layer.update()
    to_root = root.matrix_world.inverted()
    for obj in _descendants(parent):
        if obj.type != "MESH":
            continue
        if obj.data.users > 1:
            obj.data = obj.data.copy()
        local_to_root = to_root @ obj.matrix_world
        root_to_local = local_to_root.inverted()
        points = [local_to_root @ v.co for v in obj.data.vertices]
        mode = obj.get(SLOPE_MODE, "shear")
        bottom = min(p.z for p in points)
        for v, p in zip(obj.data.vertices, points):
            ground = ground_lift((p.x if along_x else p.y) + TILE_HALF, high, rise)
            if mode == "level":
                lift = rise
            elif mode == "ground":
                lift = ground if p.z <= bottom + 1e-4 else rise
            else:
                lift = ground
            p.z += lift
            v.co = root_to_local @ p
        obj.data.update()


def build_variants(asset, root, make_panel, names=VARIANTS, prefix=""):
    """Build each variant with `make_panel(name, root, along_x) -> parent` and shear the sloped ones."""
    rise = slope_rise(asset)
    for name, (along_x, high) in names.items():
        parent = make_panel(prefix + name, root, along_x)
        if high is not None:
            shear(parent, root, along_x, high, rise)


def show_variant(objs, animation, names):
    """Variant selection: animation names are variant names."""
    for name in names:
        visible = name == animation
        objs[name].hide_render = not visible
        for child in _descendants(objs[name]):
            child.hide_render = not visible


def pose(objs, animation, frame, frames):
    show_variant(objs, animation, VARIANTS)
