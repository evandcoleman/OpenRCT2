"""Test fixture (M10, D-2012): a 16-unit cube on the tile centre whose upper half (z 8..16) is a primary-remap
material and lower half a plain grey, so `ZooSpriteRemap` can check the recolour mask against where each half
projects."""
from models.blender_helpers import box, material, model_root


def build():
    root = model_root()
    box("lower", (16.0, 16.0, 8.0), (0, 0, 4.0), material("rc_plain", (0.45, 0.45, 0.45)), root)
    box("upper", (16.0, 16.0, 8.0), (0, 0, 12.0), material("rc_primary", (0.6, 0.6, 0.6), remap="primary"), root)


def pose(objs, animation, frame, frames):
    """Static."""
