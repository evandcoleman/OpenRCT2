"""Placeholder hollow log lying on the ground: 22 units long (along x), 7 across, centred on the tile centre.
A dark inner cylinder 0.2 units longer than the shell shows as the hollow at both ends."""
import math

from models.blender_helpers import cylinder, material, model_root

BARK = (0.45, 0.3, 0.16)
HOLLOW = (0.12, 0.07, 0.03)
LENGTH, RADIUS, INNER_RADIUS = 22.0, 3.5, 2.3


def _along_x(obj):
    obj.rotation_euler = (0.0, math.radians(90.0), 0.0)
    return obj


def build():
    bark, hollow = material("log_bark", BARK), material("log_hollow", HOLLOW)
    root = model_root()
    _along_x(cylinder("shell", RADIUS, LENGTH, (0, 0, RADIUS), bark, root, vertices=12))
    _along_x(cylinder("hollow", INNER_RADIUS, LENGTH + 0.2, (0, 0, RADIUS), hollow, root, vertices=12))


def pose(objs, animation, frame, frames):
    """Static."""
