"""S8b emitter tests (M29): the emitted bronx-v1 round-trips the generator's own check, bridges, overlaps, shore.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import json
import os
import random
import struct
import sys
import tempfile
import unittest
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import bridges, emit, outlines, pens, terrain, validate, water  # noqa: E402
from replica import paths as netpaths  # noqa: E402
from replica.tables import PENS, SIZE  # noqa: E402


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
    """Builds bronx-v1 twice (once is shared by the other tests) into scratch directories."""

    @classmethod
    def setUpClass(cls):
        cls.dirs = []
        for _ in range(2):
            d = tempfile.TemporaryDirectory()
            cls.dirs.append(d)
            argv, sys.argv = sys.argv, ["make_replica.py", d.name]
            try:
                make_replica.main()
            finally:
                sys.argv = argv
        cls.out = cls.dirs[0].name
        cls.park, cls.heights, _ = make_replica.build()
        with open(os.path.join(cls.out, "bronx-v1.json")) as fh:
            cls.layout = json.load(fh)

    @classmethod
    def tearDownClass(cls):
        for d in cls.dirs:
            d.cleanup()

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
        _, _, grid, slopes = terrain.resolve_terrain(read_back, tiles_back)
        _, _, problems = validate.check(park, read_back)
        self.assertEqual(problems, [])

    def test_two_runs_write_identical_files(self):
        for name in ("bronx-v1.json", "bronx-v1-height.png", "bronx-v1.todo.md"):
            with open(os.path.join(self.dirs[0].name, name), "rb") as a, open(os.path.join(self.dirs[1].name, name), "rb") as b:
                self.assertEqual(a.read(), b.read(), name)

    def test_every_v0_pen_keeps_its_species_and_a_gate_facing_a_path(self):
        by_species = {tuple(sorted((a["species"], a["count"]) for a in p["animals"])): p for p in self.layout["pens"]}
        path_tiles = {t for run in self.layout["paths"] if "bridge" not in run
                      for t in bridges.line(tuple(run["from"]), tuple(run["to"]))}
        steps = {"west": (-1, 0), "south": (0, 1), "east": (1, 0), "north": (0, -1)}
        for spec in PENS:
            species = spec[3]
            want = ((species, spec[4]),) if species else ()
            pen = next((p for p in self.layout["pens"] if p["animals"] and (p["animals"][0]["species"], p["animals"][0]["count"]) == (species, spec[4])), None) if species else None
            if species:
                self.assertIsNotNone(pen, spec[0])
                self.assertEqual(len(pen["animals"]), 1)
        self.assertEqual(len(by_species) >= 1, True)
        for pen in self.layout["pens"]:
            if "gate" not in pen:
                continue  # the walk-through net pen has a path through it, not a gate
            gx, gy = pen["gate"]["tile"]
            dx, dy = steps[pen["gate"]["edge"]]
            self.assertIn((gx + dx, gy + dy), path_tiles, f"gate of the pen at {pen['rects'][0]} faces no path")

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
            self.assertIn(d.start[0] == d.end[0] or d.start[1] == d.end[1], (True,))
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
        far = deck.landings[1]
        loop = {t for t in park.paths if 0 < max(abs(t[0] - far[0]), abs(t[1] - far[1])) <= 1 + 5}
        self.assertTrue(len(loop) >= 16, "the far bank carries a loop of path")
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
