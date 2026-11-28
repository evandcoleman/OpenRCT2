"""Dry-stone wall (M10, D-2009): three courses of offset blocks in two baked greys under a darker capstone course,
the full tile edge long. No recolour mask: stone keeps its colour. Authored 24 units tall and scaled to 0.6 in z by
its spec, like fence_wood. Same variants and anchors as fence_wood (M25b: four sloped ones). M14 (D-2413): quantised to the warm grey ramp
only (`rampAllowlist`), with a darker cap and dark block and more exposure, so the shaded face keeps its courses in
warm stone instead of snapping to the palette's olive greens."""
from models.blender_helpers import material, model_root
from models.wall_helpers import build_variants, edge_box, panel, pose  # noqa: F401  (pose is the model's entry point)

STONE_LIGHT = (0.84, 0.72, 0.52)
STONE_DARK = (0.6, 0.48, 0.33)
CAP = (0.42, 0.35, 0.26)
DEPTH, CAP_DEPTH = 2.0, 2.4
# (z bottom, z top, block lengths along the edge): each course offset by half a block from the one below
COURSES = ((0.0, 7.0, (8.0, 8.0, 8.0, 8.0)),
           (7.0, 14.0, (4.0, 8.0, 8.0, 8.0, 4.0)),
           (14.0, 20.5, (8.0, 8.0, 8.0, 8.0)))
CAP_Z, CAP_H, CAP_BLOCK = 20.5, 3.5, 16.0


def build():
    light, dark, cap = material("fst_light", STONE_LIGHT), material("fst_dark", STONE_DARK), material("fst_cap", CAP)
    root = model_root()

    def make_panel(name, root, along_x):
        parent = panel(name, root)
        for ci, (z0, z1, blocks) in enumerate(COURSES):
            a = 0.0
            for bi, length in enumerate(blocks):
                mat = light if (bi + ci) % 2 == 0 else dark
                edge_box(f"{name}_block_{ci}_{bi}", parent, along_x, a + length / 2, length, DEPTH, z1 - z0, z0, mat)
                a += length
        for bi in range(2):
            edge_box(f"{name}_cap_{bi}", parent, along_x, CAP_BLOCK * (bi + 0.5), CAP_BLOCK, CAP_DEPTH, CAP_H, CAP_Z, cap)
        return parent

    build_variants("fence_stone", root, make_panel)
