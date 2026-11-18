"""Wooden gate (door wall): same posts and rails as fence_wood, with a hinged leaf that swings. The frame (lintel and
leaf rails) is a primary recolour mask like the fence rails (M10, D-2009); posts and stiles stay baked.

Door walls use 36 images (Paint.Wall.cpp PaintWallDoor, DirectionToDoorImageOffset): offsets 0, 2 are the closed gate
for edges along x (0) and along y (2); each offset o is a pair, image o = posts + leaf and image o+1 = posts +
lintel (drawn as the low and high bounding boxes of the same door). Offsets 4k (x edge) and 4k+2 (y edge) for
k = 1..4 are the four swing steps 15/30/60/90 degrees to side A, k = 5..8 the same steps to side B.
Variant names are `<offset>_leaf` / `<offset>_lintel`; `pose` parses them."""
import math
import re

from models.blender_helpers import box, empty, material, model_root

WOOD = (0.58, 0.4, 0.22)
WOOD_DARK = (0.4, 0.27, 0.14)
POST_H, LINTEL_TOP, LINTEL_H = 24.0, 24.0, 3.0
LEAF_LEN, LEAF_BOTTOM, LEAF_TOP = 26.0, 3.0, 21.0
# No 45 degree step: a leaf at 45 degrees is seen edge-on in two camera rotations (M14, D-2418)
STEPS = (15.0, 30.0, 60.0, 90.0)
PIVOT_LOCAL = 1.0  # hinge centre across the edge; posts are 2 wide
LEAF_START = 3.0   # first leaf unit along the edge (post occupies 0..2, 1 unit gap)


def _c(v):
    return v - 16.0


def swing_for_offset(offset):
    """(is_y_edge, angle_degrees, side) for a door image offset (even). Side +1 = A, -1 = B."""
    is_y = offset % 4 == 2
    k = (offset - (2 if is_y else 0)) // 4
    if k == 0:
        return is_y, 0.0, 1
    return is_y, STEPS[(k - 1) % 4], (1 if k <= 4 else -1)


def _posts(name, root, along_x, post):
    for a0 in (0.0, 30.0):
        a = a0 + 1.0
        loc = (_c(a), _c(1.0), POST_H / 2) if along_x else (_c(1.0), _c(a), POST_H / 2)
        box(f"{name}_post_{int(a0)}", (2.0, 2.0, POST_H), loc, post, root)


def _leaf(name, root, along_x, mat, post):
    """Leaf modelled along +x of a hinge empty at the hinge post; the empty is yawed for y edges and swings."""
    hinge_a = _c(LEAF_START - 0.5)
    hinge = empty(f"{name}_hinge", (hinge_a, _c(PIVOT_LOCAL), 0) if along_x else (_c(PIVOT_LOCAL), hinge_a, 0), root)
    swing = empty(f"{name}_swing", (0, 0, 0), hinge)
    box(f"{name}_rail_hi", (LEAF_LEN, 1.2, 3.0), (LEAF_LEN / 2, 0, LEAF_TOP - 1.5), mat, swing)
    box(f"{name}_rail_lo", (LEAF_LEN, 1.2, 3.0), (LEAF_LEN / 2, 0, LEAF_BOTTOM + 1.5), mat, swing)
    box(f"{name}_midrail", (LEAF_LEN - 2, 0.9, 2.0), (LEAF_LEN / 2, 0, (LEAF_BOTTOM + LEAF_TOP) / 2), mat, swing)
    for u in (1.0, LEAF_LEN / 2, LEAF_LEN - 1.0):
        box(f"{name}_stile_{int(u)}", (1.6, 1.2, LEAF_TOP - LEAF_BOTTOM), (u, 0, (LEAF_BOTTOM + LEAF_TOP) / 2), post, swing)
    return hinge, swing


def build():
    wood, post = material("fg_rail", WOOD, remap="primary"), material("fg_post", WOOD_DARK)
    root = model_root()
    for axis, along_x in (("x", True), ("y", False)):
        _posts(f"posts_{axis}", root, along_x, post)
        lintel_len = 28.0
        loc = (_c(16.0), _c(1.0), LINTEL_TOP - LINTEL_H / 2) if along_x else (_c(1.0), _c(16.0), LINTEL_TOP - LINTEL_H / 2)
        size = (lintel_len, 1.8, LINTEL_H) if along_x else (1.8, lintel_len, LINTEL_H)
        box(f"lintel_{axis}", size, loc, wood, root)
        hinge, _ = _leaf(f"leaf_{axis}", root, along_x, wood, post)
        if not along_x:
            hinge.rotation_euler = (0.0, 0.0, math.radians(90.0))


def pose(objs, animation, frame, frames):
    match = re.fullmatch(r"(\d+)_(leaf|lintel)", animation)
    if not match:
        raise KeyError(animation)
    offset, part = int(match.group(1)), match.group(2)
    is_y, angle, side = swing_for_offset(offset)
    axis = "y" if is_y else "x"
    for obj in objs.values():
        if obj.name in ("MODEL",) or obj.type not in ("MESH", "EMPTY"):
            continue
        name = obj.name
        if name.startswith("posts_"):
            obj.hide_render = not name.startswith(f"posts_{axis}")
        elif name.startswith("lintel_"):
            obj.hide_render = not (part == "lintel" and name.endswith(axis))
        elif name.startswith("leaf_"):
            obj.hide_render = not (part == "leaf" and name.startswith(f"leaf_{axis}"))
    # the swing empty rotates the leaf into (side A) or away from (side B) the tile; y edges swing the other way round
    swing = objs[f"leaf_{axis}_swing"]
    sign = (-1.0 if is_y else 1.0) * side
    swing.rotation_euler = (0.0, 0.0, math.radians(sign * angle))
