"""M31 S5: fictional zoo layouts (fictional/layout.py) for the 8 fixture recipes in tests/fixtures/recipes, one per terrain
style, the levels rotated. Every check reads the emitted layout and its heightmap, as the loader would.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import glob
import math
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, "..")
sys.path.insert(0, TOOLS)

from fictional import layout as fl, recipe, species as fs  # noqa: E402
from fictional import sweep, terrain as ft  # noqa: E402
from replica import deadends, terrain as rt, water  # noqa: E402
from replica.access import door_geometry  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
COMMITTED = os.path.join(ROOT, "test", "tests", "testdata", "zoo", "layouts", "pack")
FIXTURES = sorted(glob.glob(os.path.join(HERE, "fixtures", "recipes", "*.json")))
FACING = {"west": 0, "south": 1, "east": 2, "north": 3}
STEP = {"west": (-1, 0), "south": (0, 1), "east": (1, 0), "north": (0, -1)}
N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
BANDS = {"rundown": (0.60, 0.75), "working": (1.0, 1.5)}  # pen tiles over the animals' space (D-3804; working is roomy)
FREE_PLOT = 6
# prebuilt pens per level and map size (the fix round's brief: a real small zoo when working, a run-down one when rundown)
PEN_COUNTS = {("working", 64): (5, 8), ("working", 96): (8, 14), ("rundown", 64): (3, 6), ("rundown", 96): (4, 9)}
COVERAGE = 0.6  # the brief's 50-70%: of the buildable land within size // 8 tiles of a walking path


PLOT_SHARE = 0.9  # "at least about" the target: a map may fall a plot short where hills squeeze the network
PLOT_LAND = 350  # buildable land tiles per expansion plot (Evan's call: the target scales with land, not the map)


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


def built(path):
    if path not in _cache:
        r = recipe.load(path)
        files = fl.files(r)
        _cache[path] = (r, json.loads(files[f"{r.id}.json"]), files)
    return _cache[path]


def each():
    for path in FIXTURES:
        yield built(path)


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
            self.assertEqual(sum(r.level == level for r in recipes if r.size == 96), 1, level)

    def test_the_committed_layouts_match_a_fresh_build(self):
        for r, _, files in each():
            for name, data in files.items():
                with self.subTest(file=name):
                    with open(os.path.join(COMMITTED, name), "rb") as f:
                        self.assertEqual(f.read(), data, f"{name} is stale: rerun tools/zoo-layout/make_fictional.py --fixtures")

    def test_the_output_is_the_same_under_any_hash_seed(self):
        picks = [p for p in FIXTURES if any(s in p for s in ("forest", "delta"))]
        outs = []
        for hashseed in ("1", "2"):
            with tempfile.TemporaryDirectory() as out:
                env = dict(os.environ, PYTHONHASHSEED=hashseed)
                subprocess.run([sys.executable, "-I", os.path.join(TOOLS, "make_fictional.py"), *picks, out], env=env,
                               check=True, capture_output=True)
                outs.append({n: read_file(os.path.join(out, n)) for n in sorted(os.listdir(out))})
        self.assertEqual(outs[0], outs[1])
        self.assertEqual(len(outs[0]), 4)


SWEEP_SEEDS = (101, 202, 303)  # a fixed sample: the levels go in turn, so each style meets all three at each size
SWEEP_JOBS = min(8, os.cpu_count() or 1)


class Seeds(unittest.TestCase):
    def test_every_style_and_size_builds_from_a_sample_of_seeds(self):
        cases = [(st, sz, sd) for st in ft.STYLES for sz in ft.SIZES for sd in SWEEP_SEEDS]
        failed = [r for r in sweep.sweep(cases, SWEEP_JOBS) if r[3] is None]
        self.assertEqual(failed, [], "a valid recipe seed must always lay out (layout.laid_out re-draws before failing)")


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
                land = buildable(layout, files, r.id)
                reach_ = r.size // 8
                near = {(x + dx, y + dy) for x, y in in_park(layout) for dy in range(-reach_, reach_ + 1)
                        for dx in range(-reach_, reach_ + 1)}
                self.assertGreaterEqual(len(land & near) / len(land), COVERAGE)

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
        for r, layout, _ in each():
            if r.level != "empty":
                continue
            with self.subTest(fixture=r.id):
                self.assertEqual((layout["pens"], layout["houses"]), ([], []))
                self.assertTrue(1 <= len(layout["shops"]) <= 2)
                front = ahead(tuple(layout["entrances"][0]["tile"]), layout["entrances"][0]["facing"])
                for shop in layout["shops"]:
                    self.assertLessEqual(abs(shop["tile"][0] - front[0]) + abs(shop["tile"][1] - front[1]), 12, shop)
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
                self.assertTrue(states and all(s["ill"] >= 1 and s["health"] >= 150 for s in states))
                self.assertTrue(all(p["dung"] > 0 for p in layout["pens"]))
                self.assertGreaterEqual(layout["staff"]["vets"], 1)
                self.assertTrue(1 <= len(layout["shops"]) <= 2)
                self.assertGreater(layout["finances"]["loan"], 0)

    def test_working_has_guests_pens_stalls_and_a_house_where_the_species_allow(self):
        for r, layout, _ in each():
            if r.level != "working":
                continue
            with self.subTest(fixture=r.id):
                self.assertGreater(layout["startingGuests"], 0)
                self.assertGreaterEqual(len(layout["pens"]), 2)
                self.assertGreaterEqual(len(layout["shops"]), 2)
                displays = [s for s in r.species if fs.is_display_only(s)]
                self.assertEqual(bool(layout["houses"]), bool(displays))
                queue = run_tiles(layout["paths"], queue=True)
                for house in layout["houses"]:
                    self.assertIn(door_fronts(house)[0], queue)
                    shown = {d["species"][0]["id"] for d in house["displays"] if d.get("species")}
                    self.assertTrue(shown and shown <= set(displays))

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
