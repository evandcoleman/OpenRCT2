"""Placeholder wooden water trough: 20 x 10 x 8 units, long axis along x, centred on the tile centre.
Dark wood floor and rim, blue water surface 1.5 units below the rim. Direction d yaws it in 90 degree steps."""
from models.blender_helpers import box, empty, material, model_root

WOOD_DARK = (0.34, 0.22, 0.11)
WATER = (0.2, 0.5, 0.85)
LENGTH, WIDTH, HEIGHT, WALL, FLOOR = 20.0, 10.0, 8.0, 1.5, 2.0


def build():
    wood, water = material("tr_wood", WOOD_DARK), material("tr_water", WATER)
    root = model_root()
    box("floor", (LENGTH, WIDTH, FLOOR), (0, 0, FLOOR / 2), wood, root)
    for sign in (-1, 1):
        box(f"side_{sign}", (LENGTH, WALL, HEIGHT), (0, sign * (WIDTH - WALL) / 2, HEIGHT / 2), wood, root)
        inner = WIDTH - 2 * WALL
        box(f"end_{sign}", (WALL, inner, HEIGHT), (sign * (LENGTH - WALL) / 2, 0, HEIGHT / 2), wood, root)
    surface = HEIGHT - 1.5
    box("water", (LENGTH - 2 * WALL, WIDTH - 2 * WALL, surface - FLOOR), (0, 0, (surface + FLOOR) / 2), water, root)


def pose(objs, animation, frame, frames):
    """Static."""
