"""Write the M24a placeholder objects: the aquarium's four tank-only species (D-3405) and the aquarium ride (D-3402).

M24a is the simulation and content slice of the aquarium milestone, so its art is a stand-in, made the way M21a's and
M23a's were (D-3107, D-3324): a flat shape with a magenta corner mark, flagged `"placeholderArt": true` in its JSON and
kept outside the Blender pipeline (not in zoo_common.ASSET_IDS, so the art guards leave it alone). M24b replaces each
species' image 0 (its icon in the aquarium's Tanks page) under the same id, and M24c the building's images; nothing
else changes.

A tank species is never an entity: it has no animations, gaits or footprint, only appeal, price, `habitat.exhibitKinds:
["tank"]` and an `aquarium` block. Idempotent.

    python3 -I tools/zoo-art/make_m24_placeholders.py [data/zoo/objects]
"""

import json
import os
import sys
from dataclasses import dataclass

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

MARK = (255, 0, 255, 255)
MARK_SIZE = 3
ICON_SIZE = 24
OUTLINE = (40, 40, 56, 255)


@dataclass(frozen=True)
class TankSpecies:
    object_id: str
    name: str
    plural: str
    description: str
    appeal: int
    price: int  # raw money64, tenths of a pound
    tank_kinds: tuple
    size: int
    temperature: tuple
    group_min: int
    max_per_tank: int
    escape_artist: bool
    colour: tuple
    # Half extents of the body ellipse, in pixels.
    body: tuple


SPECIES = (
    TankSpecies("zoo.animal.clownfish", "Clownfish", "clownfish",
                "A small orange reef fish with white bands that lives among anemones in warm water.",
                45, 400, ("reef",), 2, ("tropical",), 2, 0, False, (236, 112, 28, 255), (8, 5)),
    TankSpecies("zoo.animal.moon_jelly", "Moon jelly", "jellyfish",
                "A drifting, see-through jellyfish that glows in the light and needs a group in cool water.",
                55, 300, ("jellyfish",), 2, ("temperate", "cold"), 4, 0, False, (176, 196, 236, 255), (7, 7)),
    TankSpecies("zoo.animal.blacktip_reef_shark", "Blacktip reef shark", "reef sharks",
                "A sleek reef shark that needs the walk-through tunnel tank. Guests love it; it is not cheap.",
                80, 30000, ("shark_tunnel",), 10, ("tropical",), 1, 0, False, (120, 132, 148, 255), (10, 4)),
    TankSpecies("zoo.animal.giant_pacific_octopus", "Giant Pacific octopus", "octopus",
                "A clever escape artist that lives alone in a cold, secure den. Keep the den locked.",
                70, 15000, ("octopus_den",), 4, ("cold",), 1, 1, True, (176, 56, 48, 255), (8, 8)),
)


def icon_rows(species: TankSpecies) -> list:
    """A flat ellipse in the species' colour with a dark outline and the placeholder mark."""
    rows = [bytearray(ICON_SIZE * 4) for _ in range(ICON_SIZE)]
    cx = cy = (ICON_SIZE - 1) / 2
    rx, ry = species.body
    for y in range(ICON_SIZE):
        for x in range(ICON_SIZE):
            d = ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2
            if d <= 1.0:
                inner = ((x - cx) / max(rx - 1, 1)) ** 2 + ((y - cy) / max(ry - 1, 1)) ** 2
                rows[y][x * 4:x * 4 + 4] = bytes(species.colour if inner <= 1.0 else OUTLINE)
    for y in range(MARK_SIZE):
        for x in range(MARK_SIZE):
            rows[y][x * 4:x * 4 + 4] = bytes(MARK)
    return rows


def species_object(species: TankSpecies) -> dict:
    return {
        "id": species.object_id,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": "animal",
        "placeholderArt": True,
        "properties": {
            "appeal": species.appeal,
            "price": species.price,
            "habitat": {"exhibitKinds": ["tank"]},
            "aquarium": {
                "tankKinds": list(species.tank_kinds),
                "size": species.size,
                "temperature": list(species.temperature),
                "groupMin": species.group_min,
                "maxPerTank": species.max_per_tank,
                "escapeArtist": species.escape_artist,
            },
        },
        "images": [{"path": "images/icon.png", "x": 0, "y": 0}],
        "strings": {
            "name": {"en-GB": species.name},
            "plural": {"en-GB": species.plural},
            "description": {"en-GB": species.description},
        },
    }


def write_species(root: str, species: TankSpecies) -> None:
    folder = os.path.join(root, species.object_id)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    zc.write_png(os.path.join(folder, "images", "icon.png"), ICON_SIZE, ICON_SIZE, icon_rows(species))
    with open(os.path.join(folder, "object.json"), "w") as fh:
        json.dump(species_object(species), fh, indent=2)
        fh.write("\n")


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
    with open(os.path.join(folder, "object.json"), "w") as fh:
        json.dump(obj, fh, indent=2)
        fh.write("\n")


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    for species in SPECIES:
        write_species(root, species)
    write_aquarium(root)
    print(f"wrote {len(SPECIES) + 1} placeholder objects")


if __name__ == "__main__":
    main()
