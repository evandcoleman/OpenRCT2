"""Guards for the open walls, park boundary fence, park entrance and burger bar (M15 step 7, D-2515), and the zoo
fences' sloped frames (M25b).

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
import stall_guards as sg  # noqa: E402
import zoo_palette as zp  # noqa: E402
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


# The zoo fences (M25b): every pen fence has sloped frames 2..5 and is allowed on a slope; gates and net doors stay
# flat (PaintWallDoor has no slope frames). A zoo panel is authored 1 unit in from the tile edge (models.wall_helpers),
# so its line sits `across` = 1 off the paint offset's for y-runs, and x-runs span x 0..32 from the (2, 1) offset.
ZOO_WALL_X, ZOO_WALL_Y = ((-2.0, 30.0), 0.0), ((0.0, 32.0), 1.0)
ZOO_WALL_IMAGES = {0: ("x", None), 1: ("y", None), 2: ("x", 0), 4: ("x", 1), 3: ("y", 0), 5: ("y", 1)}
# id -> (how far a part may stand off the line, half the depth of its posts, extra headroom on a slope). The feet are
# measured at the posts' front face. The rope's posts are 2.6 deep; the aviary net's canopy reaches 5 either side of
# its top cable; the kiosk booth stays level over the high end (its posts and counter reach down to the ground), so on
# a slope its top is a step higher than the sheared envelope at the low end.
SLOPED_ZOO_WALLS = {"zoo.wall.fence_bamboo": (1.0, 1.0, 0), "zoo.wall.fence_wood": (1.0, 1.0, 0),
                    "zoo.wall.fence_rope": (1.5, 1.3, 0), "zoo.wall.fence_steel": (1.0, 1.0, 0),
                    "zoo.wall.fence_stone": (1.0, 1.0, 0), "zoo.wall.net": (5.5, 1.0, 0),
                    "zoo.wall.encounter_kiosk": (1.0, 1.0, Z_STEP), "zoo.wall.glass": (1.0, 1.0, 0)}
FLAT_ONLY_ZOO_WALLS = ("zoo.wall.fence_gate", "zoo.wall.net_door")
GLASS_PANE = 6           # a hasGlass wall draws its pane at image + 6 (PaintWallWall)
PANE_INSET = 2.0         # the glass pane spans between the posts, 2 in from each end of the edge
# A pixel whose centre lies exactly on the ground line meets the ground; the envelope's nudged pixel centres would
# drop it on edges at certain angles, so the envelope's base is lowered by this much z (far below a pixel).
GROUND_TIE = 0.05
HEADROOM = 8             # a frame may stand up to this far above its wall height
MIN_RAMP_SHARE = 0.03    # a ramp this much of a sloped frame uses must be one its flat frame uses too
REMAP_SHARE_RATIO = (0.6, 1.6)  # a sloped frame's primary-remap share against its flat frame's


def zoo_wall_pixels(obj_dir, obj, index):
    """{(x, y): rgb} of an image placed by its offsets: screen pixels relative to the paint offset."""
    entry = obj["images"][index]
    return {(x + entry["x"], y + entry["y"]): rgb for (x, y), rgb in sg.load_image(obj_dir, entry).items()}


def _palette_groups():
    """rgb -> "primary" for a primary-remap shade, else its 12-shade ramp number (or the index itself)."""
    groups = {}
    for index, rgb in enumerate(zp.standard_palette()):
        if 243 <= index <= 254:
            groups[rgb] = "primary"
        elif zp.index_type(index) == "normal" and rgb not in groups:
            groups[rgb] = (index - zp.RAMP_FIRST) // zp.RAMP_SIZE if zp.RAMP_FIRST <= index <= 225 else index
    return groups


def group_shares(pixels):
    groups = _palette_groups()
    counts = {}
    for rgb in pixels.values():
        key = groups.get(rgb, rgb)
        counts[key] = counts.get(key, 0) + 1
    return {key: n / float(len(pixels)) for key, n in counts.items()}


class ZooWallSlopeTests(unittest.TestCase):
    def test_pen_fences_are_allowed_on_slopes_and_gates_are_not(self):
        for object_id in SLOPED_ZOO_WALLS:
            self.assertTrue(sg.load_object(object_id)[1]["properties"].get("isAllowedOnSlope"), object_id)
        for object_id in FLAT_ONLY_ZOO_WALLS:
            self.assertFalse(sg.load_object(object_id)[1]["properties"].get("isAllowedOnSlope"), object_id)

    def test_every_frame_runs_its_edge_and_stands_on_the_ground_at_both_ends(self):
        for object_id, (thick, post_half, slope_extra) in SLOPED_ZOO_WALLS.items():
            obj_dir, obj = sg.load_object(object_id)
            panes = (0, GLASS_PANE) if obj["properties"].get("hasGlass") else (0,)
            self.assertEqual(len(obj["images"]), 6 * len(panes), object_id)
            for pane in panes:
                for index, (axis, high) in ZOO_WALL_IMAGES.items():
                    (a, b), across = ZOO_WALL_X if axis == "x" else ZOO_WALL_Y
                    ground = flat if high is None else rise(a, b, (a, b)[high])
                    inset = PANE_INSET if pane else 0.0

                    def base(u, ground=ground):
                        return ground(u) - GROUND_TIE
                    top = obj["properties"]["height"] * 8 + HEADROOM + (0 if high is None else slope_extra)
                    px = set(zoo_wall_pixels(obj_dir, obj, pane + index))
                    check_line(self, px, "%s %d" % (object_id, pane + index), axis, a + inset, b - inset, base, top,
                               across, thick, across + post_half)

    def test_sloped_frames_keep_the_flat_frames_palette_and_recolour(self):
        for object_id in SLOPED_ZOO_WALLS:
            obj_dir, obj = sg.load_object(object_id)
            for index in (2, 3, 4, 5):
                label = "%s %d" % (object_id, index)
                flat_shares = group_shares(zoo_wall_pixels(obj_dir, obj, index % 2))
                sloped_shares = group_shares(zoo_wall_pixels(obj_dir, obj, index))
                new = {k for k, share in sloped_shares.items() if share >= MIN_RAMP_SHARE and k not in flat_shares}
                self.assertEqual(new, set(), label + " brings in ramps its flat frame does not use")
                flat_remap, sloped_remap = flat_shares.get("primary", 0.0), sloped_shares.get("primary", 0.0)
                if flat_remap == 0.0:
                    self.assertEqual(sloped_remap, 0.0, label + " recolours where its flat frame does not")
                else:
                    ratio = sloped_remap / flat_remap
                    lo, hi = REMAP_SHARE_RATIO
                    self.assertTrue(lo <= ratio <= hi, "%s primary remap share %.2f of the flat frame's" % (label, ratio))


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
