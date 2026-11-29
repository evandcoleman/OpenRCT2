"""M30 S3: the monorail track planner (replica/track.py). Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

from replica import track  # noqa: E402
from replica.track import Cursor, GroundTile  # noqa: E402

GROUND_UNITS = 14  # the ride-through fixture's land height (RideThroughExhibit.h kLandHeight)
HARNESS_START = Cursor((6, 30), 2, GROUND_UNITS)
HARNESS_PEN = {(x, y) for x in range(9, 15) for y in range(19, 25)}
HARNESS_MAP = 36
RIGHT3 = "rightQuarterTurn3Tiles"


def harness_loop(flats_a=2, over_flats=6):
    """RideThroughExhibit.h MonorailLoopPieces(flats_a, over_flats), transcribed."""
    pieces = ["beginStation", "middleStation", "endStation"]
    pieces += ["flat"] * flats_a + [RIGHT3, "flatToUp25", "up25", "up25", "up25ToFlat"]
    pieces += ["flat"] * over_flats + ["flatToDown25", "down25", "down25", "down25ToFlat", RIGHT3]
    pieces += ["flat"] * (3 + flats_a) + [RIGHT3] + ["flat"] * (8 + over_flats) + [RIGHT3]
    return pieces


def flattened(pieces):
    return ["flat" if p in track.SLOPES else p for p in pieces]


def rectangle_route(x0, y0, x1, y1, start):
    """The closed tile loop around the rectangle, heading +x then -y (right turns) from `start` on the y1 row."""
    ring = [(x, y1) for x in range(x0, x1 + 1)] + [(x1, y) for y in range(y1 - 1, y0 - 1, -1)]
    ring += [(x, y0) for x in range(x1 - 1, x0 - 1, -1)] + [(x0, y) for y in range(y0 + 1, y1)]
    i = ring.index(start)
    return ring[i:] + ring[:i]


WET_DEPTH = 2  # shore beds are dug this far under the water (terrain.BED_DEPTH)


def ground_of(surface=GROUND_UNITS, pen=(), barrier=2, wet=(), path=(), path_z=None, level=True, beds=None):
    """Flat ground at `surface`; wet tiles have their bed WET_DEPTH down, `beds` overrides any tile's bed."""
    beds = beds or {}

    def ground(tile):
        return GroundTile(
            surface=surface, bed=beds.get(tile, surface - WET_DEPTH if tile in wet else surface), wet=tile in wet, path=(surface if path_z is None else path_z) if tile in path else None,
            pen=tile in pen, barrier=barrier if tile in pen else 0, level=level)
    return ground


class HarnessLoopTests(unittest.TestCase):
    def test_harness_loop_tiles_match(self):
        layout = track.trace(harness_loop(), HARNESS_START)
        placed = layout.placements
        # The fixture's documented geometry (RideThroughExhibit.h comments): side B on x = 12, six high flats on y 19..24
        # at ground + 48 z (6 units), the ramps' last pieces on y 25 and 18 with their bases at ground + 40 z (5 units).
        high = [p for p in placed if p.name == "flat" and p.base == GROUND_UNITS + 6]
        self.assertEqual(sorted(p.tile for p in high), [(12, y) for y in range(19, 25)])
        self.assertEqual([(p.tile, p.base) for p in placed if p.name == "up25ToFlat"], [((12, 25), GROUND_UNITS + 5)])
        self.assertEqual([(p.tile, p.base) for p in placed if p.name == "flatToDown25"], [((12, 18), GROUND_UNITS + 5)])
        self.assertEqual(placed[0].tile, (6, 30))
        tiles = [t for p in placed for t in p.footprint]
        self.assertEqual(len(tiles), len(set(tiles)))
        self.assertTrue(all(0 <= x < HARNESS_MAP and 0 <= y < HARNESS_MAP for x, y in tiles))
        self.assertEqual(track.check(harness_loop(), HARNESS_START, ground_of(pen=HARNESS_PEN), size=HARNESS_MAP), [])

    def test_solver_reproduces_the_harness_loop(self):
        solved = track.solve_z(flattened(harness_loop()), HARNESS_START, ground_of(pen=HARNESS_PEN))
        self.assertEqual(list(solved), harness_loop())

    def test_pieces_for_reproduces_the_harness_structure(self):
        route = rectangle_route(4, 13, 12, 30, (6, 30))
        self.assertEqual(len(route), 50)
        self.assertEqual(track.pieces_for(route, station_len=3), flattened(harness_loop()))


