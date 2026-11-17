"""Placeholder rock: a faceted boulder on the tile centre with a smaller stone either side (point-symmetric about the
tile centre), cool grey with a lighter top. About 24 units across, 12 tall. Bottom poles rest on the ground."""
from models.blender_helpers import ellipsoid, material, model_root

GREY = (0.5, 0.5, 0.52)
GREY_LIGHT = (0.64, 0.64, 0.66)
GREY_DARK = (0.36, 0.36, 0.4)


def build():
    grey, light, dark = material("rk_grey", GREY), material("rk_light", GREY_LIGHT), material("rk_dark", GREY_DARK)
    root = model_root()
    ellipsoid("boulder", (7.5, 6.0, 5.5), (0, 0, 5.5), grey, root, segments=7, rings=4)
    ellipsoid("boulder_top", (4.2, 3.6, 2.2), (-0.5, 0, 10.4), light, root, segments=6, rings=3)
    ellipsoid("stone_a", (3.6, 3.0, 2.6), (8.0, 4.5, 2.6), dark, root, segments=6, rings=4)
    ellipsoid("stone_b", (3.6, 3.0, 2.6), (-8.0, -4.5, 2.6), dark, root, segments=6, rings=4)


def pose(objs, animation, frame, frames):
    """Static."""
