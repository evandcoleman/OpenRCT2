"""Wooden fence: two posts + two rails per tile edge, 24 units tall (wall height 3). The rails are a primary
recolour mask, the wood stain (M10, D-2009); the posts stay baked dark wood.
Authored in tile-local units (0..32) and shifted to centre-relative so the Blender origin is the
tile centre. Two variants: panel_x runs along x at y in [0,2]; panel_y runs along y at x in [0,2]."""
from models.blender_helpers import box, empty, material, model_root

WOOD = (0.58, 0.4, 0.22)
WOOD_DARK = (0.4, 0.27, 0.14)
POST_H, RAIL_TOP = 24.0, 22.0


def _c(v):
    return v - 16.0


def _panel(name, root, along_x, post, rail):
    parent = empty(name, (0, 0, 0), root)
    for a0 in (0.0, 30.0):
        lo, hi = (a0, a0 + 2.0)
        size = (2.0, 2.0, POST_H)
        centre = ((lo + hi) / 2, 1.0) if along_x else (1.0, (lo + hi) / 2)
        loc = (_c(centre[0]), _c(centre[1]), POST_H / 2)
        box(f"{name}_post_{int(a0)}", size, loc, post, parent)
    for top in (RAIL_TOP, RAIL_TOP - 11.0):
        size = (28.0, 1.2, 3.0) if along_x else (1.2, 28.0, 3.0)
        loc = (_c(16.0), _c(1.0), top - 1.5) if along_x else (_c(1.0), _c(16.0), top - 1.5)
        box(f"{name}_rail_{int(top)}", size, loc, rail, parent)


def build():
    post, rail = material("fw_post", WOOD_DARK), material("fw_rail", WOOD, remap="primary")
    root = model_root()
    _panel("panel_x", root, True, post, rail)
    _panel("panel_y", root, False, post, rail)


def pose(objs, animation, frame, frames):
    """Variant selection: animation names are variant names."""
    for name in ("panel_x", "panel_y"):
        visible = name == animation
        objs[name].hide_render = not visible
        for child in objs[name].children:
            child.hide_render = not visible
