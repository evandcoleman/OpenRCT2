"""M31 S4: procedural terrain for the fictional zoos (fictional/terrain.py). One invariant test per style, every style resolves
under the loader's own rules (replica/terrain.resolve_terrain), output is the same under any hash seed, every style keeps
its floor of flat, dry, buildable land and highland stays under the build ceiling.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import json
import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, ROOT)

from fictional import terrain as ft  # noqa: E402
from replica import terrain as rt  # noqa: E402

SEEDS = (1, 2, 3)
SIZE = 64
N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
N8 = tuple((dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy)

_cache = {}


def built(style, seed, size=SIZE):
    """(terrain, settled grid, slopes, wet tiles, water level or None), generated once per test run."""
    key = (style, seed, size)
    if key not in _cache:
        t = ft.generate(style, size, seed)
        _, _, grid, slopes = rt.resolve_terrain(t.heights, t.water, size)
        wet = set().union(*(tiles for tiles, _ in t.water)) if t.water else set()
        levels = {level for _, level in t.water}
        _cache[key] = (t, grid, slopes, wet, levels.pop() if len(levels) == 1 else None)
    return _cache[key]


def component(start, tiles):
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for dx, dy in N4:
            n = (x + dx, y + dy)
            if n in tiles and n not in seen:
                seen.add(n)
                todo.append(n)
    return seen


def buildable(grid, slopes, wet, size):
    """Flat, dry ground two tiles in from the edge, not on a shore and under the build ceiling: what a pen or path takes."""
    out = set()
    for y in range(2, size - 2):
        for x in range(2, size - 2):
            t = (x, y)
            if t in wet or any((x + dx, y + dy) in wet for dx, dy in N8):
                continue
            if not slopes[t] and grid[y][x] <= ft.BUILD_CEILING:
                out.add(t)
    return out


def interior_heights(grid, size):
    return [grid[y][x] for y in range(1, size - 1) for x in range(1, size - 1)]


def border(size):
    return [(x, 0) for x in range(size)], [(x, size - 1) for x in range(size)], \
        [(0, y) for y in range(size)], [(size - 1, y) for y in range(size)]


def enclosed_land(wet, size):
    """The dry 4-connected pieces that touch no map edge and hold at least a 3x3: in a delta, the land between two channels
    and the sea (two channels from one trunk enclose one piece, three enclose two)."""
    dry = {(x, y) for y in range(size) for x in range(size)} - wet
    pieces, seen = [], set()
    for t in sorted(dry):
        if t in seen:
            continue
        piece = component(t, dry)
        seen |= piece
        if len(piece) >= 9 and not any(x in (0, size - 1) or y in (0, size - 1) for x, y in piece):
            pieces.append(piece)
    return pieces


# the sweep: every style at every size over seeds sampled across the seed range (generate raises TerrainProblem on a broken
# invariant or floor); sized to the suite's budget, about 5 s
SWEEP = {64: tuple(1 + 997 * k for k in range(10)), 96: (5, 2003, 40009), 128: (7, 30011)}


class EveryStyle(unittest.TestCase):
    def test_the_styles_are_the_spec_list(self):
        self.assertEqual(ft.STYLES, ("meadow", "valley-river", "forest", "coast", "island", "quarry", "highland", "delta"))

    def test_every_style_resolves_under_the_loader_rules(self):
        for style in ft.STYLES:
            with self.subTest(style=style):
                t, grid, _, wet, _ = built(style, 1)
                self.assertEqual(set(t.heights), {(x, y) for y in range(SIZE) for x in range(SIZE)})
                for (tiles, level) in t.water:
                    bed = rt.clamp_even(level - rt.BED_DEPTH)
                    for x, y in tiles:
                        if rt.is_interior((x, y), SIZE):
                            self.assertEqual(grid[y][x], bed, f"wet {(x, y)} is not dug to the bed")
                for h in interior_heights(grid, SIZE):
                    self.assertTrue(rt.MIN_LAND <= h <= rt.MAX_LAND and h % 2 == 0, h)
                dry = [grid[y][x] for y in range(1, SIZE - 1) for x in range(1, SIZE - 1) if (x, y) not in wet]
                if t.water:
                    self.assertGreaterEqual(min(dry), min(level for _, level in t.water), "dry land under the water surface")

    def test_every_style_keeps_its_floor_of_buildable_land(self):
        for style in ft.STYLES:
            for seed in SEEDS:
                with self.subTest(style=style, seed=seed):
                    t, grid, slopes, wet, _ = built(style, seed)
                    share = len(buildable(grid, slopes, wet, SIZE)) / (SIZE - 4) ** 2
                    self.assertGreaterEqual(share, ft.FLOORS[style])

    def test_plots_are_disjoint_rects_of_buildable_land(self):
        for style in ft.STYLES:
            with self.subTest(style=style):
                t, grid, slopes, wet, _ = built(style, 1)
                land = buildable(grid, slopes, wet, SIZE)
                self.assertTrue(t.plots)
                seen = set()
                for x0, y0, x1, y1 in t.plots:
                    self.assertGreaterEqual(min(x1 - x0, y1 - y0) + 1, ft.PLOT_MIN)
                    tiles = {(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}
                    self.assertLessEqual(tiles, land)
                    self.assertFalse(tiles & seen)
                    seen |= tiles
                big = max((x1 - x0 + 1) * (y1 - y0 + 1) for x0, y0, x1, y1 in t.plots)
                self.assertGreaterEqual(big, 64, "no plot holds an 8x8 pen")

    def test_the_north_edge_has_dry_ground_for_the_entrance(self):
        for style in ft.STYLES:
            for seed in SEEDS:
                with self.subTest(style=style, seed=seed):
                    _, _, _, wet, _ = built(style, seed)
                    north = [(x, 0) not in wet and (x, 1) not in wet for x in range(SIZE)]
                    best = max(len(r) for r in "".join("1" if f else "0" for f in north).split("0"))
                    self.assertGreaterEqual(best, 3)

    def test_the_same_seed_gives_the_same_terrain_and_another_seed_another(self):
        for style in ft.STYLES:
            with self.subTest(style=style):
                self.assertEqual(ft.generate(style, SIZE, 1), built(style, 1)[0])
                self.assertNotEqual(ft.generate(style, SIZE, 2).heights, built(style, 1)[0].heights)

    def test_the_output_is_the_same_under_any_hash_seed(self):
        script = ("import json, sys; sys.path.insert(0, sys.argv[1]); from fictional import terrain as ft; "
                  "print(json.dumps([ft.to_json(ft.generate(s, 64, 7)) for s in ft.STYLES], sort_keys=True))")
        outs = []
        for hashseed in ("1", "2"):
            env = dict(os.environ, PYTHONHASHSEED=hashseed)
            outs.append(subprocess.run([sys.executable, "-c", script, ROOT], env=env, check=True, capture_output=True).stdout)
        self.assertEqual(outs[0], outs[1])
        self.assertGreater(len(outs[0]), 1000)

    def test_an_unknown_style_or_size_is_refused(self):
        with self.assertRaises(ValueError):
            ft.generate("swamp", SIZE, 1)
        with self.assertRaises(ValueError):
            ft.generate("meadow", 100, 1)

    def test_a_broken_invariant_is_caught(self):
        t = ft.generate("meadow", SIZE, 1)
        flooded = t._replace(water=((frozenset({(10, 10)}), 10),))
        self.assertTrue(ft.problems("meadow", flooded, SIZE))

    def test_every_style_holds_over_the_seed_sweep_at_every_size(self):
        for size, seeds in SWEEP.items():
            for style in ft.STYLES:
                for seed in seeds:
                    with self.subTest(style=style, size=size, seed=seed):
                        try:
                            ft.generate(style, size, seed)
                        except ft.TerrainProblem as problem:
                            self.fail(str(problem))

    def test_the_large_maps_keep_their_floors(self):
        for style, size in (("delta", 128), ("highland", 96)):
            with self.subTest(style=style, size=size):
                t, grid, slopes, wet, _ = built(style, 1, size)
                self.assertFalse(ft.problems(style, t, size))
                self.assertGreaterEqual(len(buildable(grid, slopes, wet, size)) / (size - 4) ** 2, ft.FLOORS[style])


class Invariants(unittest.TestCase):
    def each(self):
        for seed in SEEDS:
            yield seed

    def test_meadow_is_low_rolling_dry_ground(self):
        for seed in self.each():
            t, grid, _, _, _ = built("meadow", seed)
            heights = interior_heights(grid, SIZE)
            self.assertFalse(t.water)
            self.assertLessEqual(max(heights) - min(heights), 8, seed)

    def test_valley_river_runs_edge_to_edge_down_a_valley_with_a_one_wide_crossing(self):
        for seed in self.each():
            t, grid, _, wet, level = built("valley-river", seed)
            self.assertEqual(len(t.water), 1)
            west = [(0, y) for y in range(SIZE) if (0, y) in wet]
            self.assertTrue(west, seed)
            self.assertTrue(any(x == SIZE - 1 for x, _ in component(west[0], wet)), f"seed {seed}: the river stops short")
            widths = [sum((x, y) in wet for y in range(SIZE)) for x in range(2, SIZE - 2)]
            self.assertIn(1, widths, f"seed {seed}: no one-tile crossing")
            for x in range(SIZE):
                column = [(x, y) in wet for y in range(SIZE)]
                self.assertFalse(column[0] or column[-1], f"seed {seed}: the river reaches the north or south edge")
            sides = [grid[y][x] for x in range(1, SIZE - 1) for y in (1, SIZE - 2)]
            self.assertGreater(sum(sides) / len(sides), level + 8, f"seed {seed}: the valley sides are not high")

    def test_forest_is_rolling_dry_ground(self):
        for seed in self.each():
            t, grid, _, _, _ = built("forest", seed)
            heights = interior_heights(grid, SIZE)
            self.assertFalse(t.water)
            self.assertTrue(4 <= max(heights) - min(heights) <= 16, (seed, max(heights) - min(heights)))

    def test_coast_meets_the_sea_on_the_south_edge_over_a_beach(self):
        for seed in self.each():
            t, grid, _, wet, level = built("coast", seed)
            self.assertEqual(len(t.water), 1)
            north, south, _, _ = border(SIZE)
            self.assertTrue(all(tile in wet for tile in south), seed)
            self.assertFalse(any(tile in wet for tile in north), seed)
            beach = {(x + dx, y + dy) for x, y in wet for dx, dy in N8} - wet
            for x, y in beach:
                if rt.is_interior((x, y), SIZE):
                    self.assertEqual(grid[y][x], level, f"seed {seed}: the shore at {(x, y)} is not beach")

    def test_island_is_ringed_by_water_but_for_its_causeway(self):
        for seed in self.each():
            t, grid, _, wet, _ = built("island", seed)
            edges = [tile for side in border(SIZE) for tile in side]
            dry_edge = sorted({tile for tile in edges if tile not in wet})
            self.assertEqual(len(dry_edge), ft.CAUSEWAY_WIDTH, seed)
            self.assertTrue(all(y == 0 for _, y in dry_edge), seed)
            self.assertEqual([x for x, _ in dry_edge], list(range(dry_edge[0][0], dry_edge[0][0] + ft.CAUSEWAY_WIDTH)))
            dry = {(x, y) for y in range(SIZE) for x in range(SIZE)} - wet
            self.assertEqual(component(dry_edge[0], dry), dry, f"seed {seed}: land not joined to the causeway")
            self.assertGreater(len(dry), SIZE * SIZE // 6, seed)

    def test_quarry_is_a_stepped_pit_with_a_flat_floor(self):
        for seed in self.each():
            t, grid, slopes, _, _ = built("quarry", seed)
            self.assertFalse(t.water)
            floor = min(interior_heights(grid, SIZE))
            low = {(x, y) for y in range(1, SIZE - 1) for x in range(1, SIZE - 1) if grid[y][x] == floor}
            self.assertGreaterEqual(len(low), 36, seed)
            self.assertEqual(component(min(low), low), low, f"seed {seed}: the floor is in pieces")
            cx, cy = sum(x for x, _ in low) / len(low), sum(y for _, y in low) / len(low)
            self.assertTrue(abs(cx - SIZE / 2) < SIZE / 6 and abs(cy - SIZE / 2) < SIZE / 6, f"seed {seed}: the pit is off centre")
            flat_levels = {}
            for (x, y), s in slopes.items():
                if not s:
                    flat_levels[grid[y][x]] = flat_levels.get(grid[y][x], 0) + 1
            rim = min(grid[y][x] for x, y in border(SIZE)[0] + border(SIZE)[1])
            terraces = [h for h, n in flat_levels.items() if floor < h < rim and n >= 20]
            self.assertGreaterEqual(len(terraces), 3, f"seed {seed}: terraces {sorted(flat_levels.items())}")

    def test_highland_is_high_relief_under_the_ceiling(self):
        for seed in self.each():
            t, grid, _, _, _ = built("highland", seed)
            heights = interior_heights(grid, SIZE)
            self.assertFalse(t.water)
            self.assertLessEqual(max(max(row) for row in grid), ft.BUILD_CEILING, seed)
            self.assertGreaterEqual(max(heights) - min(heights), ft.HIGHLAND_RELIEF, seed)

    def test_delta_branches_into_two_or_more_channels_to_the_sea(self):
        for seed in self.each():
            t, grid, _, wet, _ = built("delta", seed)
            self.assertEqual(len(t.water), 1)
            north, south, _, _ = border(SIZE)
            self.assertTrue(all(tile in wet for tile in south), seed)
            self.assertTrue(any(tile in wet for tile in north), f"seed {seed}: no river comes in from the north")
            self.assertEqual(component(south[0], wet), wet, f"seed {seed}: a channel is cut off")
            self.assertGreaterEqual(len(enclosed_land(wet, SIZE)), 1, f"seed {seed}: no land between two channels")

    def test_delta_branches_on_the_seeds_that_once_failed(self):
        for size, seed in ((64, 89), (96, 57), (128, 13)):  # S4 review: the sea's wobble once hid the channel split
            with self.subTest(size=size, seed=seed):
                t = ft.generate("delta", size, seed)
                self.assertGreaterEqual(len(enclosed_land(ft.wet_tiles(t), size)), 1)


if __name__ == "__main__":
    unittest.main()
