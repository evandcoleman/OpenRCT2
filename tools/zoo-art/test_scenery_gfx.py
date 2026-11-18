"""Guards for the open walls, park boundary fence, park entrance and burger bar (M15 step 7, D-2515).

Ground truth is the paint calls: the line a wall or fence is painted on and its height (Paint.Wall.cpp,
Paint.Surface.cpp `_tileSurfaceBoundaries`), the tiles and bounding boxes of the park entrance (Paint.Entrance.cpp,
ParkEntrancePlaceAction) and of a shop (Shop.cpp).
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
from test_base_gfx import project  # noqa: E402
from test_path_gfx import TOL, check_line, columns, solid_pixels  # noqa: E402

Z_STEP = 16


def rise(a, b, high):
    """Base height along a sloped run from a to b, one step up at `high` (a or b)."""
    return lambda u: Z_STEP * (1 - abs(u - high) / float(b - a))


def flat(_u):
    return 0.0


# Paint.Wall.cpp PaintWallWall: image -> (axis, start, end, high end or None) relative to the paint offset.
# x-runs paint at (1,31) / (2,1): the run spans x 0..32 of the tile from either, to within half a unit; y-runs at
# (0,0) / (31,0). Slope 1 / 2 by direction pick 2..5: 2 / 4 rise toward the x = 0 / x = 32 end, 3 / 5 toward
# y = 0 / y = 32 (kLandSlopeToWallSlope with the edge corners).
WALL_X, WALL_Y = (-1.5, 30.5), (0.0, 32.0)
WALL_IMAGES = {0: ("x", WALL_X, None), 1: ("y", WALL_Y, None), 2: ("x", WALL_X, 0), 4: ("x", WALL_X, 1),
               3: ("y", WALL_Y, 0), 5: ("y", WALL_Y, 1)}
WALL_TOP = 2 * 8         # wall height 2 (WFW1, WPF): bbox z height * 8 - 2 from z + 1
WALLS = ("WFW1.DAT", "WPF.DAT")

# Paint.Surface.cpp _tileSurfaceBoundaries: SPR_TERRAIN_BOUNDARY_FENCES_1..6 (g1 22872..22877). x-runs paint at
# (1,31) / (1,0), y-runs at (31,0) / (1,1). 3 / 5 rise toward x = 0 / x = 32, 4 / 6 toward y = 0 / y = 32.
BOUNDARY = 22872
FENCE_X, FENCE_Y = (-1.0, 31.0), (-0.5, 31.5)
BOUNDARY_IMAGES = {0: ("x", FENCE_X, None), 1: ("y", FENCE_Y, None), 2: ("x", FENCE_X, 0), 4: ("x", FENCE_X, 1),
                   3: ("y", FENCE_Y, 0), 5: ("y", FENCE_Y, 1)}
FENCE_TOP = 10           # bbox z height 9 from z + 1

# Park entrance (PKENT1.DAT): image = direction * 3 + sequence; 0 the centre over the path, 1 / 2 the left / right
# tiles, which sit beside it across the path (CoordsDirectionDelta[direction -+ 1]): across y for directions 0 and 2,
# across x for 1 and 3. Side pieces fill their bbox (3..29, z 0..79 and a roof); the centre piece is painted from
# z + 32 (its bbox) and spans from one side piece's face to the other: -3 .. 35 across the path, a lintel
# LINTEL_DEPTH deep along it.
ENTRANCE = "PKENT1.DAT"
SIDE_BOX, SIDE_TOP = (3, 29), 104
LINTEL_SPAN, LINTEL_DEPTH, CENTRE_Z = (-3, 35), (13, 19), (32, 104)

# Burger bar (BURGB.DAT): 0..2 ride previews (RideObject: kMaxRideTypesPerRideEntry), 3..6 the stall by direction,
# painted at the tile origin with bbox 2..30 (Shop.cpp); general support height + 48.
SHOP = "BURGB.DAT"
SHOP_BOX, SHOP_TOP = (2, 30), 48
PREVIEW_SIZE = 112


def objdata(file, index):
    return set(g1_open.default_set().objdata_pixels(file, index))


def box_pixels(x_range, y_range, z_range):
    return solid_pixels([(x, y, z) for x in x_range for y in y_range for z in z_range])


class WallTests(unittest.TestCase):
    def check_run(self, px, label, axis, span, high, top):
        a, b = span
        base = flat if high is None else rise(a, b, (a, b)[high])
        check_line(self, px, label, axis, a, b, base, top)

    def test_walls_run_their_tile_edge_and_follow_the_slope(self):
        for file in WALLS:
            for index, (axis, span, high) in WALL_IMAGES.items():
                self.check_run(objdata(file, index), "%s %d" % (file, index), axis, span, high, WALL_TOP)

    def test_boundary_fences_run_their_tile_edge_and_follow_the_slope(self):
        gfx = g1_open.default_set()
        for offset, (axis, span, high) in BOUNDARY_IMAGES.items():
            px = set(gfx.g1_pixels(BOUNDARY + offset))
            self.check_run(px, "boundary fence %d" % (BOUNDARY + offset), axis, span, high, FENCE_TOP)


class EntranceTests(unittest.TestCase):
    def test_side_pieces_fill_their_tile_and_stand_on_it(self):
        lo, hi = SIDE_BOX
        for direction in range(4):
            for sequence in (1, 2):
                px = objdata(ENTRANCE, direction * 3 + sequence)
                label = "entrance %d side %d" % (direction, sequence)
                self.assertTrue(px, label)
                self.assertEqual(sorted(px - box_pixels((lo, hi), (lo, hi), (0, SIDE_TOP)))[:4], [], label)
                cols = columns(px)
                self.assertLessEqual(abs(max(r for _, r in px) + 1 - project(hi, hi, 0)[1]), TOL, label + " foot")
                self.assertLessEqual(abs(min(cols) - project(hi, lo, 0)[0]), TOL, label + " left edge")
                self.assertLessEqual(abs(max(cols) + 1 - project(lo, hi, 0)[0]), TOL, label + " right edge")

    def test_centre_piece_spans_between_the_side_pieces_above_the_path(self):
        for direction in range(4):
            px = objdata(ENTRANCE, direction * 3)
            label = "entrance %d centre" % direction
            self.assertTrue(px, label)
            if direction % 2 == 0:      # across y
                xs, ys = LINTEL_DEPTH, LINTEL_SPAN
            else:                       # across x
                xs, ys = LINTEL_SPAN, LINTEL_DEPTH
            self.assertEqual(sorted(px - box_pixels(xs, ys, CENTRE_Z))[:4], [], label + " leaves its box")
            cols = columns(px)
            self.assertLessEqual(abs(min(cols) - (ys[0] - xs[1])), TOL, label + " misses the left side piece")
            self.assertLessEqual(abs(max(cols) + 1 - (ys[1] - xs[0])), TOL, label + " misses the right side piece")


class ShopTests(unittest.TestCase):
    def test_stall_fills_its_tile_and_stands_on_it(self):
        lo, hi = SHOP_BOX
        for direction in range(4):
            px = objdata(SHOP, 3 + direction)
            label = "burger bar %d" % direction
            self.assertTrue(px, label)
            self.assertEqual(sorted(px - box_pixels((lo, hi), (lo, hi), (0, SHOP_TOP)))[:4], [], label)
            cols = columns(px)
            self.assertLessEqual(abs(max(r for _, r in px) + 1 - project(hi, hi, 0)[1]), TOL, label + " foot")
            self.assertLessEqual(abs(min(cols) - project(hi, lo, 0)[0]), TOL, label + " left edge")
            self.assertLessEqual(abs(max(cols) + 1 - project(lo, hi, 0)[0]), TOL, label + " right edge")

    def test_previews_fit_the_new_ride_button(self):
        gfx = g1_open.default_set()
        for index in range(3):
            rec = gfx.record(gfx.objdata_name(SHOP, index))
            self.assertTrue(objdata(SHOP, index), index)
            self.assertEqual((rec["x"], rec["y"]), (0, 0), index)
            self.assertLessEqual(max(rec["srcWidth"], rec["srcHeight"]), PREVIEW_SIZE, index)


if __name__ == "__main__":
    unittest.main()
