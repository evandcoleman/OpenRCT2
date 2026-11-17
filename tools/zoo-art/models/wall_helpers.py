"""Shared pieces of the panel fences (M10, D-2009). A panel fence has two variants, panel_x along x at y in [0, 2]
and panel_y along y at x in [0, 2], authored in tile-local units (0..32) and shifted so the Blender origin is the
tile centre, as fence_wood does."""
from models.blender_helpers import box, empty

TILE_HALF = 16.0
EDGE_DEPTH_CENTRE = 1.0  # the panel sits in the first 2 units in from the tile edge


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


def pose(objs, animation, frame, frames):
    """Variant selection: animation names are variant names."""
    for name in ("panel_x", "panel_y"):
        visible = name == animation
        objs[name].hide_render = not visible
        for child in objs[name].children:
            child.hide_render = not visible
