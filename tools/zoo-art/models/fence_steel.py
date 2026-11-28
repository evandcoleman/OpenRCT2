"""Steel barrier fence: two posts + three rails + closely spaced vertical bars per tile edge, 32 units tall
(wall height 4; the strong barrier for larger animals). Rails and bars are a primary recolour mask, the paint
(M10, D-2009); the posts stay baked dark steel. Same variants and anchors as fence_wood (M25b: four sloped ones)."""
from models.blender_helpers import box, empty, material, model_root
from models.wall_helpers import build_variants, pose  # noqa: F401  (pose is the model's entry point)

STEEL = (0.45, 0.5, 0.56)
STEEL_DARK = (0.26, 0.29, 0.34)
POST_H = 32.0
RAIL_TOPS = (30.0, 17.0, 6.0)
BAR_STEP = 4.0


def _c(v):
    return v - 16.0


def _panel(name, root, along_x, post, rail):
    parent = empty(name, (0, 0, 0), root)

    def place(label, size_a, size_c, size_z, a, z):
        size = (size_a, size_c, size_z) if along_x else (size_c, size_a, size_z)
        loc = (_c(a), _c(1.0), z) if along_x else (_c(1.0), _c(a), z)
        box(f"{name}_{label}", size, loc, rail, parent)

    for a0 in (0.0, 30.0):
        size = (2.0, 2.0, POST_H)
        a = a0 + 1.0
        loc = (_c(a), _c(1.0), POST_H / 2) if along_x else (_c(1.0), _c(a), POST_H / 2)
        box(f"{name}_post_{int(a0)}", size, loc, post, parent)
    for top in RAIL_TOPS:
        place(f"rail_{int(top)}", 28.0, 1.4, 3.0, 16.0, top - 1.5)
    a = 4.0
    while a <= 28.0:
        place(f"bar_{int(a)}", 1.0, 1.0, RAIL_TOPS[0] - 3.0, a, 1.5 + (RAIL_TOPS[0] - 3.0) / 2)
        a += BAR_STEP
    return parent


def build():
    post, rail = material("fs_post", STEEL_DARK), material("fs_rail", STEEL, remap="primary")
    root = model_root()
    build_variants("fence_steel", root, lambda name, root, along_x: _panel(name, root, along_x, post, rail))
