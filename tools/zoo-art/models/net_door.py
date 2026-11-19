"""Aviary door (M21c, D-3125): the netting's posts, top cable and canopy, a steel door frame and lintel at guest
height, the net carried on above the lintel to the top, and a hinged leaf (a steel-framed net panel) that swings.

Door walls use 36 images (Paint.Wall.cpp PaintWallDoor, DirectionToDoorImageOffset), as the wooden gate does
(models.fence_gate): offset o is a pair, image o = posts + leaf (the low box) and image o+1 = posts + lintel + the net
above it (the high box); offsets 4k (x edge) and 4k+2 (y edge) for k = 1..4 are the swing steps 15/30/60/90 degrees to
side A and k = 5..8 the same to side B. Variant names are `<offset>_leaf` / `<offset>_lintel`; `pose` parses them."""
import math
import re

from models import net_parts as npt
from models.blender_helpers import box, empty, material, model_root
from models.fence_gate import swing_for_offset
from models.wall_helpers import edge_box

FRAME = (0.32, 0.35, 0.38)
LINTEL_BOTTOM = 30.0  # the doorway is 30 units high: a guest is about 28
LINTEL_H = 3.0
LEAF_LEN, LEAF_BOTTOM, LEAF_TOP = 26.0, 1.0, 29.0
LEAF_START = 3.0
PIVOT_LOCAL = 1.0
TUBE = 1.6


def _c(v):
    return v - 16.0


def _upper(name, root, along_x, mats):
    parent = empty(name, (0, 0, 0), root)
    npt.posts(name, parent, along_x, mats["post"])
    edge_box(f"{name}_lintel", parent, along_x, 16.0, 28.0, 1.8, LINTEL_H, LINTEL_BOTTOM, mats["frame"])
    npt.mesh(name, parent, along_x, mats["net"], 3.0, 29.0, LINTEL_BOTTOM + LINTEL_H + 2.0, npt.NET_TOP - npt.CABLE_H)
    npt.top(name, parent, along_x, mats["net"], mats["cable"])
    return parent


def _leaf(name, root, along_x, mats):
    """Posts plus the leaf, modelled along +x of a hinge empty at the hinge post (yawed for y edges)."""
    parent = empty(name, (0, 0, 0), root)
    npt.posts(name, parent, along_x, mats["post"])
    hinge_a = _c(LEAF_START - 0.5)
    hinge = empty(f"{name}_hinge", (hinge_a, _c(PIVOT_LOCAL), 0) if along_x else (_c(PIVOT_LOCAL), hinge_a, 0), parent)
    if not along_x:
        hinge.rotation_euler = (0.0, 0.0, math.radians(90.0))
    swing = empty(f"{name}_swing", (0, 0, 0), hinge)
    frame = mats["frame"]
    for label, z in (("top", LEAF_TOP - TUBE / 2), ("bottom", LEAF_BOTTOM + TUBE / 2)):
        box(f"{name}_rail_{label}", (LEAF_LEN, 1.2, TUBE), (LEAF_LEN / 2, 0, z), frame, swing)
    for label, u in (("hinge", TUBE / 2), ("latch", LEAF_LEN - TUBE / 2)):
        box(f"{name}_stile_{label}", (TUBE, 1.2, LEAF_TOP - LEAF_BOTTOM), (u, 0, (LEAF_TOP + LEAF_BOTTOM) / 2), frame, swing)
    u = TUBE + npt.MESH - 1.0
    i = 0
    while u < LEAF_LEN - TUBE:
        box(f"{name}_mv{i}", (npt.STRAND, 0.6, LEAF_TOP - LEAF_BOTTOM - 2 * TUBE), (u, 0, (LEAF_TOP + LEAF_BOTTOM) / 2), mats["net"], swing)
        u += npt.MESH
        i += 1
    z = LEAF_BOTTOM + TUBE + npt.MESH - 1.0
    i = 0
    while z < LEAF_TOP - TUBE:
        box(f"{name}_mh{i}", (LEAF_LEN - 2 * TUBE, 0.6, npt.STRAND), (LEAF_LEN / 2, 0, z), mats["net"], swing)
        z += npt.MESH
        i += 1
    return parent


def build():
    mats = {"net": material("nd_net", npt.NET), "post": material("nd_post", npt.POST),
            "cable": material("nd_cable", npt.CABLE), "frame": material("nd_frame", FRAME)}
    root = model_root()
    for axis, along_x in (("x", True), ("y", False)):
        _upper(f"upper_{axis}", root, along_x, mats)
        _leaf(f"leaf_{axis}", root, along_x, mats)


def pose(objs, animation, frame, frames):
    match = re.fullmatch(r"(\d+)_(leaf|lintel)", animation)
    if not match:
        raise KeyError(animation)
    offset, part = int(match.group(1)), match.group(2)
    is_y, angle, side = swing_for_offset(offset)
    axis = "y" if is_y else "x"
    shown = f"leaf_{axis}" if part == "leaf" else f"upper_{axis}"
    for name in ("upper_x", "upper_y", "leaf_x", "leaf_y"):
        visible = name == shown
        for obj in [objs[name], *objs[name].children_recursive]:
            obj.hide_render = not visible
    sign = (-1.0 if is_y else 1.0) * side
    objs[f"leaf_{axis}_swing"].rotation_euler = (0.0, 0.0, math.radians(sign * angle))