class ClosureTests(unittest.TestCase):
    def test_loop_closes(self):
        start = Cursor((0, 0), 2, 10)
        circle = track.trace([RIGHT3] * 4, start)
        self.assertEqual(circle.end, start)
        self.assertEqual(track.trace(harness_loop(), HARNESS_START).end, HARNESS_START)
        problems = track.check(harness_loop()[:-1], HARNESS_START, ground_of(pen=HARNESS_PEN))
        self.assertTrue(any("does not close" in p for p in problems), problems)
        wrong_height = track.check(["flatToUp25", "up25ToFlat"] + [RIGHT3] * 4, start, ground_of(surface=10))
        self.assertTrue(any("does not close" in p for p in wrong_height), wrong_height)

    def test_overlapping_footprints_are_reported(self):
        problems = track.check([RIGHT3] * 5, Cursor((0, 0), 2, 10), ground_of(surface=10))
        self.assertTrue(any("overlaps" in p and "pieces[4]" in p for p in problems), problems)


class HeightPlanTests(unittest.TestCase):
    ROUTE = rectangle_route(4, 13, 13, 30, (6, 30))  # side B on x = 13
    PIECES = track.pieces_for(ROUTE, station_len=6)
    START = Cursor((6, 30), 2, GROUND_UNITS)

    def solved_bases(self, ground):
        solved = track.solve_z(self.PIECES, self.START, ground)
        layout = track.trace(solved, self.START)
        return solved, {t: p.base for p in layout.placements for t in p.footprint}

    def test_pen_headroom_raises_track(self):
        pen = {(13, y) for y in range(19, 25)}
        solved, base = self.solved_bases(ground_of(pen=pen, barrier=2))
        # A zebra stands 4 units; track over the pen sits 4 + 2 headroom above the ground.
        self.assertTrue(all(base[(13, y)] >= GROUND_UNITS + 6 for y in range(19, 25)))
        self.assertEqual(track.check(solved, self.START, ground_of(pen=pen, barrier=2)), [])
        self.assertTrue(set(solved) & track.SLOPES)
        # A route nowhere near the pen stays on the ground.
        flat_solved, flat_base = self.solved_bases(ground_of(pen={(40, 40)}))
        self.assertEqual(set(flat_solved) & track.SLOPES, set())
        self.assertEqual(set(flat_base.values()), {GROUND_UNITS})

    def test_tall_barrier_wins_over_the_species_height(self):
        pen = {(13, y) for y in range(19, 25)}
        _, base = self.solved_bases(ground_of(pen=pen, barrier=5))
        self.assertTrue(all(base[(13, y)] >= GROUND_UNITS + 7 for y in range(19, 25)))

    def test_ceiling_forces_failure_not_clamp(self):
        # A pit: the highest corner is the ground, but the lowest is 14 units down, so no base fits under the ceiling
        # (bed + 13) while staying on the ground. Not a pen or a path: only the ceiling rules it out.
        pit = ground_of(beds={(13, 22): 0})
        with self.assertRaises(track.NoSolution) as caught:
            track.solve_z(self.PIECES, self.START, pit)
        self.assertIn("pieces[", str(caught.exception))
        self.assertIn("over the ceiling", str(caught.exception))
        self.assertNotIn("headroom", str(caught.exception))
        problems = track.check(self.PIECES, self.START, pit)
        self.assertTrue(any("over the ceiling" in p for p in problems), problems)
        self.assertFalse(any("headroom" in p for p in problems), problems)

    def test_pen_headroom_beyond_the_ceiling_fails_too(self):
        pen = {(13, y) for y in range(19, 25)}
        with self.assertRaises(track.NoSolution):
            track.solve_z(self.PIECES, self.START, ground_of(pen=pen, barrier=12))

    def test_track_over_a_path_clears_it_by_four_units(self):
        solved, base = self.solved_bases(ground_of(path={(13, 22)}))
        self.assertGreaterEqual(base[(13, 22)], GROUND_UNITS + 4)
        self.assertEqual(track.check(solved, self.START, ground_of(path={(13, 22)})), [])


