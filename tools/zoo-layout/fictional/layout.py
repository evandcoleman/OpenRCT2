"""A fictional zoo's layout from its recipe (M31 S5). `build(recipe)` returns the layout dict (schema v1), `files(recipe)`
the two files make_fictional.py writes (D-3809: `<id>.json` and `<id>-height.png`).

The terrain comes from fictional/terrain.py, the pieces from fictional/placement.py; this module turns the plan into the
loader's JSON through the replica's emitter (replica/emit.py) and adds what a fictional zoo has that the replica does not:
the research tree, the rundown level's animal state and dung (D-3804), and per-level staff, guests and fee (D-3808).
"""
import json
import math
from types import SimpleNamespace

import make_replica
from replica import emit, water
from replica.tables import DIR_STEP
from replica.validate import runs_of

from . import placement
from . import recipe as reciplib
from . import site as sitelib
from . import species as specieslib
from . import terrain as ft

FEES = {"beginner": 4.0, "challenging": 5.0, "expert": 6.0}
GUESTS = {"empty": {64: 0, 96: 0, 128: 0}, "rundown": {64: 0, 96: 0, 128: 0}, "working": {64: 60, 96: 120, 128: 200}}
# D-3804: a rundown zoo's animals are hungry, thirsty and bored in dirty pens, and some are ill. D-3800: they must live 30
# days with no player. Illness never heals untreated and takes 3 health a needs update (about 11 days from 200), and the
# staff reach the pens near the gate first (the vet targeting trap), so one animal is ill in each of the third of the pens
# nearest the gate on foot (at least one pen), and the rest are only neglected.
RUNDOWN_STATE = {"health": 200, "needs": {"food": 70, "water": 60, "enrichment": 40}}
RUNDOWN_ILL_SHARE = 1 / 3
RUNDOWN_DUNG = 6
BASIC_RIDES = ("rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1", "rct2.ride.infok")
WOODS_DENSITY = 0.35
SEED_SALT = 0x5A00  # the layout's second seed word, so a pack's maps do not share a scatter or dung stream with their terrain


def build(recipe):
    return make(recipe)[0]


def files(recipe):
    layout, site, _ = make(recipe)
    hm = layout["terrain"]["heightmap"]
    return {f"{recipe.id}.json": (json.dumps(layout, indent=1) + "\n").encode(),
            f"{recipe.id}-height.png": heightmap(site, hm["low"], hm["high"])}


REDRAWS = 8


def draw_seed(seed, attempt):
    """The terrain seed for one draw: the recipe's own first, then sub-seeds derived from it."""
    return seed if attempt == 0 else f"{seed}/{attempt}"


def laid_out(recipe):
    """(levelled site, Plan, draw) for a recipe. Every valid recipe seed must build, so when a draw's terrain breaks its style's
    invariant or cannot be laid out (no waypoint ring, no gate route), the terrain is re-drawn from a sub-seed derived
    deterministically from the recipe's seed (draw_seed); the same recipe always lands on the same draw. Cut-and-fill
    routing makes this rare: the sweep (tests and tools) records how often it fires. A recipe whose level prebuilds pens
    but lists no species a pen holds is a RecipeError (placement.check_recipe), not a zoo with no pens."""
    placement.check_recipe(recipe)
    problems = []
    for attempt in range(REDRAWS):
        try:
            terrain = ft.generate(recipe.style, recipe.size, draw_seed(recipe.seed, attempt))
            return (*placement.place(recipe, sitelib.site_of(terrain, recipe.size)), attempt)
        except (ft.TerrainProblem, placement.LayoutProblem) as e:
            problems.append(str(e))
    raise placement.LayoutProblem(f"{recipe.id}: no draw of {REDRAWS} lays out: {'; '.join(problems)}")


def make(recipe):
    """(layout, levelled site, plan): the layout and what it was laid out on (for the heightmap and the previews)."""
    site, plan, _ = laid_out(recipe)
    low, high = height_range(site)
    layout = emit.layout_json(park_view(site, plan), site.heights, low, high, scatter(recipe, site, plan),
                              meta(recipe, plan))
    layout["water"] = water_bodies(site)
    sick = sick_pens(plan) if recipe.level == "rundown" else set()
    for index, (entry, pen) in enumerate(zip(layout["pens"], plan.pens)):
        if "pool" in entry:  # the glass faces the gate's path, as the generic player builds a water exhibit
            entry["pool"]["glass"] = entry["gate"]["edge"]
        if recipe.level == "rundown":
            ill = int(index in sick)
            entry["animals"] = [dict(a, state={"ill": ill if k == 0 else 0, **json.loads(json.dumps(RUNDOWN_STATE))})
                                for k, a in enumerate(entry["animals"])]
            entry["dung"] = RUNDOWN_DUNG
    layout["research"] = research(recipe, plan)
    layout["unloadSpecies"] = unloaded_species(recipe)
    del layout["credits"]  # a fictional map credits no data source (the key is optional; empty is an error)
    return order(layout), site, plan


