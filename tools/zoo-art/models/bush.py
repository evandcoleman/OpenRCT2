"""Bush (M14 final, D-2414): a dense, rounded shrub about 22 units across and 15 tall. Seven leaf clumps (a dark core,
mid clumps around it and two light clumps on top catching the sun) carry four small red berry clusters, so the bush
reads as a shrub standing on the grass rather than a patch of it. Clumps are point-symmetric about the tile centre and
rest on the ground at their bottom poles. Quantised to the cool dark green, bright green and red ramps
(`rampAllowlist`), none of which the terrain grass uses."""
from models.blender_helpers import box, ellipsoid, material, model_root

LEAF_DARK = (0.04, 0.16, 0.08)
LEAF = (0.1, 0.32, 0.12)
LEAF_LIGHT = (0.3, 0.6, 0.18)
BERRY = (0.8, 0.08, 0.05)
# (x, y, z centre, radius xy, radius z, material key); each off-centre clump has a mirror image through the centre
CORE = (0.0, 0.0, 7.0, 8.0, 7.0, "dark")
CLUMPS = ((-6.5, 3.0, 5.0, 5.5, 5.0, "mid"), (3.0, 6.5, 5.0, 5.5, 5.0, "mid"), (-2.5, -2.0, 11.0, 4.5, 4.0, "light"))
BERRIES = ((-5.0, -5.5, 8.0), (6.5, -2.0, 6.5))


def build():
    mats = {"dark": material("bu_dark", LEAF_DARK), "mid": material("bu_mid", LEAF),
            "light": material("bu_light", LEAF_LIGHT)}
    berry = material("bu_berry", BERRY)
    root = model_root()
    x, y, z, r, rz, key = CORE
    ellipsoid("clump_core", (r, r, rz), (x, y, z), mats[key], root, segments=9, rings=6)
    for i, (x, y, z, r, rz, key) in enumerate(CLUMPS):
        for sign in (1, -1):
            ellipsoid(f"clump_{i}_{'ab'[sign < 0]}", (r, r, rz), (sign * x, sign * y, z), mats[key], root,
                      segments=8, rings=5)
    for i, (x, y, z) in enumerate(BERRIES):
        for sign in (1, -1):
            box(f"berry_{i}_{'ab'[sign < 0]}", (2.2, 2.2, 2.2), (sign * x, sign * y, z), berry, root)


def pose(objs, animation, frame, frames):
    """Static."""
