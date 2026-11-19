"""Perch post (M21c, D-3126): a turned timber post on a square footing with a T-bar on top. The bar's top face is
exactly PERCH_Z = 40 units up through the tile centre (the object's height, so the sim's perch z, D-3109), and it
runs through the centre in every rotation, so a bird that lands at the centre stands on the bar in every view."""
from models.blender_helpers import box, material, model_root

PERCH_Z = 40.0
BAR = 3.0
WOOD = (0.5, 0.33, 0.18)
WOOD_DARK = (0.3, 0.19, 0.1)
FOOT = (0.36, 0.36, 0.34)


def build():
    wood, dark, foot = material("pp_wood", WOOD), material("pp_dark", WOOD_DARK), material("pp_foot", FOOT)
    root = model_root()
    box("footing", (8.0, 8.0, 2.0), (0, 0, 1.0), foot, root)
    box("post", (3.4, 3.4, PERCH_Z - BAR), (0, 0, (PERCH_Z - BAR) / 2), dark, root)
    box("collar", (4.4, 4.4, 1.6), (0, 0, PERCH_Z - BAR - 0.8), dark, root)
    box("bar", (16.0, 2.6, BAR), (0, 0, PERCH_Z - BAR / 2), wood, root)
    for sx in (-1, 1):
        box(f"cap_{sx}", (1.4, 3.0, BAR + 0.8), (sx * 8.0, 0, PERCH_Z - BAR / 2 - 0.4), dark, root)


def pose(objs, animation, frame, frames):
    """One static frame."""
