"""M31 S5: fictional zoo layouts (fictional/layout.py) for the 8 fixture recipes in tests/fixtures/recipes, one per terrain
style, the levels rotated. Every check reads the emitted layout and its heightmap, as the loader would.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import dataclasses
import glob
import math
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
import zlib
from concurrent.futures import ProcessPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..")
sys.path.insert(0, TOOLS)

from fictional import ground as fground, layout as fl, network as fnet, pads, placement, recipe  # noqa: E402
from fictional import site as fsite, species as fs, sweep, terrain as ft  # noqa: E402
from replica import deadends, terrain as rt, water  # noqa: E402
from replica.access import door_geometry  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
COMMITTED = os.path.join(ROOT, "test", "tests", "testdata", "zoo", "layouts", "pack")
FIXTURES = sorted(glob.glob(os.path.join(HERE, "fixtures", "recipes", "*.json")))
# M31 S8: the shipped recipes and their committed layouts keep every invariant the fixtures do
SHIPPED = sorted(glob.glob(os.path.join(ROOT, "data", "zoo", "recipes", "*.json")))
M31_RECIPE_IDS = frozenset({"cobble-green", "ironworks-wildlife-park", "frostfell-ridge"})
SPEC_RECIPES = {  # the 13 scenarios of spec D-3798: id -> (tier, style, level)
    "cobble-green": ("beginner", "meadow", "empty"),
    "pinecrest-woods": ("beginner", "forest", "working"),
    "lantern-bay": ("beginner", "coast", "working"),
    "heathermoor-plains": ("beginner", "meadow", "empty"),
    "riverbend-gardens": ("beginner", "valley-river", "rundown"),
    "sandpiper-isle": ("challenging", "island", "empty"),
    "ironworks-wildlife-park": ("challenging", "quarry", "rundown"),
    "redcliff-canyon": ("challenging", "highland", "empty"),
    "kelp-point": ("challenging", "coast", "working"),
    "mistral-fells": ("challenging", "highland", "working"),
    "thornfield-estate": ("expert", "forest", "rundown"),
    "frostfell-ridge": ("expert", "highland", "empty"),
    "grand-delta": ("expert", "delta", "empty"),
}
SHIPPED_OUT = os.path.join(ROOT, "data", "zoo", "fictional")
FACING = {"west": 0, "south": 1, "east": 2, "north": 3}
STEP = {"west": (-1, 0), "south": (0, 1), "east": (1, 0), "north": (0, -1)}
N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
BANDS = {"rundown": (0.60, 0.75), "working": (1.0, 1.5)}  # pen tiles over the animals' space (D-3804; working is roomy)
FREE_PLOT = 6
# prebuilt pens per level and map size (the fix round's brief: a real small zoo when working, a run-down one when rundown)
PEN_COUNTS = {("working", 64): (5, 8), ("working", 96): (8, 14), ("working", 128): (11, 18),
              ("rundown", 64): (3, 6), ("rundown", 96): (5, 9), ("rundown", 128): (6, 12)}
RUNDOWN_HEALTH = 200  # D-3800: an untreated ill animal lives some 11 days from here, time for a vet near the gate
COVERAGE = 0.6  # the brief's 50-70%: of the buildable land within size // 8 tiles of a walking path


PLOT_SHARE = 0.9  # "at least about" the target: a map may fall a plot short where hills squeeze the network
PLOT_LAND = 350  # buildable land tiles per expansion plot (Evan's call: the target scales with land, not the map)


def level_stall_sites(layout, files, rid, front, reach):
    """Free flat tiles within `reach` (Manhattan) of the gate's front, beside a flat in-park path tile at their height."""
    grid, slopes, wet = settled(layout, files, rid)
    network, taken = in_park(layout), occupied(layout)
    return [t for t in network for dx, dy in N4 for m in [(t[0] + dx, t[1] + dy)]
            if m not in network and m not in taken and m not in wet and not slopes[m] and not slopes[t]
            and grid[m[1]][m[0]] == grid[t[1]][t[0]] and abs(m[0] - front[0]) + abs(m[1] - front[1]) <= reach
            and max(abs(m[0] - front[0]), abs(m[1] - front[1])) > 1]


def coverage(layout, files, r):
    """The share of the buildable land within size // 8 tiles of the in-park walking network."""
    land = buildable(layout, files, r.id)
    reach_ = r.size // 8
    near = {(x + dx, y + dy) for x, y in in_park(layout) for dy in range(-reach_, reach_ + 1) for dx in range(-reach_, reach_ + 1)}
    return len(land & near) / len(land)


