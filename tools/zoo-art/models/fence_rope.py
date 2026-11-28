"""Rope fence (M10, D-2009): low dark wooden posts with two ropes per tile edge. The ropes are a primary recolour
mask (default light brown, hemp); the posts stay baked. Authored 24 units tall and scaled to 0.45 in z by its spec,
so it reads as a low barrier. Same variants and anchors as fence_wood (M25b: four sloped ones)."""
from models.blender_helpers import material, model_root
from models.wall_helpers import build_variants, edge_box, panel, pose  # noqa: F401  (pose is the model's entry point)

POST = (0.4, 0.27, 0.14)
ROPE = (0.78, 0.66, 0.44)
POST_H = 24.0
POST_SIZE = 2.6
ROPE_TOPS = (22.0, 12.0)
ROPE_DEPTH, ROPE_H = 1.6, 3.2  # thick enough to stay a solid line after the 0.45 z scale


def build():
    post, rope = material("fr_post", POST), material("fr_rope", ROPE, remap="primary")
    root = model_root()

    def make_panel(name, root, along_x):
        parent = panel(name, root)
        for a0 in (0.0, 32.0 - POST_SIZE):
            edge_box(f"{name}_post_{int(a0)}", parent, along_x, a0 + POST_SIZE / 2, POST_SIZE, POST_SIZE, POST_H, 0.0, post)
        for top in ROPE_TOPS:
            edge_box(f"{name}_rope_{int(top)}", parent, along_x, 16.0, 32.0 - 2 * POST_SIZE, ROPE_DEPTH, ROPE_H,
                     top - ROPE_H, rope)
        return parent

    build_variants("fence_rope", root, make_panel)
