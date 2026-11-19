"""Shade rock (M21b, D-3119): a slab of cool slate laid across two upright stones, a ledge with a dark hollow under it
where a penguin can stand out of the sun. About 26 units across and 14 tall; the slab overhangs on the open side. Cool
blue-grey, so it is not the warm sandstone boulder (`rock`), with a near-black hollow, mid flanks and a pale weathered
top. Faces -x (the open side). Bottom poles rest on the ground."""
from models.blender_helpers import box, ellipsoid, material, model_root

SLATE_DARK = (0.05, 0.06, 0.08)
SLATE = (0.3, 0.34, 0.4)
SLATE_LIGHT = (0.66, 0.7, 0.76)


def build():
    dark, mid, light = material("sr_dark", SLATE_DARK), material("sr_slate", SLATE), material("sr_light", SLATE_LIGHT)
    root = model_root()
    for sy in (-1, 1):
        ellipsoid(f"upright_{sy}", (5.0, 3.0, 5.0), (0.0, sy * 7.0, 5.0), mid, root, segments=6, rings=4)
    box("hollow", (7.0, 9.0, 7.0), (0.0, 0, 3.5), dark, root)  # the shadow under the slab
    ellipsoid("slab", (10.5, 11.5, 2.6), (-1.5, 0, 11.0), mid, root, segments=7, rings=3)
    ellipsoid("slab_top", (8.0, 9.0, 1.4), (-1.0, 0, 12.6), light, root, segments=7, rings=3)


def pose(objs, animation, frame, frames):
    """Static."""
