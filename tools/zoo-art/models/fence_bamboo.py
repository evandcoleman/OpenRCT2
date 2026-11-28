"""Bamboo fence (M10, D-2009): a row of upright bamboo poles in two baked tones and staggered heights, held by two
lashing bands per tile edge. The lashing is a primary recolour mask (default dark brown); the poles stay baked.
Authored 24 units tall and scaled to 0.6 in z by its spec, like fence_wood. Same variants and anchors (M25b: four sloped ones, wall_helpers)."""
from models.blender_helpers import material, model_root
from models.wall_helpers import build_variants, edge_box, panel, pose  # noqa: F401  (pose is the model's entry point)

POLE = (0.82, 0.76, 0.3)
POLE_DARK = (0.62, 0.58, 0.16)
LASHING = (0.5, 0.36, 0.2)
POLE_SIZE, POLE_STEP = 1.8, 2.4
POLE_HEIGHTS = (24.0, 22.0, 23.0)
LASHING_BOTTOMS = (17.0, 6.0)
LASHING_DEPTH, LASHING_H = 2.6, 2.4  # proud of the poles, so the band shows in front of them


def build():
    pole, pole_dark = material("fb_pole", POLE), material("fb_pole_dark", POLE_DARK)
    lashing = material("fb_lashing", LASHING, remap="primary")
    root = model_root()

    def make_panel(name, root, along_x):
        parent = panel(name, root)
        count = int((32.0 - POLE_SIZE) // POLE_STEP) + 1
        start = (32.0 - (count - 1) * POLE_STEP) / 2
        for i in range(count):
            a = start + i * POLE_STEP
            mat = pole if i % 2 == 0 else pole_dark
            edge_box(f"{name}_pole_{i}", parent, along_x, a, POLE_SIZE, POLE_SIZE, POLE_HEIGHTS[i % 3], 0.0, mat)
        for z0 in LASHING_BOTTOMS:
            edge_box(f"{name}_lashing_{int(z0)}", parent, along_x, 16.0, 30.0, LASHING_DEPTH, LASHING_H, z0, lashing)
        return parent

    build_variants("fence_bamboo", root, make_panel)