class CeilingTests(unittest.TestCase):
    """TrackPlaceAction.cpp:288-300, 438-459: (base + sequence clearance + 32 - bed base) / 16 must stay <= 8, in z with
    integer division, i.e. base <= bed + 13 - c units where c is 0 for flats and turns, 1 for the transition pieces and 2
    for up25 and down25."""
    START = Cursor((0, 0), 2, 40)

    def ceiling_problems(self, piece, base_over_bed, ground):
        start = Cursor((0, 0), 2, GROUND_UNITS + base_over_bed + track.PIECES[piece].begin_z)
        return [p for p in track.check([piece], start, ground) if "ceiling" in p]

    def test_down25_at_twelve_units_is_over_the_ceiling(self):
        self.assertTrue(self.ceiling_problems("down25", 12, ground_of()))
        self.assertEqual(self.ceiling_problems("down25", 11, ground_of()), [])

    def test_each_piece_has_its_own_limit(self):
        for piece, limit in (("flat", 13), ("flatToUp25", 12), ("up25ToFlat", 12), ("flatToDown25", 12), ("up25", 11),
                             ("down25", 11), ("down25ToFlat", 12), ("leftQuarterTurn3Tiles", 13), ("rightQuarterTurn5Tiles", 13)):
            self.assertEqual(self.ceiling_problems(piece, limit, ground_of()), [], piece)
            self.assertTrue(self.ceiling_problems(piece, limit + 1, ground_of()), piece)

    def test_deep_water_is_measured_from_the_riverbed(self):
        # (0, 1): x and y differ in parity, so this flat paints no support in the water.
        river = ground_of(wet={(0, 1)})
        start = lambda over_bed: Cursor((0, 1), 2, GROUND_UNITS - WET_DEPTH + over_bed)
        self.assertEqual([p for p in track.check(["flat"], start(13), river) if "ceiling" in p], [])
        self.assertTrue([p for p in track.check(["flat"], start(14), river) if "ceiling" in p])
        # Twelve over the water level (the old limit) is 14 over the bed.
        self.assertTrue([p for p in track.check(["flat"], Cursor((0, 1), 2, GROUND_UNITS + 12), river) if "ceiling" in p])

    def test_a_sloped_tile_is_measured_from_its_lowest_corner(self):
        slope = ground_of(beds={(0, 0): GROUND_UNITS - 2})  # highest corner 14, lowest 12
        start = lambda over_surface: Cursor((0, 0), 2, GROUND_UNITS + over_surface)
        self.assertEqual([p for p in track.check(["flat"], start(11), slope) if "ceiling" in p], [])
        self.assertTrue([p for p in track.check(["flat"], start(12), slope) if "ceiling" in p])  # the old limit


