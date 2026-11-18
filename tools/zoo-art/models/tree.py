"""Tree (M14 final, D-2414): a savanna acacia, 36 units tall. A dark trunk splits at 13 units into two limbs that
lean out to carry a wide, flat-topped umbrella canopy (32 across, 7 deep) with a dark underside and a sunlit top, so
the tree reads by its silhouette, not by stacked blobs. The trunk is centred on the tile centre and is the only ground
contact. Quantised to the brown, green and cool dark green ramps (`rampAllowlist`)."""
import math

from models.blender_helpers import cylinder, ellipsoid, empty, material, model_root

BARK = (0.28, 0.18, 0.1)
LEAF_SHADE = (0.05, 0.16, 0.07)
LEAF = (0.16, 0.36, 0.12)
LEAF_SUN = (0.36, 0.56, 0.18)
TRUNK_H = 14.0
FORK_Z = 13.0
LIMB_LEN = 15.0
LIMB_LEAN = 28.0  # degrees from vertical, the two limbs leaning apart along the tile diagonal
CANOPY_Z = 28.5


def build():
    bark = material("tr_bark", BARK)
    shade, leaf, sun = material("tr_shade", LEAF_SHADE), material("tr_leaf", LEAF), material("tr_sun", LEAF_SUN)
    root = model_root()
    cylinder("trunk", 2.4, TRUNK_H, (0, 0, TRUNK_H / 2), bark, root, vertices=8)
    for i, sign in enumerate((1, -1)):
        limb = empty(f"limb_{i}", (0, 0, FORK_Z), root)
        limb.rotation_euler = (0.0, 0.0, math.radians(45.0 + (0 if sign > 0 else 180.0)))
        tilt = empty(f"limb_{i}_tilt", (0, 0, 0), limb)
        tilt.rotation_euler = (0.0, math.radians(LIMB_LEAN), 0.0)
        cylinder(f"limb_{i}_mesh", 1.5, LIMB_LEN, (0, 0, LIMB_LEN / 2), bark, tilt, vertices=6)
    # umbrella: a dark flat underside, the main canopy, and sunlit clumps on top
    ellipsoid("canopy_under", (15.0, 15.0, 2.2), (0, 0, CANOPY_Z - 2.6), shade, root, segments=12, rings=5)
    ellipsoid("canopy", (16.0, 15.0, 3.6), (0, 0, CANOPY_Z), leaf, root, segments=12, rings=6)
    for i, (x, y) in enumerate(((-5.0, 4.0), (5.0, -4.0), (4.0, 6.0), (-4.0, -6.0))):
        ellipsoid(f"canopy_sun_{i}", (6.0, 6.0, 2.6), (x, y, CANOPY_Z + 2.2), sun, root, segments=9, rings=5)


def pose(objs, animation, frame, frames):
    """Static."""
