"""Write the M21a placeholder objects (D-3101): the exhibit walls, perches, shade rock and four species.

M21a is the simulation and content slice of the exhibit milestone, so the art it needs is a stand-in. Every object
here is a recoloured copy of an existing zoo sprite with a magenta corner mark, flagged `"placeholderArt": true` in its
JSON, and none of it goes through the Blender pipeline (it is not in assets.txt). M21b (water exhibit art) and M21c
(aviary art) replace the files with real renders under the same ids; nothing else needs to change.

A species placeholder has one frame for walk, idle and eat (the idle frame of its donor, four views) and no juvenile,
swim or fly set: the swim and fly animations fall back to the walk frames (D-3104). Idempotent.

    python3 -I tools/zoo-art/make_m21_placeholders.py [data/zoo/objects]
"""

import copy
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

MARK = (255, 0, 255, 255)
MARK_SIZE = 3


def tint_rows(width, height, rows, tint):
    """Colourises by luma, keeps alpha, and stamps the placeholder mark in the top-left corner."""
    out = []
    for y in range(height):
        row = bytearray(rows[y])
        for x in range(width):
            r, g, b, a = row[x * 4:x * 4 + 4]
            if a < zc.ALPHA_OPAQUE_MIN:
                continue
            luma = (r * 299 + g * 587 + b * 114) / 1000 / 255
            scale = 0.45 + 0.85 * luma
            row[x * 4:x * 4 + 3] = bytes(min(255, int(c * scale)) for c in tint)
        out.append(row)
    for y in range(min(MARK_SIZE, height)):
        for x in range(min(MARK_SIZE, width)):
            out[y][x * 4:x * 4 + 4] = bytes(MARK)
    return out


def load(root, object_id):
    folder = os.path.join(root, object_id)
    with open(os.path.join(folder, "object.json")) as fh:
        return folder, json.load(fh)


def write_object(root, obj):
    folder = os.path.join(root, obj["id"])
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    with open(os.path.join(folder, "object.json"), "w") as fh:
        json.dump(obj, fh, indent=2)
        fh.write("\n")
    return folder


def copy_images(root, donor_id, entries, new_prefix, tint, dest_folder):
    """Tints each donor image entry into dest_folder/images, returning the new image entries."""
    donor_folder = os.path.join(root, donor_id)
    out = []
    for index, entry in enumerate(entries):
        width, height, rows = zc.read_png(os.path.join(donor_folder, entry["path"]))
        name = f"images/{new_prefix}_{index:02d}.png"
        zc.write_png(os.path.join(dest_folder, name), width, height, tint_rows(width, height, rows, tint))
        out.append({"path": name, "x": entry["x"], "y": entry["y"]})
    return out


def base_object(object_id, object_type, name_en, extra=None):
    obj = {
        "id": object_id,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": object_type,
        "placeholderArt": True,
    }
    obj.update(extra or {})
    return obj


# ---- walls ----------------------------------------------------------------------------------------------------

WALLS = (
    # id, donor, name, tint, zooBarrier, barrierStrength
    ("zoo.wall.glass", "zoo.wall.fence_steel", "Glass Viewing Wall", (150, 210, 235), "glass", 3),
    ("zoo.wall.net", "zoo.wall.fence_steel", "Aviary Netting", (235, 225, 190), "net", 2),
    ("zoo.wall.net_door", "zoo.wall.fence_gate", "Aviary Door", (235, 225, 190), "net", 2),
)


def write_wall(root, wall_id, donor_id, name, tint, barrier, strength):
    _, donor = load(root, donor_id)
    properties = copy.deepcopy(donor["properties"])
    for key in ("hasPrimaryColour", "colourSettings"):
        properties.pop(key, None)
    properties.update({"zooBarrier": barrier, "barrierStrength": strength})
    obj = base_object(wall_id, "scenery_wall", name, {"properties": properties})
    folder = os.path.join(root, wall_id)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    obj["images"] = copy_images(root, donor_id, donor["images"], wall_id.split(".")[-1], tint, folder)
    obj["strings"] = {"name": {"en-GB": name}}
    write_object(root, obj)