class SupportTests(unittest.TestCase):
    ROUTE = rectangle_route(4, 13, 13, 30, (6, 30))  # side B on x = 13 (odd), side D on x = 4 (even)
    PIECES = track.pieces_for(ROUTE, station_len=6)
    START = Cursor((6, 30), 2, GROUND_UNITS)

    def river(self, rows):
        return {(x, y) for x in range(8, 20) for y in rows}  # crosses side B (x = 13), not side D

    def test_two_wide_river_rejected(self):
        # Consecutive tiles of a straight alternate parity, so one of any two always carries a support.
        for rows in ((20, 21), (21, 22)):
            ground = ground_of(wet=self.river(rows))
            with self.assertRaises(track.NoSolution) as caught:
                track.solve_z(self.PIECES, self.START, ground)
            self.assertIn("support", str(caught.exception))
            problems = track.check(self.PIECES, self.START, ground)
            self.assertTrue(any("support" in p for p in problems), problems)

    def test_one_wide_crossing_picks_parity(self):
        # Side B is on x = 13: a support lands where x and y have the same parity, so odd rows carry one.
        on_parity = ground_of(wet=self.river((21,)))
        off_parity = ground_of(wet=self.river((20,)))
        self.assertTrue(any("support" in p for p in track.check(self.PIECES, self.START, on_parity)))
        with self.assertRaises(track.NoSolution):
            track.solve_z(self.PIECES, self.START, on_parity)
        self.assertEqual(track.check(self.PIECES, self.START, off_parity), [])
        self.assertEqual(list(track.solve_z(self.PIECES, self.START, off_parity)), self.PIECES)

    def test_curves_slopes_and_stations_stay_off_water_and_paths(self):
        curve = ground_of(wet={(13, 30)})  # the first corner's tile
        self.assertTrue(any("wet" in p for p in track.check(self.PIECES, self.START, curve)))
        station = ground_of(path={(7, 30)})
        self.assertTrue(any("station" in p for p in track.check(self.PIECES, self.START, station)))
        sloped = track.check(["flatToUp25", "up25ToFlat"] + [RIGHT3] * 4, Cursor((0, 0), 2, 10), ground_of(10, path={(0, 0)}))
        self.assertTrue(any("path" in p for p in sloped), sloped)

    def test_station_needs_level_ground(self):
        problems = track.check(self.PIECES, self.START, ground_of(level=False))
        self.assertTrue(any("station" in p and "level" in p for p in problems), problems)


class PieceTableTests(unittest.TestCase):
    def test_table_lists_the_enabled_pieces(self):
        self.assertEqual(
            set(track.PIECES),
            {"flat", "beginStation", "middleStation", "endStation", "flatToUp25", "up25", "up25ToFlat", "flatToDown25",
             "down25", "down25ToFlat", "leftQuarterTurn3Tiles", RIGHT3, "leftQuarterTurn5Tiles", "rightQuarterTurn5Tiles"})

    def test_quarter_turn_5_covers_a_3x3_and_exits_two_tiles_over(self):
        start = Cursor((10, 10), 2, 8)
        layout = track.trace(["rightQuarterTurn5Tiles"], start)
        self.assertEqual(set(layout.placements[0].footprint), {(10 + dx, 10 - dy) for dx in range(3) for dy in range(3)} - {(10, 8), (12, 10)})
        self.assertEqual(layout.end, Cursor((12, 7), 3, 8))

    def test_curves_paint_supports_only_at_their_ends(self):
        for name, count in (("leftQuarterTurn3Tiles", 4), (RIGHT3, 4), ("leftQuarterTurn5Tiles", 7), ("rightQuarterTurn5Tiles", 7)):
            placement = track.trace([name], Cursor((10, 10), 2, 8)).placements[0]
            self.assertEqual(len(placement.footprint), count)
            self.assertEqual(placement.supports, (placement.footprint[0], placement.footprint[-1]))

    def test_slopes_move_the_base_the_way_the_engine_lays_them(self):
        up = track.trace(["flatToUp25", "up25", "up25ToFlat"], Cursor((0, 0), 2, 10))
        self.assertEqual([(p.base, p.z_in, p.z_out) for p in up.placements], [(10, 10, 11), (11, 11, 13), (13, 13, 14)])
        down = track.trace(["flatToDown25", "down25", "down25ToFlat"], Cursor((0, 0), 2, 14))
        self.assertEqual([(p.base, p.z_in, p.z_out) for p in down.placements], [(13, 14, 13), (11, 13, 11), (10, 11, 10)])

    def test_pieces_for_rejects_corners_too_close_together(self):
        # Corners at (6, -1) and (7, -1) are one tile apart: a 3-tile turn can't fit between them.
        zigzag = [(x, 0) for x in range(0, 7)] + [(6, -1), (7, -1), (7, -2)] + [(x, -2) for x in range(6, -2, -1)] + [(-1, -1), (-1, 0)]
        with self.assertRaises(ValueError):
            track.pieces_for(zigzag, station_len=3)


if __name__ == "__main__":
    unittest.main()
