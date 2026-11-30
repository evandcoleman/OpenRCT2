"""S8b emitter tests (M29): the emitted bronx-v1 round-trips the generator's own check, bridges, overlaps, shore.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import json
import os
import random
import struct
import sys
import tempfile
import types
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import bridges, emit, outlines, pens, terrain, track, validate, vegetation, water  # noqa: E402
from replica import paths as netpaths  # noqa: E402
from replica import park as parklib  # noqa: E402
from replica.tables import DIR_NAME, DIR_STEP, MOVED_FROM_V0, SIZE  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
COMMITTED = os.path.join(ROOT, "data", "zoo", "replica")
V0 = os.path.join(ROOT, "test", "tests", "testdata", "zoo", "layouts", "bronx-v0.json")
EDGE_OF_NAME = {name: edge for edge, name in DIR_NAME.items()}


def rect_tiles(rects):
    return {(x, y) for x0, y0, x1, y1 in rects for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}


def animals_of(pen):
    return sorted((a["species"], a["count"]) for a in pen.get("animals", []))


def read_png_gray(path):
    """Heights of an 8-bit greyscale PNG written by make_replica (filter 0 on every row)."""
    with open(path, "rb") as fh:
        data = fh.read()
    pos, idat, width, height = 8, b"", 0, 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            width, height = struct.unpack(">II", body[:8])
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    raw = zlib.decompress(idat)
    stride = width + 1
    return [list(raw[y * stride + 1:(y + 1) * stride]) for y in range(height)]


class Emitted(unittest.TestCase):
    """Builds bronx-v1 once, writes it to a scratch directory and checks it against the committed files and the rules."""

    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.out = cls.dir.name
        cls.park, cls.heights, _ = make_replica.build()
        make_replica.write(cls.out, cls.park, cls.heights)
        with open(os.path.join(cls.out, "bronx-v1.json")) as fh:
            cls.layout = json.load(fh)
        with open(V0) as fh:
            cls.v0 = json.load(fh)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_emitted_layout_round_trips_check(self):
        """Heights read back from the PNG, with the water rings read back from the JSON, settle to the terrain the generator's
        own check accepted: no problems, and nothing in the file drifts from what was checked."""
        park, heights = self.park, self.heights
        rows = read_png_gray(os.path.join(self.out, "bronx-v1-height.png"))
        hm = self.layout["terrain"]["heightmap"]
        low, high = hm["low"], hm["high"]
        # the engine reads pixel (x, y) as tile (y + 1, x + 1)
        read_back = {(py + 1, px + 1): low + (rows[py][px] * (high - low)) // 255 for py in range(SIZE - 2) for px in range(SIZE - 2)}
        self.assertEqual(read_back, {t: heights[t] for t in read_back})
        tiles_back = []
        for body in self.layout["water"]:
            self.assertTrue(body["shore"])
            tiles = set()
            for ring in body["polygons"]:
                tiles |= water.rasterise([tuple(v) for v in ring])
            tiles_back.append((frozenset(tiles), body["level"]))
        self.assertEqual(sorted((sorted(b.tiles), b.level) for b in park.bodies), sorted((sorted(t), lv) for t, lv in tiles_back))
        _, _, problems = validate.check(park, read_back)
        self.assertEqual(problems, [])

    def test_the_park_opens_with_a_starting_crowd_and_no_marketing(self):
        """D-3792, D-3793: bronx-v1 asks for 300 starting guests and starts no campaign."""
        self.assertEqual(self.layout["startingGuests"], 300)
        self.assertNotIn("marketing", self.layout)

    def test_no_water_body_has_a_diagonal_only_join(self):
        """Two wet tiles that meet only at a corner read as separate puddles, not a river: every diagonal pair of wet tiles of
        a body has at least one of the two tiles they share wet too."""
        for body in self.layout["water"]:
            tiles = set()
            for ring in body["polygons"]:
                tiles |= water.rasterise([tuple(v) for v in ring])
            for x, y in sorted(tiles):
                for dx, dy in ((1, 1), (1, -1)):
                    if (x + dx, y + dy) in tiles:
                        self.assertTrue((x + dx, y) in tiles or (x, y + dy) in tiles,
                                        f"water at {(x, y)} and {(x + dx, y + dy)} meets only at a corner")

    def test_the_bronx_zoo_is_a_real_park(self):
        """D-3802: category real, so the scenario list heads it "Real Zoos"."""
        with open(os.path.join(self.out, "bronx-v1.json")) as f:
            self.assertEqual(json.load(f)["scenario"]["category"], "real")

    def test_the_committed_files_are_what_the_generator_writes(self):
        """Also the determinism check: this run (a fresh process each time) reproduces the committed bytes."""
        for name in ("bronx-v1.json", "bronx-v1-height.png", "bronx-v1.todo.md"):
            with open(os.path.join(self.out, name), "rb") as a, open(os.path.join(COMMITTED, name), "rb") as b:
                self.assertEqual(a.read(), b.read(), f"{name} is stale: rerun tools/zoo-layout/make_replica.py")

    def test_every_v0_pen_sits_inside_one_v1_pen_with_the_same_animals(self):
        v1 = [(rect_tiles(p["rects"]), animals_of(p)) for p in self.layout["pens"]]
        self.assertEqual(len(self.v0["pens"]), 32)
        moved = {t for pid in MOVED_FROM_V0 for t in rect_tiles([self.park.piece(pid)["seed"]])}
        for old in self.v0["pens"]:
            tiles = rect_tiles(old["rects"])
            if tiles & moved:
                continue  # moved on purpose in M29b: test_moved_pens_keep_their_animals checks those
            touching = [(t, a) for t, a in v1 if t & tiles]
            self.assertEqual(len(touching), 1, f"the v0 pen at {old['rects'][0]} touches {len(touching)} v1 pens")
            grown, animals = touching[0]
            self.assertTrue(tiles <= grown, f"the v0 pen at {old['rects'][0]} is not inside its v1 pen")
            self.assertEqual(animals, animals_of(old), f"the v0 pen at {old['rects'][0]} changed its animals")

    def test_moved_pens_keep_their_animals(self):
        """A pen moved off its v0 rect (MOVED_FROM_V0) still holds the v0 animals; the v0 rect it left is no longer a pen."""
        for pid in MOVED_FROM_V0:
            seed = self.park.piece(pid)["seed"]
            old = [p for p in self.v0["pens"] if rect_tiles(p["rects"]) & rect_tiles([seed])]
            self.assertEqual(len(old), 1, f"{pid}: the moved rect should overlap exactly one v0 pen")
            pen = next(p for p in self.layout["pens"] if tuple(p["rects"][0]) == tuple(seed))
            self.assertEqual(animals_of(pen), animals_of(old[0]), pid)

    def test_every_v1_pen_is_one_closed_enclosure_with_a_gate_facing_a_path(self):
        path_tiles = {t for run in self.layout["paths"] if "bridge" not in run
                      for t in bridges.line(tuple(run["from"]), tuple(run["to"]))}
        for pen in self.layout["pens"]:
            gate = pen.get("gate")  # the walk-through net pen has a path through it, not a gate
            edge = (tuple(gate["tile"]), EDGE_OF_NAME[gate["edge"]]) if gate else None
            self.assertEqual(validate.enclosure_problems(str(pen["rects"][0]), rect_tiles(pen["rects"]), edge), [])
            if gate:
                dx, dy = DIR_STEP[edge[1]]
                self.assertIn((edge[0][0] + dx, edge[0][1] + dy), path_tiles, f"gate of the pen at {pen['rects'][0]} faces no path")

    def test_a_pen_with_a_hole_or_a_detached_part_is_not_one_enclosure(self):
        ring = {(x, y) for x in range(3) for y in range(3)} - {(1, 1)}
        self.assertTrue(any("short of one enclosure" in m for m in validate.enclosure_problems("ring", ring, None)))
        apart = {(0, 0), (1, 0), (5, 5)}
        self.assertTrue(any("not 4-connected" in m for m in validate.enclosure_problems("apart", apart, None)))
        block = {(x, y) for x in range(3) for y in range(2)}
        self.assertEqual(validate.enclosure_problems("block", block, ((0, 0), EDGE_OF_NAME["west"])), [])
        self.assertTrue(any("not on the fence" in m for m in validate.enclosure_problems("gate", block, ((1, 0), EDGE_OF_NAME["west"]))))

    def test_water_that_floods_a_path_shop_entrance_or_pen_is_a_problem(self):
        park = self.park
        body = park.bodies[0]
        wet = sorted(body.tiles - {t for d in park.decks for t in d.tiles})[0]
        grid = park.grid
        for what, change in (("a path", {"paths": set(park.paths) | {wet}}),
                             ("kiosk", {"shops": park.shops + [{"object": "x", "tile": wet}]}),
                             ("pen", {"pens": park.pens + [{"id": "wet-pen", "tiles": [wet]}]})):
            with self.subTest(what):
                problems = []
                validate.check_flooding(types.SimpleNamespace(**{**vars(park), **change}), grid, problems)
                self.assertEqual(len(problems), 1, problems)
                self.assertIn("floods", problems[0])
        clean = []
        validate.check_flooding(park, grid, clean)
        self.assertEqual(clean, [])

    def test_pen_scatter_plants_on_the_tiles_the_loader_leaves_free(self):
        """The loader's PlanPenScatter blocks the pool, a walk-through pen's path, the troughs, enrichment, ponds and the
        foliage it laid out, the gate, explicit scenery and water. The generator salts each pen's seed against its free
        tiles, so those must be exactly the tiles left: items land there, never on a blocked tile."""
        water_tiles = set()
        for body in self.layout["water"]:
            for ring in body["polygons"]:
                water_tiles |= water.rasterise([tuple(v) for v in ring])
        path_tiles = set()
        for run in self.layout["paths"]:
            (x0, y0), (x1, y1) = run["from"], run["to"]
            for i in range(max(abs(x1 - x0), abs(y1 - y0)) + 1):
                path_tiles.add((x0 + i * ((x1 > x0) - (x1 < x0)), y0 + i * ((y1 > y0) - (y1 < y0))))
        self.assertFalse(self.layout.get("scenery"), "explicit scenery would block scatter too: model it in free_tiles")
        ride_tiles = set()  # HabitatAvoidTiles: every ride's track, entrance and exit (M30)
        for ride in self.layout.get("rides", []):
            spec = ride["track"]
            start = track.Cursor(tuple(spec["start"]), {n: d for d, n in DIR_NAME.items()}[spec["direction"]], spec["z"])
            ride_tiles |= {t for p in track.trace(spec["pieces"], start).placements for t in p.footprint}
            ride_tiles |= {tuple(ride["entrance"]), tuple(ride["exit"])}
        checked = 0
        for entry, pen in zip(self.layout["pens"], self.park.pens):
            if "scatter" not in entry:
                continue
            tiles = set(rect_tiles(entry["rects"]))
            free = set(self.park.free_tiles(pen))
            blocked = {tuple(entry["gate"]["tile"])} | water_tiles | (path_tiles & tiles) | set(self.park.laid_out_foliage(pen, self.park.slopes))
            blocked |= set(parklib.fixture_tiles(entry["rects"][0], pen["habitat"]))
            blocked |= set(rect_tiles(entry.get("pool", {}).get("rects", []))) | (ride_tiles & tiles)
            where = f"the pen at {entry['rects'][0]}"
            self.assertEqual(free, tiles - blocked, f"{where}: free tiles differ from what the loader leaves")
            planted = set(vegetation.scatter_chosen(sorted(tiles, key=lambda t: (t[1], t[0])), entry["scatter"]["density"],
                                                     entry["scatter"]["seed"])) & free
            self.assertGreaterEqual(len(planted), min(vegetation.MIN_PEN_ITEMS, len(free)), f"{where} would stay bare")
            checked += 1
        self.assertGreater(checked, 20)

    def test_a_pen_no_seed_can_plant_is_a_problem_not_a_silent_last_seed(self):
        pen = {"id": "unplantable", "tiles": [(1, 1), (2, 1)]}
        with self.assertRaises(vegetation.ScatterProblem):
            vegetation.pen_scatter(pen, [(9, 9)])  # a free tile outside the pen: no seed can ever pick it

    def test_pens_are_disjoint_and_within_the_engine_limits(self):
        seen = {}
        for i, pen in enumerate(self.layout["pens"]):
            tiles = {(x, y) for x0, y0, x1, y1 in pen["rects"] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}
            self.assertLessEqual(len(tiles), 1024, i)
            for r in pen["rects"]:
                self.assertLessEqual(max(r[2] - r[0], r[3] - r[1]) + 1, 32)
            self.assertTrue(tiles.isdisjoint(seen), f"pen {i} overlaps another")
            seen.update({t: i for t in tiles})

    def test_wild_asia_and_bison_reach_their_acreage(self):
        park = self.park
        got = {z["id"]: z["share"] for z in make_replica.zone_stats(park)}
        self.assertGreaterEqual(got[28], 0.85)
        self.assertGreaterEqual(got[29], 0.85)

    def test_bridges_are_straight_decks_over_water_with_landings(self):
        decks = [p for p in self.layout["paths"] if "bridge" in p]
        self.assertGreaterEqual(len(decks), 2)
        park = self.park
        for d in park.decks:
            self.assertTrue(d.start[0] == d.end[0] or d.start[1] == d.end[1])
            self.assertTrue(set(d.wet) & set(water.all_wet(park.bodies)))
            self.assertEqual(d.height, d.level + bridges.HEADROOM)
            self.assertTrue(set(d.tiles).isdisjoint(park.paths), "a deck tile must not also be a ground path")
            for landing in d.landings:
                self.assertIn(landing, park.paths)

    def test_hand_bridge_is_the_wild_asia_approach_with_a_far_bank_loop(self):
        park = self.park
        hand = [d for d in park.decks if d.is_hand]
        self.assertEqual([d.name for d in hand], ["Wild Asia approach"])
        deck = hand[0]
        near, far = deck.landings
        along_x = deck.start[1] == deck.end[1]
        out = ((1 if far[0] > near[0] else -1), 0) if along_x else (0, (1 if far[1] > near[1] else -1))
        side = (0, 1) if along_x else (1, 0)
        side_of = parklib.LOOP_SIDE
        rings = []
        for sign in (1, -1):  # the loop is a square ring that starts one tile past the far landing, on either side of the line
            corner = (far[0] + out[0], far[1] + out[1])
            rings.append({(corner[0] + out[0] * i + side[0] * sign * j, corner[1] + out[1] * i + side[1] * sign * j)
                          for i in range(side_of + 1) for j in range(side_of + 1) if i in (0, side_of) or j in (0, side_of)})
        built = [ring for ring in rings if ring <= park.paths]
        self.assertEqual(len(built), 1, "exactly one far-bank loop is built")
        for t in built[0]:
            self.assertGreater((t[0] - far[0]) * out[0] + (t[1] - far[1]) * out[1], 0, f"{t} is not beyond the landing")
            self.assertNotIn(t, park.wet)
        self.assertEqual(len(built[0]), 4 * side_of, "a ring")
        entry = next(p for p in self.layout["paths"] if p.get("bridge") and tuple(p["from"]) == deck.start)
        self.assertEqual(entry["bridge"]["height"], deck.height)

    def test_overlapping_zone_boxes_go_to_the_smaller_zone(self):
        raw = {1: frozenset({(0, 0), (1, 0), (2, 0)}), 2: frozenset({(2, 0), (3, 0), (4, 0), (5, 0)})}
        zones = [outlines.Zone(1, "small", (0, 0, 3, 1)), outlines.Zone(2, "big", (2, 0, 6, 1))]
        order = pens.claim_order(zones, lambda z: len(raw[z.id]))
        got = pens.resolve_overlaps(raw, order)
        self.assertEqual(got[1], raw[1])
        self.assertEqual(got[2], frozenset({(3, 0), (4, 0), (5, 0)}))

    def test_real_zone_boxes_are_disjoint_after_resolution(self):
        zones = outlines.ZONES
        raw = {z.id: frozenset().union(*(r.tiles for r in outlines.zone_regions()[z.id])) for z in zones}
        got = pens.resolve_overlaps(raw, pens.claim_order(zones, outlines.source_tiles))
        seen = set()
        for tiles in got.values():
            self.assertTrue(tiles.isdisjoint(seen))
            seen |= tiles
        congo, plains = got[24], got[25]
        self.assertTrue((raw[24] & raw[25]) <= congo, "Congo (smaller) keeps the contested tiles")
        self.assertTrue((raw[24] & raw[25]).isdisjoint(plains))


class CornerJoins(unittest.TestCase):
    ground = staticmethod(lambda t: 0)

    def test_a_corner_join_closes_on_a_tile_that_may_flood(self):
        joined = water.join_corners({(5, 5), (6, 6)}, self.ground, keep_dry={(6, 5)})
        self.assertEqual(joined, {(5, 5), (6, 6), (5, 6)})

    def test_a_corner_join_never_floods_a_kept_dry_tile(self):
        """The generator passes the footway ring (`no_widen`) as keep-dry, so a bank path keeps its ground."""
        tiles = {(5, 5), (6, 6)}
        self.assertEqual(water.join_corners(tiles, self.ground, keep_dry={(6, 5), (5, 6)}), tiles)


class Shore(unittest.TestCase):
    def test_shore_rings_dig_the_water_and_cap_the_banks(self):
        grid = [[40] * SIZE for _ in range(SIZE)]
        wet = {(10, 10), (11, 10)}
        out = terrain.shore_rings(grid, wet, 20)
        self.assertEqual(out[10][10], 18)  # bed one step under the level
        self.assertEqual(out[9][10], 20)  # ring 1: the level
        self.assertEqual(out[8][10], 22)  # ring 2: one step up
        self.assertEqual(out[7][10], 24)  # ring 3
        self.assertEqual(out[20][30], 40)  # far ground untouched

    def test_polygon_rings_rasterise_back_to_the_tiles(self):
        rng = random.Random(7)
        for _ in range(20):
            tiles = {(rng.randrange(5, 40), rng.randrange(5, 40)) for _ in range(120)}
            tiles = water.fill_holes(tiles)
            back = set()
            for ring in water.polygon_rings(tiles):
                back |= water.rasterise(ring)
            self.assertEqual(back, set(tiles))


class Crossing(unittest.TestCase):
    def setUp(self):
        self.body = water.Body("river", 10, frozenset((x, y) for x in (20, 21) for y in range(0, 60)))
        self.wet = self.body.tiles
        self.near = bridges.near_water(self.wet, 2)

    def test_straight_deck_is_the_wet_run_plus_two_banks_each_side(self):
        deck = bridges.plan_crossing("x", self.body, (20, 30), self.wet, set(), self.near)
        self.assertEqual((deck.start, deck.end), ((18, 30), (23, 30)))
        self.assertEqual(deck.height, 14)
        self.assertEqual(deck.landings, ((17, 30), (24, 30)))
        self.assertEqual(deck.wet, ((20, 30), (21, 30)))

    def test_blocked_tiles_move_the_deck_to_another_line(self):
        deck = bridges.plan_crossing("x", self.body, (20, 30), self.wet, {(18, 30)}, self.near)
        self.assertNotEqual(deck.start[1], 30)

    def test_the_network_never_uses_blocked_tiles(self):
        blocked = {(x, y) for x in range(8, 12) for y in range(8, 12)}
        line = [[(2.0, 10.0), (20.0, 10.0)]]
        net = netpaths.build_network(line, set(), set(), [(2, 10), (20, 10)], set(), blocked=blocked)
        self.assertTrue(net.tiles.isdisjoint(blocked))
        self.assertIn((2, 10), net.tiles)
        self.assertIn((20, 10), net.tiles)


if __name__ == "__main__":
    unittest.main()