# ---- small scenery --------------------------------------------------------------------------------------------

SCENERY = (
    # id, donor, name, tint, tags, height (world z)
    ("zoo.scenery_small.perch_branch", "zoo.scenery_small.enrichment_log", "Perch Branch", (120, 85, 50),
     ["perch", "enrichment"], 24),
    ("zoo.scenery_small.perch_post", "zoo.scenery_small.enrichment_log", "Perch Post", (150, 120, 80),
     ["perch", "enrichment"], 40),
    ("zoo.scenery_small.shade_rock", "zoo.scenery_small.rock", "Shade Rock", (95, 95, 105), ["rock", "shade"], 16),
)


def write_scenery(root, scenery_id, donor_id, name, tint, tags, height):
    _, donor = load(root, donor_id)
    properties = copy.deepcopy(donor["properties"])
    properties["height"] = height
    obj = base_object(scenery_id, "scenery_small", name, {"tags": tags, "properties": properties})
    folder = os.path.join(root, scenery_id)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    obj["images"] = copy_images(root, donor_id, donor["images"], scenery_id.split(".")[-1], tint, folder)
    obj["strings"] = {"name": {"en-GB": name}}
    write_object(root, obj)


# ---- species --------------------------------------------------------------------------------------------------

LIFECYCLE = {
    "maturityDays": 100, "lifespanDays": 700, "elderShare": 0.2, "gestationDays": 30, "litter": [1, 2],
    "breedingIntervalDays": 90, "conceptionChance": 24, "minBreedingWelfare": 160,
}
CARE = {"illnessChance": 30, "injuryChance": 64, "illnessHealthLoss": 3, "injuryHealthCap": 128}