def sick_pens(plan):
    """The indices of the rundown pens that start with an ill animal: the RUNDOWN_ILL_SHARE of them (at least one) whose
    gate is nearest the entrance on foot, ties to the earlier pen."""
    steps = walk_steps(plan)
    fronts = [(pen["gate"][0][0] + DIR_STEP[pen["gate"][1]][0], pen["gate"][0][1] + DIR_STEP[pen["gate"][1]][1])
              for pen in plan.pens]
    nearest = sorted(range(len(plan.pens)), key=lambda i: (steps.get(fronts[i], math.inf), i))
    return set(nearest[:max(1, math.ceil(len(plan.pens) * RUNDOWN_ILL_SHARE))]) if plan.pens else set()


def walk_steps(plan):
    """Steps on foot from inside the entrance to every walking tile (bridge decks included)."""
    tiles = plan.paths | {t for d in plan.decks for t in d.tiles}
    steps, todo = {plan.entrance.front: 0}, [plan.entrance.front]
    for t in todo:
        for dx, dy in sitelib.N4:
            n = (t[0] + dx, t[1] + dy)
            if n in tiles and n not in steps:
                steps[n] = steps[t] + 1
                todo.append(n)
    return steps


def order(layout):
    """The layout with research after the scenario (as the loader builds it) and every other key where the emitter put it."""
    keys = list(layout)
    keys.remove("research")
    keys.insert(keys.index("pens"), "research")
    return {k: layout[k] for k in keys}


# -- the park view the emitter reads --
def park_view(site, plan):
    pens = [{k: pen[k] for k in ("id", "rects", "barrier", "habitat", "species", "count", "surface", "pool", "tiles")}
            for pen in plan.pens]
    return SimpleNamespace(
        bodies=[], pens=pens, gates={pen["id"]: pen["gate"] for pen in plan.pens}, no_scatter={p["id"] for p in pens},
        aviary=None, houses=[{"spec": h["spec"], "nw": h["nw"], "facing": h["facing"]} for h in plan.houses], moats=[],
        queue_tiles=set(plan.queue), runs=runs_of(set(plan.paths)) + runs_of(set(plan.queue)), decks=plan.decks, footprints=[],
        shops=plan.shops, ride=None, size=site.size, entrances=[plan.entrance])


def meta(recipe, plan):
    data = recipe.to_json()
    return {
        "stem": recipe.id, "name": recipe.name, "details": recipe.blurb.replace("{", "{{").replace("}", "}}"),
        "category": recipe.tier, "objective": lambda counts: data["objective"], "finances": data["money"],
        "entranceFee": FEES[recipe.tier], "startingGuests": GUESTS[recipe.level][recipe.size],
        "staff": placement.staff_for(recipe, plan),
        "credits": None, "seed": [recipe.seed, recipe.seed ^ SEED_SALT],
    }


def unloaded_species(recipe):
    """D-3796: every animal neither in the recipe's species nor on its research list, unloaded as a starter's `absent`
    species are (D-3637), so a player can neither buy it nor research it."""
    kept = set(recipe.species) | {i for step in recipe.research if step.kind == "animals" for i in step.ids}
    return sorted(i for i in reciplib.object_ids() if i.startswith("zoo.animal.") and i not in kept)


def research(recipe, plan):
    """Animals step: the recipe's species, invented. Rides step: the basic stalls and the houses the layout prebuilds,
    invented. Then the recipe's research steps, uninvented, in order, with every other house that can hold one of the
    recipe's or research species researched just before the first species it can house (D-3822)."""
    built = [h["spec"][0] for h in plan.houses]
    rides = list(BASIC_RIDES) + [h for h in built if h not in BASIC_RIDES]
    steps = [{"animals": {"invented": list(recipe.species), "uninvented": []}},
             {"rides": {"invented": rides, "uninvented": []}}]
    steps += researched_houses(recipe, set(built))
    return {"funding": "normal", "uninventedSceneryGroups": [], "steps": steps}


