"""Glass viewing wall (M21b, D-3119): a steel-framed glass pane per tile edge for water exhibits. Two dark steel posts,
a top rail and a low sill, with two pale glints across the pane so it reads as glass on any background. Authored 24
units tall (wall height 3, the pane from the ground to the top rail).

The engine draws a `hasGlass` wall as two images (Paint.Wall.cpp, PaintWallWall): the frame, then image + 6 as a
transparency mask in the wall's primary colour, which tints whatever is behind the pane (the glass palettes come from
OpenRCT2's palettes.dat, so this works in open mode). So there are two kinds of variant: the panel fences' six
(`panel_*` flat, `slope_*` sheared up a land step, M25b; wall_helpers.VARIANTS) are the frame, slots 0-5, and the same
six again prefixed `glass_` are the pane alone, slots 6-11 (frame + 6), whose colours do not matter, only its shape."""
from models.blender_helpers import material, model_root
from models.wall_helpers import VARIANTS as FRAME_VARIANTS
from models.wall_helpers import build_variants, edge_box, panel, show_variant

STEEL = (0.17, 0.19, 0.22)
STEEL_LIGHT = (0.42, 0.46, 0.5)
GLINT = (0.9, 0.96, 1.0)
PANE = (0.55, 0.75, 0.85)
POST_H = 24.0
RAIL_H = 2.0
SILL_H = 2.0
POST_W = 2.0
PANE_DEPTH = 0.8
PANE_PREFIX = "glass_"
VARIANTS = (*FRAME_VARIANTS, *(PANE_PREFIX + name for name in FRAME_VARIANTS))


def _frame(name, root, along_x, steel, rail, glint):
    parent = panel(name, root)
    for a in (1.0, 31.0):
        edge_box(f"{name}_post_{int(a)}", parent, along_x, a, POST_W, 2.0, POST_H, 0.0, steel)
    edge_box(f"{name}_rail", parent, along_x, 16.0, 28.0, 1.6, RAIL_H, POST_H - RAIL_H, rail)
    edge_box(f"{name}_sill", parent, along_x, 16.0, 28.0, 1.6, SILL_H, 0.0, steel)
    # two pale diagonal streaks on the pane, stepped up along the edge: the light catching the glass
    for i, (a0, z0, steps) in enumerate(((8.0, 8.0, 4), (14.0, 6.0, 3))):
        for k in range(steps):
            edge_box(f"{name}_glint_{i}_{k}", parent, along_x, a0 + 1.6 * k, 1.6, 0.4, 2.0, z0 + 2.4 * k, glint,
                     depth_centre=0.6)
    return parent

def _glass(name, root, along_x, pane):
    parent = panel(name, root)
    edge_box(f"{name}_pane", parent, along_x, 16.0, 28.0, PANE_DEPTH, POST_H, 0.0, pane)
    return parent


def build():
    steel, rail = material("gw_steel", STEEL), material("gw_rail", STEEL_LIGHT)
    glint, pane = material("gw_glint", GLINT), material("gw_pane", PANE)
    root = model_root()
    build_variants("glass_wall", root, lambda name, root, along_x: _frame(name, root, along_x, steel, rail, glint))
    build_variants("glass_wall", root, lambda name, root, along_x: _glass(name, root, along_x, pane), prefix=PANE_PREFIX)


def pose(objs, animation, frame, frames):
    show_variant(objs, animation, VARIANTS)
