"""Write the M24a placeholder building of the aquarium ride (D-3402) until M24c's exterior art replaces it.

M24a is the simulation and content slice of the aquarium milestone, so its art is a stand-in, made the way M21a's and
M23a's were (D-3107, D-3324): a flat shape with a magenta corner mark, flagged `"placeholderArt": true` in its JSON and
kept outside the Blender pipeline. M24b's window icons (the `aquarium_icons` asset) replaced the four tank species'
placeholder icons, so this script no longer writes the species objects; it keeps the aquarium's tank icons (its
`images/icon_*` tail) when it rewrites the building. M24c replaces the building itself. Idempotent.

    python3 -I tools/zoo-art/make_m24_placeholders.py [data/zoo/objects]
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

MARK = (255, 0, 255, 255)
MARK_SIZE = 3


AQUARIUM_ID = "zoo.ride.aquarium"
AQUARIUM_SEATS = 32
PREVIEW_SIZE = 112
# A box over the 3x3 footprint, anchored at the centre tile's origin as the Crooked House paint draws it: the ground
# diamond spans 192 x 96 px from (-96, -32); the walls rise WALL_HEIGHT px.
WALL_HEIGHT = 40
WALL_LEFT = (40, 104, 176, 255)
WALL_RIGHT = (28, 80, 140, 255)
ROOF = (150, 200, 232, 255)
# The Crooked House's guest walk-in waypoints (OpenRCT2 object rct2.ride.chbuild): 4 station sides x 4 approach slots.
LOADING_WAYPOINTS = [
    [[40, 40], [-40, 40], [-36, 0]], [[-40, -40], [-36, 0], [-36, 0]], [[-36, 0], [-36, 0], [-36, 0]],
    [[-40, 40], [-36, 0], [-36, 0]], [[40, 40], [0, 36], [0, 36]], [[40, -40], [40, 40], [0, 36]],
    [[-40, 40], [0, 36], [0, 36]], [[0, 36], [0, 36], [0, 36]], [[36, 0], [36, 0], [36, 0]],
    [[40, -40], [36, 0], [36, 0]], [[-40, -40], [40, -40], [36, 0]], [[40, 40], [36, 0], [36, 0]],
    [[40, -40], [0, -36], [0, -36]], [[0, -36], [0, -36], [0, -36]], [[-40, -40], [0, -36], [0, -36]],
    [[-40, 40], [-40, -40], [0, -36]],
]


def building_rows() -> tuple:
    """An isometric box over the footprint: a light roof diamond and two shaded walls, with the placeholder mark."""
    width, height = 192, 96 + WALL_HEIGHT
    rows = [bytearray(width * 4) for _ in range(height)]

    def put(x: int, y: int, colour: tuple) -> None:
        if 0 <= x < width and 0 <= y < height:
            rows[y][x * 4:x * 4 + 4] = bytes(colour)

    for y in range(height):
        for x in range(width):
            # Ground diamond centre (96, 48 + WALL_HEIGHT); roof diamond centre (96, 48).
            dx = abs(x - 96) / 96
            roof = dx + abs(y - 48) / 48 <= 1.0
            if roof:
                put(x, y, ROOF)
                continue
            below_roof_edge = y > 48 - 48 * (1 - dx)
            above_ground_edge = y <= 48 + WALL_HEIGHT + 48 * (1 - dx)
            if below_roof_edge and above_ground_edge and y >= 48:
                put(x, y, WALL_LEFT if x < 96 else WALL_RIGHT)
    for y in range(MARK_SIZE):
        for x in range(MARK_SIZE):
            put(94 + x, 46 + y, MARK)
    return width, height, rows


def preview_rows() -> list:
    rows = [bytearray(PREVIEW_SIZE * 4) for _ in range(PREVIEW_SIZE)]
    for y in range(PREVIEW_SIZE):
        for x in range(PREVIEW_SIZE):
            rows[y][x * 4:x * 4 + 4] = bytes(ROOF if (x // 8 + y // 8) % 2 else WALL_LEFT)
    for y in range(MARK_SIZE):
        for x in range(MARK_SIZE):
            rows[y][x * 4:x * 4 + 4] = bytes(MARK)
    return rows


def write_aquarium(root: str) -> None:
    folder = os.path.join(root, AQUARIUM_ID)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    zc.write_png(os.path.join(folder, "images", "preview.png"), PREVIEW_SIZE, PREVIEW_SIZE, preview_rows())
    width, height, rows = building_rows()
    zc.write_png(os.path.join(folder, "images", "building.png"), width, height, rows)
    preview = {"path": "images/preview.png", "x": 0, "y": 0, "format": "raw"}
    # The box is the same from every side: one image per view direction.
    building = {"path": "images/building.png", "x": -96, "y": -32 - WALL_HEIGHT}
    obj = {
        "id": AQUARIUM_ID,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": "ride",
        "placeholderArt": True,
        "properties": {
            "type": "aquarium",
            "category": "stall",
            "tabScale": 0.5,
            "hasShelter": True,
            "carsPerFlatRide": 1,
            "carColours": [[["light_blue", "white", "grey"]]],
            "cars": {
                "spacing": 139456,
                "mass": 3000,
                "numSeats": AQUARIUM_SEATS,
                "seatsInPairs": False,
                "spriteWidth": 96,
                "spriteHeightNegative": 150,
                "spriteHeightPositive": 28,
                "carVisual": 1,
                "drawOrder": 6,
                "frames": {"flat": True},
                "recalculateSpriteBounds": True,
                "numSegments": 0,
                "loadingWaypoints": LOADING_WAYPOINTS,
            },
        },
        "images": [preview, preview, preview, building, building, building, building],
        "strings": {
            "name": {"en-GB": "Aquarium"},
            "description": {"en-GB": "A walk-through aquarium house with tanks for reef fish, jellyfish, sharks and an "
                                     "octopus."},
            "capacity": {"en-GB": f"{AQUARIUM_SEATS} guests"},
        },
    }
    # The window icons (M24b) are merged in after the building's images by the art pipeline: keep them.
    path = os.path.join(folder, "object.json")
    if os.path.isfile(path):
        with open(path) as fh:
            obj["images"] += [e for e in json.load(fh).get("images", []) if e["path"].startswith("images/icon_")]
    with open(path, "w") as fh:
        json.dump(obj, fh, indent=2)
        fh.write("\n")


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    write_aquarium(root)
    print("wrote the placeholder aquarium")


if __name__ == "__main__":
    main()