def researched_houses(recipe, built):
    """The recipe's research steps, uninvented, with the unbuilt houses that can hold its species as rides steps ahead of
    the first research species each can house (HouseResearch.h's map). A house for a starting species has nothing to wait
    for and leads the list; a house with no eligible species is left out."""
    starting = set(recipe.species)
    research_species = [i for step in recipe.research if step.kind == "animals" for i in step.ids]
    ahead, leading = {}, []
    for house, species in specieslib.house_research():
        if house in built:
            continue
        first = next((i for i in research_species if i in species), None)
        if first is not None and not starting & set(species):
            ahead.setdefault(first, []).append(house)
        elif starting & set(species):
            leading.append(house)
    steps = [{"rides": {"invented": [], "uninvented": [house]}} for house in leading]
    for step in recipe.research:
        run = []
        for item in step.ids:
            for house in ahead.get(item, []) if step.kind == "animals" else []:
                if run:
                    steps.append({step.kind: {"invented": [], "uninvented": run}})
                    run = []
                steps.append({"rides": {"invented": [], "uninvented": [house]}})
            run.append(item)
        steps.append({step.kind: {"invented": [], "uninvented": run}})
    return steps


# -- forest trees --
def scatter(recipe, site, plan):
    """The forest's woods: trees over the land, never on an expansion plot (or a tile round it) or by the entrance."""
    if recipe.style != "forest":
        return []
    from replica import palette
    n = site.size
    ex = plan.entrance.tile[0]
    keep = {(x, y) for x in range(ex - 3, ex + 4) for y in range(0, 7)}
    for x0, y0, x1, y1 in plan.free_plots:
        keep |= {(x, y) for y in range(y0 - 1, y1 + 2) for x in range(x0 - 1, x1 + 2)}
    trees = {t for t in site.slopes if t not in keep and t not in site.wet}
    return [{"region": {"rects": [list(r) for r in cover_rects(trees, n)]},
             "objects": [{"id": oid, "weight": w} for oid, w in palette.WOODS],
             "density": WOODS_DENSITY, "seed": recipe.seed,
             "avoid": {"paths": True, "pens": True, "houses": True, "footprints": True, "water": True, "shops": True,
                       "margin": 1}}]


def cover_rects(tiles, size):
    """Disjoint rects whose union is `tiles`: each row's runs, merged down while the run below is the same."""
    out, open_ = [], {}
    for y in range(size + 1):
        runs, x = set(), 0
        while x < size and y < size:
            if (x, y) in tiles:
                start = x
                while x + 1 < size and (x + 1, y) in tiles:
                    x += 1
                runs.add((start, x))
            x += 1
        for run in sorted(set(open_) - runs):
            out.append((run[0], open_.pop(run), run[1], y - 1))
        for run in sorted(runs - set(open_)):
            open_[run] = y
    return sorted(out, key=lambda r: (r[1], r[0]))


# -- water and heights --
def water_bodies(site):
    """The terrain's water as one shore body of hole-free polygons (the border's wet ring is clipped by the loader)."""
    if not site.wet:
        return []
    out = []
    for tiles, level in site.water:
        rings = [ring for piece in hole_free(frozenset(tiles)) for ring in water.polygon_rings(piece)]
        out.append({"level": level, "polygons": [[list(v) for v in ring] for ring in rings], "shore": True})
    return out


def components(tiles):
    left, out = set(tiles), []
    for start in sorted(tiles):
        if start not in left:
            continue
        part, todo = {start}, [start]
        left.discard(start)
        while todo:
            x, y = todo.pop()
            for dx, dy in sitelib.N4:
                n = (x + dx, y + dy)
                if n in left:
                    left.discard(n)
                    part.add(n)
                    todo.append(n)
        out.append(frozenset(part))
    return out


def hole_free(tiles):
    """`tiles` cut into 4-connected pieces with no holes: a piece round an island splits at the island's first column."""
    out = []
    for part in components(tiles):
        holes = water.fill_holes(part) - part
        if not holes:
            out.append(part)
            continue
        cut = min(holes)[0]
        out += hole_free(frozenset(t for t in part if t[0] < cut)) + hole_free(frozenset(t for t in part if t[0] >= cut))
    return out


def height_range(site):
    hs = [site.heights[(x, y)] for y in range(1, site.size - 1) for x in range(1, site.size - 1)]
    low, high = min(hs), max(hs)
    return low, max(high, low + 1)


def heightmap(site, low, high):
    n = site.size
    # the loader reads pixel (x, y) as tile (y + 1, x + 1) (LayoutTerrain HeightsFromImage): row r holds the tiles x = r + 1
    rows = [[make_replica.greyscale_for(site.heights[(r + 1, c + 1)], low, high) for c in range(n - 2)] for r in range(n - 2)]
    return make_replica.png_bytes(rows)