def plots_needed(land):
    """Expansion plots of at least 6x6 for the generic player: about one per 350 tiles of land a pad could take."""
    return -(-len(land) // PLOT_LAND)


def plot_land(layout, files, rid):
    """Buildable land clear of the two shore rings (a pad at path height needs room to step down to the water)."""
    _, _, wet = settled(layout, files, rid)
    ring = {(x + dx, y + dy) for x, y in wet for dy in range(-2, 3) for dx in range(-2, 3)}
    return buildable(layout, files, rid) - ring

_cache = {}


def ahead(tile, facing):
    return (tile[0] + STEP[facing][0], tile[1] + STEP[facing][1])


def built_recipe(r):
    """(recipe, layout, files) for a recipe, laid out once per process (a recipe is frozen, so it is the cache key)."""
    if r not in _cache:
        files = fl.files(r)
        _cache[r] = (r, json.loads(files[f"{r.id}.json"]), files)
    return _cache[r]


def built(path):
    return built_recipe(recipe.load(path))


def each():
    """The fixtures, then the shipped recipes (every piece and network test reads both)."""
    for path in FIXTURES + SHIPPED:
        yield built(path)


def committed_dir(path):
    return SHIPPED_OUT if path in SHIPPED else COMMITTED


def read_file(path):
    with open(path, "rb") as f:
        return f.read()


def run_tiles(entries, queue=None, bridges=False):
    out = set()
    for p in entries:
        if ("bridge" in p and not bridges) or (queue is not None and bool(p.get("queue")) != queue):
            continue
        (x0, y0), (x1, y1) = p["from"], p["to"]
        out |= {(x, y) for y in range(min(y0, y1), max(y0, y1) + 1) for x in range(min(x0, x1), max(x0, x1) + 1)}
    return out


def rect_tiles(r):
    return {(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)}


def pen_tiles(pen):
    return set().union(*(rect_tiles(r) for r in pen["rects"]))


def walking(layout):
    """The walking path tiles, bridge decks included (guests cross them)."""
    return run_tiles(layout["paths"], queue=False, bridges=True)


def in_park(layout):
    """The walking network reachable from inside the first gate."""
    e = layout["entrances"][0]
    return reach(ahead(tuple(e["tile"]), e["facing"]), walking(layout))


def buildable(layout, files, rid):
    """Land a zoo could use: dry tiles two in from the edge, under the build ceiling (slopes count: they can be levelled)."""
    grid, _, wet = settled(layout, files, rid)
    size = layout["map"]["width"]
    return {(x, y) for y in range(2, size - 2) for x in range(2, size - 2)
            if (x, y) not in wet and grid[y][x] <= ft.BUILD_CEILING}


def free_plots(layout, files, rid):
    """Disjoint level, flat, empty 6x6 boxes that touch the in-park walking network, found row by row."""
    grid, slopes, wet = settled(layout, files, rid)
    size = layout["map"]["width"]
    free = {(x, y) for y in range(2, size - 2) for x in range(2, size - 2)
            if not slopes[(x, y)] and (x, y) not in wet} - occupied(layout)
    network = in_park(layout) - run_tiles(layout["paths"], queue=True)
    boxes, used = [], set()
    for y in range(2, size - 2 - FREE_PLOT + 1):
        for x in range(2, size - 2 - FREE_PLOT + 1):
            box = rect_tiles((x, y, x + FREE_PLOT - 1, y + FREE_PLOT - 1))
            if box & used or not box <= free or len({grid[ty][tx] for tx, ty in box}) != 1:
                continue
            if {(tx + dx, ty + dy) for tx, ty in box for dx, dy in N4} & network:
                boxes.append(box)
                used |= box
    return boxes


def door_fronts(house):
    return door_geometry(tuple(house["tile"]), FACING[house["facing"]])[1]


def reach(start, tiles):
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for dx, dy in N4:
            n = (x + dx, y + dy)
            if n in tiles and n not in seen:
                seen.add(n)
                todo.append(n)
    return seen


def walk_distances(layout):
    """Steps on foot from inside the first gate to every walking tile it reaches."""
    e = layout["entrances"][0]
    start, tiles = ahead(tuple(e["tile"]), e["facing"]), walking(layout)
    steps, todo = {start: 0}, [start]
    for t in todo:
        for dx, dy in N4:
            n = (t[0] + dx, t[1] + dy)
            if n in tiles and n not in steps:
                steps[n] = steps[t] + 1
                todo.append(n)
    return steps


def read_heights(png, low, high, size):
    """{tile: height} of a heightmap PNG from origin [1, 1] (8-bit greyscale, filter 0 on every row). The loader reads
    pixel (x, y) as tile (y + 1, x + 1) (LayoutTerrain.cpp HeightsFromImage), so row r holds the tiles x = r + 1."""
    pos, idat, width = 8, b"", 0
    while pos < len(png):
        length, kind = struct.unpack(">I4s", png[pos:pos + 8])
        body = png[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            width = struct.unpack(">I", body[:4])[0]
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    raw = zlib.decompress(idat)
    heights = {}
    for row in range(len(raw) // (width + 1)):
        line = raw[row * (width + 1) + 1:(row + 1) * (width + 1)]
        for col, v in enumerate(line):
            heights[(row + 1, col + 1)] = low + (v * (high - low)) // 255
    return heights


def settled(layout, files, rid):
    """(grid, slopes, wet tiles) of a layout under the loader's rules."""
    if ("settled", rid) not in _cache:
        _cache[("settled", rid)] = _settle(layout, files, rid)
    return _cache[("settled", rid)]


def _settle(layout, files, rid):
    size = layout["map"]["width"]
    hm = layout["terrain"]["heightmap"]
    heights = read_heights(files[f"{rid}-height.png"], hm["low"], hm["high"], size)
    bodies = []
    for body in layout["water"]:
        tiles = set().union(*(water.rasterise([tuple(v) for v in ring], size) for ring in body["polygons"]))
        bodies.append(({t for t in tiles if rt.is_interior(t, size)}, body["level"]))
    _, _, grid, slopes = rt.resolve_terrain(heights, bodies, size)
    return grid, slopes, set().union(*(t for t, _ in bodies)) if bodies else set()


def entrance_tiles(layout):
    out = set()
    for e in layout["entrances"]:
        (x, y), (dx, dy) = e["tile"], STEP[e["facing"]]
        out |= {(x - dy, y - dx), (x, y), (x + dy, y + dx)}
    return out


def occupied(layout):
    taken = set().union(*(pen_tiles(p) for p in layout["pens"])) if layout["pens"] else set()
    taken |= run_tiles(layout["paths"]) | entrance_tiles(layout) | {tuple(s["tile"]) for s in layout["shops"]}
    for h in layout["houses"]:
        x, y = h["tile"]
        taken |= rect_tiles((x, y, x + 2, y + 2)) | set(door_geometry((x, y), FACING[h["facing"]])[0])
    for s in layout.get("scatter", []):
        for r in s["region"].get("rects", []):
            taken |= rect_tiles(r)
    return taken


class Fixtures(unittest.TestCase):
    def test_one_fixture_per_style_and_each_level_at_least_twice(self):
        recipes = [recipe.load(p) for p in FIXTURES]
        small = [r for r in recipes if r.size == 64]
        self.assertEqual(sorted(r.style for r in small), sorted(ft.STYLES))
        for level in recipe.LEVELS:
            self.assertGreaterEqual(sum(r.level == level for r in small), 2, level)
            self.assertGreaterEqual(sum(r.level == level for r in recipes if r.size == 96), 1, level)

    def test_the_committed_layouts_match_a_fresh_build(self):
        for path in FIXTURES + SHIPPED:
            _, _, files = built(path)
            rerun = "build_pack.sh --all" if path in SHIPPED else "make_fictional.py --fixtures"
            for name, data in files.items():
                with self.subTest(file=name):
                    with open(os.path.join(committed_dir(path), name), "rb") as f:
                        self.assertEqual(f.read(), data, f"{name} is stale: rerun tools/zoo-layout/{rerun}")

    def test_every_shipped_recipe_matches_its_spec_row(self):
        """Each shipped recipe is one of the 13 spec scenarios (D-3798) with its tier, style and level; the 3 M31 ones are
        all there. An M32 id that is not shipped yet is allowed until the pack completes."""
        shipped = {r.id: (r.tier, r.style, r.level) for r in map(recipe.load, SHIPPED)}
        self.assertEqual(shipped, {i: SPEC_RECIPES.get(i) for i in shipped})
        self.assertGreaterEqual(set(shipped), M31_RECIPE_IDS)

    def test_the_output_is_the_same_under_any_hash_seed(self):
        picks = [p for p in FIXTURES if os.path.basename(p) in ("fixture-forest.json", "fixture-delta.json", "coast-aquarium-96.json")]
        outs = []
        for hashseed in ("1", "2"):
            with tempfile.TemporaryDirectory() as out:
                env = dict(os.environ, PYTHONHASHSEED=hashseed)
                subprocess.run([sys.executable, "-I", os.path.join(TOOLS, "make_fictional.py"), *picks, out], env=env,
                               check=True, capture_output=True)
                outs.append({n: read_file(os.path.join(out, n)) for n in sorted(os.listdir(out))})
        self.assertEqual(outs[0], outs[1])
        self.assertEqual(len(outs[0]), 6)


SWEEP_SEEDS = {64: (101, 202, 303), 96: (101, 202, 303), 128: (202, 303, 404)}  # fixed samples; the levels go in turn by seed
FULL_SWEEP = os.environ.get("ZOO_FULL_SWEEP") == "1"  # every 128 seed for every style; the default takes one per style
SWEEP_JOBS = min(8, os.cpu_count() or 1)


def layout_problems(case):
    """The invariants a swept layout (sweep.case) breaks."""
    return recipe_problems(sweep.case(*case), case)


def recipe_problems(r, case):
    """The invariants a recipe's layout breaks (an empty list when it keeps them all): it lays out, no walking dead end, no
    orphan landing, every pen, stall and house reachable from the gate, prebuilt pens at least the level's floor, every
    pen's habitat within the loader's limits, and the expansion plots at least the land's target."""
    try:
        _, layout, files = built_recipe(r)
    except ValueError as e:
        return [f"{case}: does not lay out: {str(e)[:160]}"]
    out = []
    if deadends.dead_ends(layout, door_fronts):
        out.append(f"dead ends {deadends.dead_ends(layout, door_fronts)[:3]}")
    if deadends.orphan_landings(layout):
        out.append(f"orphan landings {deadends.orphan_landings(layout)[:3]}")
    network = in_park(layout)
    out += [f"pen unreachable {p['rects'][0]}" for p in layout["pens"]
            if ahead(tuple(p["gate"]["tile"]), p["gate"]["edge"]) not in network]
    out += [f"shop unreachable {s['tile']}" for s in layout["shops"] if ahead(tuple(s["tile"]), s["facing"]) not in network]
    out += ["house unreachable" for h in layout["houses"]
            if not set(door_fronts(h)) & (network | run_tiles(layout["paths"], queue=True))]
    out += [f"pen {p['rects'][0]} {p['habitat']['ponds']} ponds" for p in layout["pens"]
            if p["habitat"]["ponds"] > max(p["rects"][0][2] - p["rects"][0][0] - 1, 0)]
    if r.level != "empty" and len(layout["pens"]) < PEN_COUNTS[(r.level, r.size)][0]:
        out.append(f"pens {len(layout['pens'])} under the floor {PEN_COUNTS[(r.level, r.size)][0]}")
    need = math.ceil(PLOT_SHARE * plots_needed(plot_land(layout, files, r.id)))
    if len(free_plots(layout, files, r.id)) < need:
        out.append(f"plots {len(free_plots(layout, files, r.id))} under {need}")
    covered = coverage(layout, files, r)
    if covered < COVERAGE:
        out.append(f"the network covers {covered:.2f} of the land, under {COVERAGE}")
    return [f"{case}: {p}" for p in out]


def sweep_cases():
    """(style, size, seed) of the sweep. A 128 map costs about a minute to lay out, so unless ZOO_FULL_SWEEP=1 each style takes
    one 128 seed, the three spread over the levels (seeds go empty, rundown, working by seed % 3) in turn."""
    cases = []
    for i, style in enumerate(ft.STYLES):
        for size in ft.SIZES:
            seeds = SWEEP_SEEDS[size] if size < 128 or FULL_SWEEP else (SWEEP_SEEDS[size][i % len(SWEEP_SEEDS[size])],)
            cases += [(style, size, seed) for seed in seeds]
    return cases


class Seeds(unittest.TestCase):
    def test_every_style_and_size_lays_out_a_sound_zoo_from_a_sample_of_seeds(self):
        cases = sweep_cases()
        if SWEEP_JOBS > 1:
            with ProcessPoolExecutor(SWEEP_JOBS) as pool:
                found = [p for ps in pool.map(layout_problems, cases) for p in ps]
        else:
            found = [p for c in cases for p in layout_problems(c)]
        self.assertEqual(found, [], "a valid recipe seed must always lay out a sound zoo (laid_out re-draws first)")


class Shipped(unittest.TestCase):
    def test_the_shipped_recipes_keep_the_sweep_invariants(self):
        found = [p for path in SHIPPED for p in recipe_problems(recipe.load(path), os.path.basename(path))]
        self.assertTrue(SHIPPED)
        self.assertEqual(found, [])

    def test_the_shipped_recipes_set_objectives_the_generic_player_can_reach(self):
        """D-3825: make_fictional loads the pack with the winnability cap, so no recipe can ship above it."""
        for path in SHIPPED:
            with self.subTest(recipe=os.path.basename(path)):
                recipe.load(path, winnable=True)


class Coverage(unittest.TestCase):
    def test_a_draw_whose_network_leaves_the_land_uncovered_is_redrawn(self):
        """Seed 3104's neighbour 3103 covered only 0.53 of delta 128's land on its first draw: the generator re-draws it."""
        r = fixture_recipe("delta-empty-128", seed=3103, id="delta-128-coverage")
        _, layout, files = built_recipe(r)
        self.assertGreaterEqual(coverage(layout, files, r), COVERAGE)


class NewFixtures(unittest.TestCase):
    """M32 S2: the working level on highland and the 128 map were never generated before."""

    def test_highland_working_places_the_working_pen_floor(self):
        r = fixture_recipe("highland-working-96")
        self.assertEqual((r.style, r.level, r.size), ("highland", "working", 96))
        self.assertEqual(recipe_problems(r, r.id), [])
        self.assertGreaterEqual(len(built_recipe(r)[1]["pens"]), placement.PEN_FLOOR["working"][96])

    def test_delta_at_128_lays_out_empty_and_rundown(self):
        base = fixture_recipe("delta-empty-128")
        for level in ("empty", "rundown"):
            with self.subTest(level=level):
                r = dataclasses.replace(base, level=level)
                self.assertEqual(recipe_problems(r, f"{r.id}-{level}"), [])


class Prune(unittest.TestCase):
    def test_a_bridge_whose_far_end_is_pruned_goes_with_its_near_end(self):
        """A loop with a spur over a bridge to a landing that leads nowhere: the whole spur, both landings and the deck go."""
        size = 24
        site = fsite.settle(size, {(x, y): 12 for y in range(size) for x in range(size)}, ())
        ground = fground.Ground(site)
        loop = [(x, 4) for x in range(4, 9)] + [(8, y) for y in range(5, 9)] + [(x, 8) for x in range(7, 3, -1)] + [
            (4, y) for y in range(7, 4, -1)]
        spur = [(9, 6), (10, 6)]  # to landing a = (10, 6); the deck spans (11, 6)-(12, 6) to landing b = (13, 6)
        net = fnet.Network()
        fnet.add(net, [(4, 4)] + loop[1:] + spur + [(13, 6)])
        net.decks.append(fnet.Deck((11, 6), (12, 6), 14, ((10, 6), (13, 6))))
        fnet.prune(ground, net, keep={(4, 4)})
        self.assertFalse({(9, 6), (10, 6), (13, 6)} & net.paths)
        self.assertEqual(net.decks, [])
        self.assertTrue(set(loop) <= net.paths)


class PenShapes(unittest.TestCase):
    def test_a_water_exhibit_pen_holds_its_pool_behind_all_but_one_gate_edge(self):
        """The habitat fixtures stand on one inner side, so a pool can never go there; every other edge must take it."""
        water_species = sorted(s for s in os.listdir(recipe.OBJECTS) if s.startswith("zoo.animal.")
                               and fs.lives_in_pen(s) and fs.water_exhibit(s))
        self.assertTrue(water_species)
        for sid in water_species:
            for level in ("rundown", "working"):
                with self.subTest(species=sid, level=level):
                    shape = placement.pen_shape(sid, level)
                    if shape is None and level == "rundown":
                        continue  # not prebuilt at this level (a cramped pen big enough for its pool would be a crowd)
                    self.assertIsNotNone(shape)
                    _, w, h = shape
                    for rect in ((0, 0, w - 1, h - 1), (0, 0, h - 1, w - 1)):
                        edges = [d for d in range(4) if pads.pool_for(rect, d, sid, pads.habitat(sid, rect)) is not None]
                        self.assertGreaterEqual(len(edges), 3, (rect, edges))


class PenSpecies(unittest.TestCase):
    """A rundown or working zoo prebuilds pens, so its recipe must list a species some pen at that level holds: penguins
    only (no rundown pen holds them) or display-only species are rejected at $.species, not laid out with no pens."""

    def fixture(self, level, species):
        base = recipe.load(os.path.join(HERE, "fixtures", "recipes", "fixture-96-rundown.json"))
        return dataclasses.replace(base, level=level, species=tuple(species))

    def test_a_rundown_recipe_with_only_penguins_is_rejected_at_its_species(self):
        with self.assertRaises(recipe.RecipeError) as caught:
            fl.files(self.fixture("rundown", ["zoo.animal.humboldt_penguin"]))
        self.assertIn("$.species", str(caught.exception))

    def test_a_working_recipe_with_only_display_species_is_rejected_at_its_species(self):
        with self.assertRaises(recipe.RecipeError) as caught:
            fl.files(self.fixture("working", ["zoo.animal.aye_aye", "zoo.animal.chinchilla"]))
        self.assertIn("$.species", str(caught.exception))

    def test_penguins_alone_still_make_a_working_or_an_empty_zoo(self):
        for level in ("working", "empty"):
            with self.subTest(level=level):
                pens = json.loads(fl.files(self.fixture(level, ["zoo.animal.humboldt_penguin"]))["fixture-96-rundown.json"])["pens"]
                self.assertEqual(bool(pens), level == "working")


def fixture_recipe(name, **changes):
    return dataclasses.replace(recipe.load(os.path.join(HERE, "fixtures", "recipes", f"{name}.json")), **changes)


class Aquarium(unittest.TestCase):
    """D-3824: an aquarium species in a working recipe gets a prebuilt zoo.ride.aquarium with a tank for each of them
    (it counts against the houses cap); a species no exhibit at the level can hold, and that is not on the research list,
    is refused at $.species instead of being dropped."""

    TANKS = {"zoo.animal.clownfish": "reef", "zoo.animal.moon_jelly": "jellyfish",
             "zoo.animal.blacktip_reef_shark": "shark_tunnel", "zoo.animal.giant_pacific_octopus": "octopus_den"}

    def test_aquarium_species_get_a_prebuilt_aquarium(self):
        r = fixture_recipe("coast-aquarium-96")
        _, layout, _ = built_recipe(r)
        aquariums = [h for h in layout["houses"] if h["object"] == "zoo.ride.aquarium"]
        self.assertEqual(len(aquariums), 1)
        shown = {s["id"]: d["kind"] for d in aquariums[0]["displays"] for s in d["species"]}
        self.assertEqual(shown, self.TANKS)
        for display in aquariums[0]["displays"]:
            for row in display["species"]:
                self.assertGreaterEqual(row["count"], fs.properties(row["id"])["aquarium"]["groupMin"], row)
        self.assertIn("zoo.ride.aquarium", layout["research"]["steps"][1]["rides"]["invented"])
        self.assertLessEqual(len(layout["houses"]), placement.HOUSES[r.size])

    def test_the_aquarium_takes_a_house_slot_even_when_a_display_house_shows_more(self):
        """Five bird displays outnumber the aquarium's four tanks; both are still prebuilt."""
        r = fixture_recipe("coast-aquarium-96", species=fixture_recipe("coast-aquarium-96").species
                           + ("zoo.animal.tufted_puffin", "zoo.animal.inca_tern", "zoo.animal.scarlet_ibis",
                                    "zoo.animal.roseate_spoonbill", "zoo.animal.white_throated_bee_eater"))
        _, layout, _ = built_recipe(r)
        objects = [h["object"] for h in layout["houses"]]
        self.assertEqual(sorted(objects), ["zoo.ride.aquarium", "zoo.ride.house_bird"])

    def test_an_aquarium_species_no_aquarium_holds_is_refused_at_its_species(self):
        base = fixture_recipe("coast-aquarium-96")
        cases = {"a rundown zoo": dataclasses.replace(base, level="rundown"),
                 "an empty zoo": dataclasses.replace(base, level="empty")}
        for label, r in cases.items():
            with self.subTest(label):
                with self.assertRaises(recipe.RecipeError) as caught:
                    fl.files(r)
                self.assertIn("$.species", str(caught.exception))
                self.assertIn("zoo.animal.clownfish", str(caught.exception))

    def test_a_display_species_without_a_prebuilt_house_is_not_refused(self):
        """Its house is researched instead (D-3822), so a human can still build it."""
        placement.check_recipe(fixture_recipe("fixture-coast", level="empty"))

    def test_a_researched_tank_species_is_refused_at_its_research_entry(self):
        """Research never makes an aquarium available, so a tank species there needs a prebuilt display that can hold it."""
        base = fixture_recipe("coast-aquarium-96")
        for label, level, keep in (("a rundown zoo", "rundown", lambda s: not fs.is_aquarium(s)),
                                   ("a working zoo whose aquarium has no jellyfish tank", "working",
                                    lambda s: s != "zoo.animal.moon_jelly")):
            with self.subTest(label):
                r = dataclasses.replace(base, level=level, species=tuple(filter(keep, base.species)),
                                        research=(recipe.ResearchStep("animals", ("zoo.animal.moon_jelly",)),))
                with self.assertRaises(recipe.RecipeError) as caught:
                    placement.check_recipe(r)
                self.assertIn("$.research[0].animals[0]", str(caught.exception))

    def test_a_tank_species_its_tank_cannot_stock_is_refused_at_its_species(self):
        real = fs.properties

        def cramped(object_id):
            props = real(object_id)
            return dict(props, aquarium=dict(props["aquarium"], size=13)) if object_id == "zoo.animal.clownfish" else props

        with unittest.mock.patch.object(fs, "properties", cramped):
            with self.assertRaises(recipe.RecipeError) as caught:
                placement.check_recipe(fixture_recipe("coast-aquarium-96"))
        self.assertIn("$.species[0]", str(caught.exception))

    def test_a_tank_stocks_what_its_kind_temperature_and_capacity_allow(self):
        octopus, clown = "zoo.animal.giant_pacific_octopus", "zoo.animal.clownfish"
        self.assertTrue(fs.can_stock("octopus_den", 0, 0, octopus, 1))
        self.assertFalse(fs.can_stock("octopus_den", 0, 1, octopus, 1), "the den takes one octopus")
        self.assertFalse(fs.can_stock("octopus_den", 4, 0, octopus, 1), "the den's capacity is 4")
        self.assertFalse(fs.can_stock("shark_tunnel", 0, 0, clown, 2), "clownfish live in the reef")
        self.assertTrue(fs.can_stock("reef", 0, 0, clown, 2))
        self.assertFalse(fs.can_stock("reef", 22, 0, clown, 2), "a 24-unit reef holds 11 clownfish")


class HouseResearch(unittest.TestCase):
    """D-3822: a house the layout prebuilds starts invented; every other house that can hold a recipe or research species is
    researched, just before the first species it can house (HouseResearch.h's map); a house with no eligible species is left out."""

    HOUSES = {h: set(sp) for h, sp in fs.house_research()}

    def items(self, layout):
        """The research list after the two invented steps, flattened to (kind, id) in order."""
        return [(kind, i) for step in layout["research"]["steps"][2:] for kind, body in step.items() for i in body["uninvented"]]

    def check(self, r, layout):
        """The rule, applied to the recipe's species and the layout's prebuilt houses."""
        prebuilt = {h["object"] for h in layout["houses"]} - {fs.AQUARIUM}  # the aquarium is not a researched house
        invented = set(layout["research"]["steps"][1]["rides"]["invented"])
        self.assertEqual(invented & set(self.HOUSES), prebuilt, "only prebuilt houses start invented")
        items = self.items(layout)
        animals = [i for kind, i in items if kind == "animals"]
        for house, species in self.HOUSES.items():
            position = [n for n, item in enumerate(items) if item == ("rides", house)]
            first = next((n for n, (kind, i) in enumerate(items) if kind == "animals" and i in species), None)
            eligible = first is not None or bool(set(r.species) & species)
            if house in prebuilt or not eligible:
                self.assertEqual(position, [], f"{house} is {'prebuilt' if house in prebuilt else 'left out'}")
                continue
            self.assertEqual(len(position), 1, f"{house} is researched once")
            # nothing but other houses between it and its first species; a starting species' house precedes all species
            limit = first if first is not None else next((n for n, (kind, _) in enumerate(items) if kind == "animals"), len(items))
            self.assertTrue(all(items[n][1].startswith("zoo.ride.house_") for n in range(position[0], limit)),
                            f"{house} sits just before {'its first species' if first is not None else 'the research species'}")
        self.assertEqual(len(animals), len(set(animals)))

    def test_the_map_is_the_headers(self):
        self.assertEqual(list(self.HOUSES), ["zoo.ride.house_reptile", "zoo.ride.house_bird", "zoo.ride.house_jungle",
                                             "zoo.ride.house_small_mammal", "zoo.ride.house_nocturnal"])
        self.assertIn("zoo.animal.komodo_dragon", self.HOUSES["zoo.ride.house_reptile"])
        self.assertEqual([len(v) for v in self.HOUSES.values()], [7, 9, 11, 4, 6])

    def test_a_header_entry_that_does_not_parse_is_an_error_not_a_dropped_house(self):
        header = ('constexpr std::array<std::string_view, 1> kBirdHouseSpecies{ "zoo.animal.inca_tern" };\n'
                  'constexpr std::array<HouseResearchStep, %d> kHouseResearchOrder{ {\n%s} };\n')
        good = '    { "zoo.ride.house_bird", kBirdHouseSpecies },\n'
        odd = '    {"zoo.ride.house_bird",kBirdHouseSpecies},\n'  # no spaces: still parsed
        bad = '    { "zoo.ride.house_new", kNewHouseSpecies() },\n'  # a shape the parser does not know
        with tempfile.TemporaryDirectory() as tmp:
            def read(entries):
                path = os.path.join(tmp, "HouseResearch.h")
                with open(path, "w") as f:
                    f.write(header % (len(entries), "".join(entries)))
                return fs.house_research(path)
            self.assertEqual(read([odd]), [("zoo.ride.house_bird", ["zoo.animal.inca_tern"])])
            with self.assertRaises(ValueError):
                read([good, bad])

    def test_every_fixture_and_shipped_layout_follows_the_rule(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                self.check(r, layout)

    def recipe_with(self, research_ids, level="working", species=None):
        base = recipe.load(os.path.join(HERE, "fixtures", "recipes", "fixture-coast.json"))
        steps = tuple(recipe.ResearchStep("animals", (i,)) for i in research_ids)
        return dataclasses.replace(base, level=level, research=steps, species=tuple(species or base.species))

    def layout_of(self, r):
        return json.loads(fl.files(r)[f"{r.id}.json"])

    def test_a_house_is_researched_just_before_the_first_species_it_can_house(self):
        # coast's species include birds, so the bird house is prebuilt and invented; the later species pull the rest in
        r = self.recipe_with(["zoo.animal.polar_bear", "zoo.animal.blue_iguana", "zoo.animal.king_cobra",
                              "zoo.animal.aye_aye", "zoo.animal.chinchilla"])
        layout = self.layout_of(r)
        self.assertEqual({h["object"] for h in layout["houses"]}, {"zoo.ride.house_bird"})
        self.assertEqual([i for _, i in self.items(layout)], [
            "zoo.animal.polar_bear", "zoo.ride.house_reptile", "zoo.animal.blue_iguana", "zoo.animal.king_cobra",
            "zoo.ride.house_nocturnal", "zoo.animal.aye_aye", "zoo.ride.house_small_mammal", "zoo.animal.chinchilla"])
        self.check(r, layout)

    def test_a_house_holding_species_in_two_themes_goes_before_the_earlier_one(self):
        r = self.recipe_with(["zoo.animal.polar_bear", "zoo.animal.naked_mole_rat", "zoo.animal.aye_aye"])
        layout = self.layout_of(r)
        ids = [i for _, i in self.items(layout)]
        self.assertEqual(ids[:3], ["zoo.animal.polar_bear", "zoo.ride.house_small_mammal", "zoo.animal.naked_mole_rat"])
        self.check(r, layout)

    def test_a_house_for_a_starting_species_leads_the_research_list(self):
        # The jungle house holds the fosa, a recipe species: nothing to wait for, so it comes first.
        r = self.recipe_with(["zoo.animal.polar_bear"], level="empty", species=["zoo.animal.capybara", "zoo.animal.fosa"])
        layout = self.layout_of(r)
        self.assertEqual(layout["houses"], [])
        self.assertEqual(self.items(layout), [("rides", "zoo.ride.house_jungle"), ("animals", "zoo.animal.polar_bear")])
        self.check(r, layout)

    def test_a_house_with_no_eligible_species_is_left_out(self):
        r = self.recipe_with(["zoo.animal.polar_bear"], level="empty", species=["zoo.animal.capybara", "zoo.animal.otter"])
        layout = self.layout_of(r)
        self.assertEqual(self.items(layout), [("animals", "zoo.animal.polar_bear")])
        self.assertEqual(layout["research"]["steps"][1]["rides"]["invented"], list(fl.BASIC_RIDES))


class Network(unittest.TestCase):
    def test_no_walking_path_is_a_dead_end(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                self.assertEqual(deadends.dead_ends(layout, door_fronts), [])

    def test_every_pen_gate_and_stall_is_on_the_walking_network_from_the_entrance(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                network = in_park(layout)
                for pen in layout["pens"]:
                    self.assertIn(ahead(tuple(pen["gate"]["tile"]), pen["gate"]["edge"]), network, pen["rects"])
                for shop in layout["shops"]:
                    self.assertIn(ahead(tuple(shop["tile"]), shop["facing"]), network, shop)
                for house in layout["houses"]:
                    self.assertTrue(set(door_fronts(house)) & (network | run_tiles(layout["paths"], queue=True)))

    def test_guests_spawn_on_the_approach_path_outside_the_gate(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                walking = run_tiles(layout["paths"], queue=False)
                for spawn, e in zip(layout["peepSpawns"], layout["entrances"]):
                    outside = ahead(tuple(e["tile"]), {"south": "north", "north": "south", "east": "west",
                                                       "west": "east"}[e["facing"]])
                    self.assertIn(tuple(spawn["tile"]), walking)
                    self.assertIn(spawn["tile"], [list(t) for t in reach(outside, walking)])

    def test_paths_follow_the_loader_slope_rules(self):
        for r, layout, files in each():
            with self.subTest(fixture=r.id):
                grid, slopes, wet = settled(layout, files, r.id)
                for p in layout["paths"]:
                    (x0, y0), (x1, y1) = p["from"], p["to"]
                    along_x = y0 == y1 and x0 != x1
                    for t in run_tiles([p]):
                        kind = rt.classify_path(slopes[t])
                        self.assertIn(kind, ("flat", "alongX" if along_x else "alongY"), f"{t} in {p}")
                        self.assertNotIn(t, wet)
                for t in [tuple(s["tile"]) for s in layout["shops"]] + sorted(entrance_tiles(layout)) + \
                        [tuple(p["gate"]["tile"]) for p in layout["pens"]]:
                    self.assertFalse(slopes[t], f"{t} is not flat")

    def test_nothing_stands_on_water(self):
        for r, layout, files in each():
            with self.subTest(fixture=r.id):
                _, _, wet = settled(layout, files, r.id)
                self.assertFalse(occupied(layout) & wet)

    def test_the_generic_player_gets_expansion_plots_that_scale_with_the_map(self):
        for r, layout, files in each():
            with self.subTest(fixture=r.id):
                boxes = free_plots(layout, files, r.id)
                need = math.ceil(PLOT_SHARE * plots_needed(plot_land(layout, files, r.id)))
                self.assertGreaterEqual(len(boxes), need)
                self.assertGreaterEqual(sum(len(b) for b in boxes), need * FREE_PLOT * FREE_PLOT)

    def test_the_network_covers_the_buildable_land(self):
        for r, layout, files in each():
            with self.subTest(fixture=r.id):
                self.assertGreaterEqual(coverage(layout, files, r), COVERAGE)

    def test_bridges_clear_the_ground_and_land_on_flat_path(self):
        for r, layout, files in each():
            grid, slopes, wet = settled(layout, files, r.id)
            ground = run_tiles(layout["paths"])
            with self.subTest(fixture=r.id):
                self.assertEqual(deadends.orphan_landings(layout), [])
            for p in [p for p in layout["paths"] if "bridge" in p]:
                with self.subTest(fixture=r.id, deck=p["from"]):
                    deck = p["bridge"]["height"]
                    tiles = run_tiles([p], bridges=True)
                    for t in tiles:
                        top = max(rt.corner_heights(grid, slopes, t).values())
                        self.assertLessEqual(top, deck - ft.STEP, t)
                        self.assertNotIn(t, ground)
                    for w in layout["water"]:
                        if tiles & wet:
                            self.assertLessEqual(w["level"], deck - ft.STEP)
                    (x0, y0), (x1, y1) = p["from"], p["to"]
                    step = (1, 0) if y0 == y1 else (0, 1)
                    for landing in ((min(x0, x1) - step[0], min(y0, y1) - step[1]),
                                    (max(x0, x1) + step[0], max(y0, y1) + step[1])):
                        self.assertFalse(slopes[landing], landing)
                        self.assertEqual(grid[landing[1]][landing[0]], deck, landing)


class Pieces(unittest.TestCase):
    def test_every_shop_is_an_rct2_ride(self):
        for r, layout, _ in each():
            for shop in layout["shops"]:
                self.assertTrue(shop["object"].startswith("rct2.ride."), shop)

    def test_pen_area_is_within_the_level_band(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                if r.level == "empty":
                    self.assertEqual(layout["pens"], [])
                    continue
                lo, hi = BANDS[r.level]
                self.assertTrue(layout["pens"])
                for pen in layout["pens"]:
                    need = sum(fs.space(a["species"]) * a["count"] for a in pen["animals"])
                    self.assertTrue(lo <= len(pen_tiles(pen)) / need <= hi, (pen["rects"], need))

    def test_prebuilt_pens_scale_with_the_level_and_the_map(self):
        for r, layout, _ in each():
            if r.level == "empty":
                continue
            with self.subTest(fixture=r.id):
                lo, hi = PEN_COUNTS[(r.level, r.size)]
                self.assertTrue(lo <= len(layout["pens"]) <= hi, len(layout["pens"]))

    def test_working_stalls_spread_along_the_network(self):
        for r, layout, _ in each():
            if r.level != "working":
                continue
            with self.subTest(fixture=r.id):
                tiles = [tuple(s["tile"]) for s in layout["shops"]]
                self.assertGreaterEqual(len(tiles), 4)
                spread = max(abs(a[0] - b[0]) + abs(a[1] - b[1]) for a in tiles for b in tiles)
                self.assertGreaterEqual(spread, r.size // 3)

    def test_pens_hold_recipe_species_behind_a_strong_enough_fence(self):
        for r, layout, _ in each():
            for pen in layout["pens"]:
                for a in pen["animals"]:
                    self.assertIn(a["species"], r.species)
                    self.assertGreaterEqual(fs.barrier_strength(pen["barrier"]), fs.barrier_needed(a["species"]))

    def test_water_species_live_behind_glass_by_a_pool_on_the_gate_side(self):
        for r, layout, _ in each():
            for pen in layout["pens"]:
                if not any(fs.water_exhibit(a["species"]) for a in pen["animals"]):
                    self.assertNotIn("pool", pen)
                    continue
                with self.subTest(fixture=r.id, pen=pen["rects"]):
                    self.assertEqual(len(pen["rects"]), 1)
                    self.assertEqual(pen["pool"]["glass"], pen["gate"]["edge"])
                    x0, y0, x1, y1 = pen["rects"][0]
                    pool = set().union(*(rect_tiles(q) for q in pen["pool"]["rects"]))
                    self.assertTrue(pool <= rect_tiles((x0 + 1, y0 + 1, x1 - 1, y1 - 1)), "a pool keeps a tile in")
                    deep = min(fs.water_needs(a["species"])[0] for a in pen["animals"])
                    self.assertGreaterEqual(len(pool), deep)
                    gx, gy = ahead(tuple(pen["gate"]["tile"]), {"south": "north", "north": "south", "east": "west",
                                                                 "west": "east"}[pen["gate"]["edge"]])
                    self.assertIn((gx, gy), pool | rect_tiles(pen["rects"][0]))

    def test_empty_is_an_entrance_a_spine_and_a_closed_loop(self):
        for r, layout, files in each():
            if r.level != "empty":
                continue
            with self.subTest(fixture=r.id):
                self.assertEqual((layout["pens"], layout["houses"]), ([], []))
                self.assertEqual(layout["shops"], [])  # entrance, main path and staff budget only (D-3797)
                front = ahead(tuple(layout["entrances"][0]["tile"]), layout["entrances"][0]["facing"])
                self.assertTrue(level_stall_sites(layout, files, r.id, front, 12),
                                "no level stall site by the gate for the player's first stall")
                self.assertEqual(sum(layout["staff"].values()), 0)
                walking = in_park(layout)
                edges = sum(1 for (x, y) in walking for dx, dy in ((1, 0), (0, 1)) if (x + dx, y + dy) in walking)
                self.assertGreaterEqual(edges, len(walking), "the network has no closed loop")

    def test_rundown_has_sick_animals_dung_debt_a_vet_and_dated_stalls(self):
        for r, layout, _ in each():
            if r.level != "rundown":
                continue
            with self.subTest(fixture=r.id):
                states = [a["state"] for p in layout["pens"] for a in p["animals"]]
                self.assertTrue(states and any(s["ill"] >= 1 for s in states))
                self.assertTrue(all(p["dung"] > 0 for p in layout["pens"]))
                self.assertGreaterEqual(layout["staff"]["vets"], 1)
                self.assertTrue(1 <= len(layout["shops"]) <= 2)
                self.assertGreater(layout["finances"]["loan"], 0)

    def test_rundown_illness_is_survivable_for_thirty_days_without_a_player(self):
        """D-3800: a rundown zoo's sick animals stay sick but live. Untreated illness takes 3 health a needs update and
        never heals (Care.cpp), and the staff only reach the pens near the gate in time (the vet targeting trap), so: a
        third of the pens at most (at least one) hold an ill animal, they are the pens nearest the gate on foot, every
        animal starts at RUNDOWN_HEALTH or more, and there is a keeper for every two pens and a vet for every four."""
        for r, layout, _ in each():
            if r.level != "rundown":
                continue
            with self.subTest(fixture=r.id):
                pens = layout["pens"]
                ill = [i for i, p in enumerate(pens) if any(a["state"]["ill"] for a in p["animals"])]
                self.assertTrue(1 <= len(ill) <= math.ceil(len(pens) / 3), ill)
                self.assertTrue(all(a["state"]["ill"] <= 1 for p in pens for a in p["animals"]))
                self.assertTrue(all(RUNDOWN_HEALTH <= a["state"]["health"] < 255 for p in pens for a in p["animals"]))
                steps = walk_distances(layout)
                far = [steps.get(ahead(tuple(p["gate"]["tile"]), p["gate"]["edge"]), math.inf) for p in pens]
                self.assertLessEqual(max(far[i] for i in ill), min(d for i, d in enumerate(far) if i not in ill),
                                     "the sick pens are the ones nearest the gate")
                self.assertGreaterEqual(layout["staff"]["zookeepers"], math.ceil(len(pens) / 2))
                self.assertGreaterEqual(layout["staff"]["vets"], math.ceil(len(pens) / 4))

    def test_working_has_guests_pens_stalls_and_a_house_where_the_species_allow(self):
        for r, layout, _ in each():
            if r.level != "working":
                continue
            with self.subTest(fixture=r.id):
                self.assertGreater(layout["startingGuests"], 0)
                self.assertGreaterEqual(len(layout["pens"]), 2)
                self.assertGreaterEqual(len(layout["shops"]), 2)
                displays = [s for s in r.species if fs.is_display_only(s) or fs.is_aquarium(s)]
                self.assertEqual(bool(layout["houses"]), bool(displays))
                queue = run_tiles(layout["paths"], queue=True)
                for house in layout["houses"]:
                    self.assertIn(door_fronts(house)[0], queue)
                    shown = {d["species"][0]["id"] for d in house["displays"] if d.get("species")}
                    self.assertTrue(shown and shown <= set(displays))

    def test_every_animal_not_in_the_recipe_or_its_research_is_unloaded(self):
        """D-3796: the recipe's species are all a player can buy and its research list all research can bring, so every
        other animal is unloaded (a starter's `absent` species, D-3637): never bought, never researched."""
        catalog = {i for i in recipe.object_ids() if i.startswith("zoo.animal.")}
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                kept = set(r.species) | {i for s in r.research if s.kind == "animals" for i in s.ids}
                self.assertEqual(layout["unloadSpecies"], sorted(catalog - kept))

    def test_the_scenario_money_and_research_come_from_the_recipe(self):
        for r, layout, _ in each():
            with self.subTest(fixture=r.id):
                self.assertEqual(layout["scenario"]["name"], r.name)
                self.assertEqual(layout["scenario"]["details"], r.blurb)
                self.assertEqual(layout["scenario"]["category"], r.tier)
                self.assertEqual(layout["scenario"]["objective"], r.to_json()["objective"])
                self.assertEqual(layout["finances"], r.to_json()["money"])
                steps = layout["research"]["steps"]
                self.assertEqual(steps[0], {"animals": {"invented": list(r.species), "uninvented": []}})
                self.assertEqual(steps[2:], [{s.kind: {"invented": [], "uninvented": list(s.ids)}} for s in r.research])
                self.assertEqual(layout["map"], {"width": r.size, "height": r.size})


if __name__ == "__main__":
    unittest.main()
