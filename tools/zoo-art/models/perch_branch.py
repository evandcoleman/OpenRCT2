"""Perch branch (M21c, D-3126): a natural branch laid across two forked uprights, with a few leafy twigs at its ends.
The branch's top is exactly PERCH_Z = 24 units up through the tile centre (the object's height, so the sim's perch z,
D-3109); nothing near the centre stands higher, so a bird landing there stands on the bark in every rotation."""
from models.blender_helpers import box, ellipsoid, empty, material, model_root

PERCH_Z = 24.0
THICK = 2.6
BARK = (0.62, 0.5, 0.36)  # weathered, pale on top: the perch reads against the dark uprights
BARK_DARK = (0.22, 0.14, 0.08)
LEAF = (0.22, 0.48, 0.16)
LEAF_DARK = (0.12, 0.3, 0.1)


def build():
    bark, dark = material("pb_bark", BARK), material("pb_dark", BARK_DARK)
    leaf, leaf_dark = material("pb_leaf", LEAF), material("pb_leaf_dark", LEAF_DARK)
    root = model_root()
    box("branch", (24.0, 2.6, THICK), (0, 0, PERCH_Z - THICK / 2), bark, root)
    box("knot", (2.4, 2.8, 1.0), (-4.0, 0, PERCH_Z - THICK - 0.3), dark, root)
    for sx in (-1, 1):
        fork = empty(f"fork_{sx}", (sx * 9.0, 0, 0), root)
        fork.rotation_euler = (0.0, sx * 0.12, 0.0)  # the uprights lean out a little
        box(f"upright_{sx}", (2.6, 2.6, PERCH_Z - THICK), (0, 0, (PERCH_Z - THICK) / 2), dark, fork)
        box(f"prong_{sx}", (1.4, 1.4, 4.0), (sx * 1.6, 0, PERCH_Z - THICK + 0.2), dark, fork)
        box(f"twig_{sx}", (5.0, 1.2, 1.2), (sx * 13.5, 0, PERCH_Z + 1.2), bark, root)
        ellipsoid(f"leaves_{sx}", (4.4, 3.6, 3.0), (sx * 15.0, 0.8 * sx, PERCH_Z + 3.0), leaf, root, segments=8, rings=5)
        ellipsoid(f"leaves_dark_{sx}", (2.4, 2.4, 1.8), (sx * 13.0, -1.2 * sx, PERCH_Z + 1.8), leaf_dark, root,
                  segments=8, rings=5)
        box(f"root_{sx}", (4.0, 3.2, 1.2), (sx * 9.0, 0, 0.6), dark, root)


def pose(objs, animation, frame, frames):
    """One static frame."""
