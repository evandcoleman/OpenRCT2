"""Tall grass (M14 final, D-2414): a savanna tussock of 16 straw-coloured blades 16-26 units high, fanning out from a
tight base, with pale seed heads on the tallest six. Straw and gold against the green terrain, so the clump reads at
1x where the M10 model's green blades vanished into the grass. Each blade is a tilted box pivoting at its base;
positions are point-symmetric about the tile centre. Quantised to the olive and ochre ramps (`rampAllowlist`)."""
import math

from models.blender_helpers import box, empty, material, model_root

TONES = ((0.92, 0.84, 0.48), (0.5, 0.36, 0.1), (0.72, 0.62, 0.28))  # pale straw, dark ochre, gold
SEED = (0.95, 0.9, 0.66)
# (x, y, height, lean degrees away from the centre, seed head); the second half mirrors the first through the centre
BLADES = ((-2.5, -1.0, 24.0, 14.0, True), (-0.5, 2.5, 19.0, 8.0, False), (2.0, -1.5, 26.0, 10.0, True),
          (-4.0, 1.5, 16.0, 22.0, False), (0.5, -3.5, 22.0, 16.0, True), (3.5, 1.0, 17.0, 20.0, False),
          (-1.5, -3.0, 20.0, 26.0, False), (1.0, 3.5, 18.0, 28.0, False))


def build():
    mats = [material(f"tg_{i}", c) for i, c in enumerate(TONES)]
    seed = material("tg_seed", SEED)
    root = model_root()
    mirrored = tuple((-x, -y, h, lean, s) for x, y, h, lean, s in BLADES)
    for i, (x, y, h, lean, has_seed) in enumerate(BLADES + mirrored):
        pivot = empty(f"blade_{i}_pivot", (x, y, 0), root)
        pivot.rotation_euler = (0.0, 0.0, math.atan2(y, x))  # +x of the pivot points away from the centre
        tilt = empty(f"blade_{i}_tilt", (0, 0, 0), pivot)
        tilt.rotation_euler = (0.0, math.radians(lean), 0.0)
        box(f"blade_{i}", (1.6, 1.4, h), (0, 0, h / 2), mats[i % 3], tilt)
        if has_seed:
            box(f"seed_{i}", (2.2, 2.0, 4.5), (0, 0, h + 1.5), seed, tilt)


def pose(objs, animation, frame, frames):
    """Static."""
