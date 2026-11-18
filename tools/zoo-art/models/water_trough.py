"""Water trough (M14 final, D-2415): a wooden trough 20 x 10 x 8 units, long axis along x, centred on the tile centre.
Brown plank walls with a pale top rail and a dark plank seam, two iron hoops round the body, and blue water 1.5 units
below the rim with a light glint, so it reads as a trough of water at 1x. The water is held to the blue ramp
(`rampAllowlist`); the M10 water quantised to lavender. Direction d yaws it in 90 degree steps."""
from models.blender_helpers import box, material, model_root

WOOD = (0.4, 0.25, 0.12)
WOOD_RAIL = (0.7, 0.5, 0.28)
SEAM = (0.14, 0.08, 0.04)
IRON = (0.16, 0.17, 0.18)
WATER = (0.0, 0.16, 0.95)
GLINT = (0.3, 0.75, 1.0)
LENGTH, WIDTH, HEIGHT, WALL, FLOOR = 20.0, 10.0, 8.0, 1.5, 2.0
RAIL, SEAM_Z, HOOP_XS = 0.8, 4.0, (-6.0, 6.0)


def build():
    wood, rail, seam = material("tr_wood", WOOD), material("tr_rail", WOOD_RAIL), material("tr_seam", SEAM)
    iron, water, glint = material("tr_iron", IRON), material("tr_water", WATER), material("tr_glint", GLINT)
    root = model_root()
    body = HEIGHT - RAIL
    box("floor", (LENGTH, WIDTH, FLOOR), (0, 0, FLOOR / 2), wood, root)
    inner = WIDTH - 2 * WALL
    for sign in (-1, 1):
        side_y = sign * (WIDTH - WALL) / 2
        box(f"side_{sign}", (LENGTH, WALL, body), (0, side_y, body / 2), wood, root)
        box(f"side_rail_{sign}", (LENGTH, WALL, RAIL), (0, side_y, body + RAIL / 2), rail, root)
        box(f"side_seam_{sign}", (LENGTH + 0.1, WALL + 0.1, 0.5), (0, side_y, SEAM_Z), seam, root)
        end_x = sign * (LENGTH - WALL) / 2
        box(f"end_{sign}", (WALL, inner, body), (end_x, 0, body / 2), wood, root)
        box(f"end_rail_{sign}", (WALL, inner, RAIL), (end_x, 0, body + RAIL / 2), rail, root)
        box(f"end_seam_{sign}", (WALL + 0.1, inner, 0.5), (end_x, 0, SEAM_Z), seam, root)
    for i, x in enumerate(HOOP_XS):
        box(f"hoop_{i}", (0.9, WIDTH + 0.2, body), (x, 0, body / 2), iron, root)
    surface = HEIGHT - 1.5
    box("water", (LENGTH - 2 * WALL, inner, surface - FLOOR), (0, 0, (surface + FLOOR) / 2), water, root)
    box("glint", (5.0, 1.4, 0.1), (-2.0, -1.0, surface + 0.05), glint, root)


def pose(objs, animation, frame, frames):
    """Static."""
