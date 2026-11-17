"""Placeholder bush: three overlapping low-poly leaf blobs (large centre, two smaller) in greens, about 20 units across
and 14 tall. Each blob rests on the ground at its bottom pole; the cluster is point-symmetric about the tile centre."""
from models.blender_helpers import ellipsoid, material, model_root

GREEN = (0.24, 0.46, 0.18)
GREEN_LIGHT = (0.34, 0.58, 0.22)
GREEN_DARK = (0.16, 0.34, 0.14)


def build():
    mid, light, dark = material("bu_mid", GREEN), material("bu_light", GREEN_LIGHT), material("bu_dark", GREEN_DARK)
    root = model_root()
    ellipsoid("blob_c", (7.0, 7.0, 6.0), (0, 0, 6.0), mid, root, segments=8, rings=5)
    ellipsoid("blob_a", (5.0, 5.0, 4.5), (-6.5, 3.5, 4.5), light, root, segments=7, rings=4)
    ellipsoid("blob_b", (5.0, 5.0, 4.5), (6.5, -3.5, 4.5), dark, root, segments=7, rings=4)


def pose(objs, animation, frame, frames):
    """Static."""