SPECIES = (
    {
        "id": "zoo.animal.otter", "donor": "capybara", "tint": (105, 72, 48), "name": "Asian small-clawed otter",
        "plural": "otters", "description": "A playful, social otter that dives for its dinner and wants a pool and company.",
        "properties": {
            "appeal": 72, "price": 7000, "gaits": {"amble": 0.14, "walk": 0.35, "run": 0.6, "swim": 0.8},
            "walkStride": 1.4, "standingHeight": 12, "foodDecayPer128Ticks": 2, "mealSize": 64, "hungryThreshold": 110,
            "thirstDecayPer128Ticks": 2, "drinkSize": 192, "thirstyThreshold": 128, "spacePerAnimal": 3,
            "enrichmentWanted": 1, "feedCostPerRation": 24,
            "habitat": {
                "preferredSurface": "rct2.terrain_surface.grass", "foliageDensity": 0.2, "needsWater": True,
                "waterDepth": 1, "barrierStrength": 1, "compatibilityGroups": ["mammal", "wetland"],
                "exhibitKinds": ["water"], "water": {"minDeepTiles": 3, "landShare": [30, 65]},
                "groupSize": {"min": 3, "max": 8},
            },
        },
    },
    {
        "id": "zoo.animal.humboldt_penguin", "donor": "flamingo", "tint": (40, 48, 70), "name": "Humboldt penguin",
        "plural": "penguins", "description": "A colony bird that swims fast, waddles on land and wants shade and company.",
        "properties": {
            "appeal": 68, "price": 7500, "gaits": {"amble": 0.12, "walk": 0.3, "run": 0.5, "swim": 1.1},
            "walkStride": 1.0, "standingHeight": 14, "foodDecayPer128Ticks": 2, "mealSize": 64, "hungryThreshold": 110,
            "thirstDecayPer128Ticks": 2, "drinkSize": 192, "thirstyThreshold": 128, "spacePerAnimal": 2,
            "enrichmentWanted": 0, "feedCostPerRation": 24,
            "habitat": {
                "preferredSurface": "rct2.terrain_surface.sand", "foliageDensity": 0, "needsWater": True,
                "waterDepth": 1, "barrierStrength": 1, "compatibilityGroups": ["bird", "coast"],
                "exhibitKinds": ["water"], "water": {"minDeepTiles": 4, "landShare": [30, 60]},
                "shadeShare": 0.25, "groupSize": {"min": 4, "max": 12},
            },
        },
    },
    {
        "id": "zoo.animal.scarlet_macaw", "donor": "flamingo", "tint": (200, 40, 35), "name": "Scarlet macaw",
        "plural": "macaws", "description": "A loud, bright parrot that flies between perches and needs an aviary.",
        "properties": {
            "appeal": 75, "price": 6500, "gaits": {"amble": 0.1, "walk": 0.22, "run": 0.4, "fly": 2.2},
            "walkStride": 1.0, "standingHeight": 16, "foodDecayPer128Ticks": 1, "mealSize": 48, "hungryThreshold": 96,
            "thirstDecayPer128Ticks": 2, "drinkSize": 160, "thirstyThreshold": 128, "spacePerAnimal": 4,
            "enrichmentWanted": 2, "feedCostPerRation": 22,
            "habitat": {
                "preferredSurface": "rct2.terrain_surface.grass", "foliageDensity": 0.4, "needsWater": True,
                "waterDepth": 0, "barrierStrength": 1, "compatibilityGroups": ["bird", "rainforest"],
                "exhibitKinds": ["aviary"],
            },
        },
    },
    {
        "id": "zoo.animal.kookaburra", "donor": "flamingo", "tint": (140, 112, 72), "name": "Kookaburra",
        "plural": "kookaburras", "description": "A stocky perching bird with a laugh, happy in a netted aviary.",
        "properties": {
            "appeal": 55, "price": 4500, "gaits": {"amble": 0.1, "walk": 0.22, "run": 0.4, "fly": 2.0},
            "walkStride": 1.0, "standingHeight": 12, "foodDecayPer128Ticks": 1, "mealSize": 48, "hungryThreshold": 96,
            "thirstDecayPer128Ticks": 2, "drinkSize": 160, "thirstyThreshold": 128, "spacePerAnimal": 3,
            "enrichmentWanted": 1, "feedCostPerRation": 18,
            "habitat": {
                "preferredSurface": "rct2.terrain_surface.grass", "foliageDensity": 0.3, "needsWater": True,
                "waterDepth": 0, "barrierStrength": 1, "compatibilityGroups": ["bird", "australia"],
                "exhibitKinds": ["aviary"],
            },
        },
    },
)


def write_species(root, spec):
    donor_id = f"zoo.animal.{spec['donor']}"
    _, donor = load(root, donor_id)
    idle = [e for e in donor["images"]
            if e["path"].startswith(f"images/{spec['donor']}_idle_f00_d") and "_z" not in e["path"]]
    assert len(idle) == 4, f"{donor_id}: expected four idle f00 views, found {len(idle)}"
    folder = os.path.join(root, spec["id"])
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    short = spec["id"].split(".")[-1]
    properties = copy.deepcopy(spec["properties"])
    properties["footprint"] = [1, 1]
    properties["lifecycle"] = copy.deepcopy(LIFECYCLE)
    properties["care"] = copy.deepcopy(CARE)
    one_frame = {"offset": 0, "frameOffsets": [0]}
    properties["animations"] = {name: dict(one_frame) for name in ("walk", "idle", "eat")}
    obj = base_object(spec["id"], "animal", spec["name"], {"properties": properties})
    obj["images"] = copy_images(root, donor_id, idle, short, spec["tint"], folder)
    obj["strings"] = {
        "name": {"en-GB": spec["name"]}, "plural": {"en-GB": spec["plural"]}, "description": {"en-GB": spec["description"]},
    }
    write_object(root, obj)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    for wall in WALLS:
        write_wall(root, *wall)
    for scenery in SCENERY:
        write_scenery(root, *scenery)
    for spec in SPECIES:
        write_species(root, spec)
    print("wrote", len(WALLS) + len(SCENERY) + len(SPECIES), "placeholder objects")


main()
