"""Rock (M14 final, D-2415): a weathered sandstone boulder about 24 units across and 13 tall, with a smaller stone either
side (point-symmetric about the tile centre). Faceted (few segments) so its planes catch light at 1x: a dark shadowed
skirt where it meets the ground, warm grey flanks and a sun-bleached cap. Warm grey to match the stone wall
(`rampAllowlist`), where the M10 rock's cool grey sat on the teal ramp. Bottom poles rest on the ground."""
from models.blender_helpers import ellipsoid, material, model_root

STONE_DARK = (0.2, 0.17, 0.13)
STONE = (0.46, 0.4, 0.31)
STONE_LIGHT = (0.78, 0.72, 0.6)
# (x, y, z centre, radii, material key); each side stone has a mirror image through the centre
SIDE_STONES = (((8.0, 4.5, 2.4), (3.8, 3.2, 2.4), "mid"), ((8.4, 4.2, 4.0), (2.4, 2.0, 1.2), "light"))


def build():
    mats = {"dark": material("rk_dark", STONE_DARK), "mid": material("rk_stone", STONE),
            "light": material("rk_light", STONE_LIGHT)}
    root = model_root()
    ellipsoid("skirt", (8.2, 6.8, 2.0), (0, 0, 2.0), mats["dark"], root, segments=7, rings=3)
    ellipsoid("boulder", (7.5, 6.2, 5.6), (0, 0, 6.0), mats["mid"], root, segments=6, rings=4)
    ellipsoid("cap", (5.4, 4.6, 2.6), (-0.6, 0.4, 10.4), mats["light"], root, segments=6, rings=3)
    for i, ((x, y, z), radii, key) in enumerate(SIDE_STONES):
        for sign in (1, -1):
            ellipsoid(f"stone_{i}_{'ab'[sign < 0]}", radii, (sign * x, sign * y, z), mats[key], root,
                      segments=6, rings=3)


def pose(objs, animation, frame, frames):
    """Static."""
