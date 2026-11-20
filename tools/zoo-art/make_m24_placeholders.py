"""Write the M24a placeholder objects: the aquarium's four tank-only species (D-3405).

M24a is the simulation and content slice of the aquarium milestone, so its art is a stand-in, made the way M21a's and
M23a's were (D-3107, D-3324): a flat shape with a magenta corner mark, flagged `"placeholderArt": true` in its JSON and
kept outside the Blender pipeline (not in zoo_common.ASSET_IDS, so the art guards leave it alone). M24b replaces each
species' image 0 (its icon in the aquarium's Tanks page) under the same id; nothing else changes.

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


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    for species in SPECIES:
        write_species(root, species)
    print(f"wrote {len(SPECIES)} placeholder objects")


if __name__ == "__main__":
    main()
