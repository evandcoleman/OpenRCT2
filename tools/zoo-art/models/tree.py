"""Placeholder low-poly tree: brown octagonal trunk and three stacked green canopy blobs, 36 units tall, 22 across.
The trunk is centred on the tile centre and is the only ground contact."""
from models.blender_helpers import cylinder, ellipsoid, material, model_root

BARK = (0.38, 0.25, 0.13)
LEAF = (0.2, 0.42, 0.16)
LEAF_LIGHT = (0.3, 0.54, 0.2)
TRUNK_H = 16.0


def build():
    bark, leaf, light = material("tr_bark", BARK), material("tr_leaf", LEAF), material("tr_light", LEAF_LIGHT)
    root = model_root()
    cylinder("trunk", 2.6, TRUNK_H, (0, 0, TRUNK_H / 2), bark, root, vertices=8)
    ellipsoid("canopy_low", (11.0, 11.0, 6.5), (0, 0, 18.0), leaf, root, segments=9, rings=5)
    ellipsoid("canopy_mid", (8.5, 8.5, 6.0), (0, 0, 25.0), light, root, segments=9, rings=5)
    ellipsoid("canopy_top", (5.5, 5.5, 5.0), (0, 0, 31.0), leaf, root, segments=8, rings=5)


def pose(objs, animation, frame, frames):
    """Static."""
