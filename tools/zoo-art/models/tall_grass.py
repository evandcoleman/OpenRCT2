"""Placeholder tall grass clump: 12 thin blades 12-20 units high leaning outward from the tile centre. Each blade is a
tilted box pivoting at its base; positions are point-symmetric about the tile centre."""
import math

from models.blender_helpers import box, empty, material, model_root

TONES = ((0.5, 0.62, 0.2), (0.4, 0.55, 0.18), (0.6, 0.68, 0.26))
# (x, y, height, lean degrees away from the centre); the second half mirrors the first about the centre.
BLADES = ((-4.0, -2.0, 18.0, 12.0), (-1.0, 3.5, 14.0, 6.0), (2.5, -1.5, 20.0, 8.0),
          (-6.5, 2.0, 13.0, 16.0), (0.0, -4.5, 16.0, 10.0), (4.5, 1.0, 12.0, 14.0))


def build():
    mats = [material(f"tg_{i}", c) for i, c in enumerate(TONES)]
    root = model_root()
    for i, (x, y, h, lean) in enumerate(BLADES + tuple((-bx, -by, bh, bl) for bx, by, bh, bl in BLADES)):
        pivot = empty(f"blade_{i}_pivot", (x, y, 0), root)
        pivot.rotation_euler = (0.0, 0.0, math.atan2(y, x))  # +x of the pivot points away from the centre
        tilt = empty(f"blade_{i}_tilt", (0, 0, 0), pivot)
        tilt.rotation_euler = (0.0, math.radians(lean), 0.0)
        box(f"blade_{i}", (1.4, 1.2, h), (0, 0, h / 2), mats[i % 3], tilt)


def pose(objs, animation, frame, frames):
    """Static."""
