"""What the generator needs to know about the zoo objects (M31 S5), read from data/zoo/objects: each animal's space, fence
and water needs, which animals live in pens and which only in house displays, and the exhibit houses' themes."""
import functools
import json
import os
import re

from .recipe import OBJECTS, ROOT

WOOD, STEEL = "zoo.wall.fence_wood", "zoo.wall.fence_steel"
DISPLAYS_PER_HOUSE = 6
AQUARIUM = "zoo.ride.aquarium"
AQUARIUM_NAME = "Aquarium"
HOUSE_RESEARCH = os.path.join(ROOT, "src", "openrct2", "zoo", "aquarium", "HouseResearch.h")


@functools.lru_cache(maxsize=None)
def properties(object_id):
    with open(os.path.join(OBJECTS, object_id, "object.json")) as f:
        return json.load(f)["properties"]


def space(sid):
    """Tiles of pen each animal needs (spacePerAnimal)."""
    return properties(sid)["spacePerAnimal"]


def barrier_needed(sid):
    return properties(sid)["habitat"]["barrierStrength"]


def barrier_strength(wall):
    return properties(wall)["barrierStrength"]


def fence_for(sid):
    """The cheapest fence the animal cannot break: wood (strength 1) or steel (3)."""
    return WOOD if barrier_needed(sid) <= barrier_strength(WOOD) else STEEL


def needs_pond(sid):
    return properties(sid)["habitat"].get("waterDepth", 0) > 0


def surface(sid):
    """The preferred terrain surface, or None for grass (the map's own)."""
    preferred = properties(sid)["habitat"].get("preferredSurface")
    return None if preferred in (None, "rct2.terrain_surface.grass") else preferred


def water_exhibit(sid):
    """Whether the animal lives in a water exhibit (a pen with a pool and a glass wall): its first exhibit kind is water."""
    return properties(sid)["habitat"].get("exhibitKinds", ["pen"])[0] == "water"


def water_needs(sid):
    """(deep tiles at least, (land share low, high) in percent) of a water exhibit animal."""
    water = properties(sid)["habitat"].get("water", {})
    return water.get("minDeepTiles", 0), tuple(water.get("landShare", (0, 100)))


def is_display_only(sid):
    return bool(properties(sid).get("displayOnly"))


def is_aquarium(sid):
    """A tank animal: it lives in the aquarium, one tank of its kind each."""
    return bool(properties(sid).get("aquarium"))


def tank_kind(sid):
    """The first tank kind the aquarium animal lives in (reef, jellyfish, shark_tunnel, octopus_den)."""
    return properties(sid)["aquarium"]["tankKinds"][0]


def lives_in_pen(sid):
    """A pen animal: not a house display or an aquarium animal, and no flyer that needs a net (a bird with no water depth)."""
    p = properties(sid)
    if p.get("displayOnly") or p.get("aquarium") or p.get("spacePerAnimal") is None:
        return False
    habitat = p["habitat"]
    return not ("bird" in habitat.get("compatibilityGroups", ()) and not habitat.get("waterDepth", 0))


def houses():
    """(house object id, theme, display kinds) of every exhibit house, sorted."""
    out = []
    for name in sorted(os.listdir(OBJECTS)):
        if name.startswith("zoo.ride.house_"):
            house = properties(name).get("zooHouse")
            if house:
                out.append((name, house["theme"], tuple(house["displays"])))
    return out


def house_research(path=HOUSE_RESEARCH):
    """[(house object id, [display species ids])] in the order a park researches them: the engine's own map from a house to
    the species it is researched with (src/openrct2/zoo/aquarium/HouseResearch.h, read from there so the two cannot drift).
    Raises ValueError when an entry of kHouseResearchOrder does not parse, so a new house is never dropped silently."""
    with open(path, encoding="utf-8") as f:
        source = f.read()
    lists = {name: re.findall(r'"([^"]+)"', body)
             for name, body in re.findall(r"std::array<std::string_view,\s*\d+>\s+k(\w+)HouseSpecies\s*\{(.*?)\}\s*;", source, re.S)}
    block = re.search(r"kHouseResearchOrder\s*\{\s*\{(.*?)\}\s*\}\s*;", source, re.S)
    if block is None:
        raise ValueError(f"{path}: no kHouseResearchOrder")
    entries = re.findall(r'\{\s*"([^"]+)"\s*,\s*k(\w+)HouseSpecies\s*\}', block.group(1))
    declared = len(re.findall(r'"[^"]+"', block.group(1)))
    if not entries or len(entries) != declared:
        raise ValueError(f"{path}: parsed {len(entries)} of {declared} kHouseResearchOrder entries")
    missing = [name for _, name in entries if name not in lists]
    if missing:
        raise ValueError(f"{path}: no species list for {', '.join(missing)}")
    return [(house, lists[name]) for house, name in entries]


def house_options(species):
    """[(house object id, theme, [(kind, species id, count)])] of every house that can show some of the display-only
    `species`, the house showing most first (then by id)."""
    out = []
    for house, theme, kinds in houses():
        displays = _displays(species, theme, kinds)
        if displays:
            out.append((house, theme, displays))
    out.sort(key=lambda o: (-len(o[2]), o[0]))
    return out


def _displays(species, theme, kinds):
    displays = []
    for sid in species:
        d = properties(sid).get("display", {})
        kind = next((k for k in d.get("kinds", ()) if k in kinds), None)
        if is_display_only(sid) and theme in d.get("themes", ()) and kind is not None:
            count = max(d.get("groupMin", 1), 1)
            if d.get("maxPerDisplay"):
                count = min(count, d["maxPerDisplay"])
            displays.append((kind, sid, count))
    return displays[:DISPLAYS_PER_HOUSE]


def house_displays(species):
    """The house that shows the most of the display-only `species` (ties to the first by id), or None."""
    options = house_options(species)
    return options[0] if options else None


def aquarium_option(species):
    """(AQUARIUM, name, [(kind, species id, count)]) with a tank for each aquarium animal in `species` (at most
    DISPLAYS_PER_HOUSE of them, in the order given), or None when there are none. The count is the group the animal needs, capped
    at what a tank holds."""
    displays = []
    for sid in species:
        if not is_aquarium(sid):
            continue
        tank = properties(sid)["aquarium"]
        count = max(tank.get("groupMin", 1), 1)
        if tank.get("maxPerTank"):
            count = min(count, tank["maxPerTank"])
        displays.append((tank_kind(sid), sid, count))
    return (AQUARIUM, AQUARIUM_NAME, displays[:DISPLAYS_PER_HOUSE]) if displays else None
