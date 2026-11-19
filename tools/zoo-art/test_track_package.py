"""M22b step 13: the procedural `track` kind (python3 -I -m unittest discover -s tools/zoo-art -p 'test_track_package.py').

The kind reads the paint truth (docs/plans/2026-11-19-zoo-m22b-truth.md): for every g1 id it calls the draw function
registered for the id's kind with that id's uses (anchor-relative screen points), and the sprite it returns is
anchored exactly where the truth says, so the g1 x/y offsets put the drawn geometry on the engine's own points.
Small synthetic truths stand in for the harness's file.
"""
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import make_base_gfx  # noqa: E402
import zoo_common as zc  # noqa: E402
from base_gfx import raster, sheets, track_kind  # noqa: E402

MARK = 20  # a palette index the sheet packer can write


def use(**overrides):
    base = {"kind": "track", "piece": "flat", "direction": 0, "sequence": 0, "rotation": 0,
            "paint": [0, 0, 8], "boundOffset": [0, 0, 0], "boundLength": [32, 32, 3],
            "anchor": [0, -8], "rail": [[-32, 8], [0, 24], [32, 8]], "ends": [[-16, 16], [16, 16]],
            "surface": [[0, 8], [32, 24], [0, 40], [-32, 24]], "landSteps": 0, "slope": 0}
    base.update(overrides)
    return base


def truth(g1):
    return {"rideType": 13, "vehicleZOffset": 8, "pieces": ["flat"], "paths": {}, "g1": g1}


def marker_drawer(uses):
    """Draws one pixel on the first rail point: the anchor-relative position the truth names."""
    sprite = raster.Sprite()
    (x, y), = uses[0].rail[:1]
    sprite.px[y + sprite.oy][x + sprite.ox] = MARK
    return sprite


def drawers():
    registry = track_kind.Drawers()
    registry.register("track")(marker_drawer)
    return registry


class Projection(unittest.TestCase):
    """The helpers are the engine's own arithmetic (Viewport.cpp Translate3DTo2DWithZ, Paint.cpp)."""

    def test_rotate_xy_is_the_engines_quarter_turns(self):
        self.assertEqual([track_kind.rotate_xy(5, 7, r) for r in range(4)], [(5, 7), (7, -5), (-5, -7), (-7, 5)])

    def test_flip_x_axis_swaps_odd_rotations(self):
        self.assertEqual([track_kind.flip_x_axis(r) for r in range(4)], [0, 3, 2, 1])

    def test_tile_screen_projects_a_tile_local_point_for_each_view_rotation(self):
        self.assertEqual(track_kind.tile_screen(0, 32, 0, 0), (-32, 16))
        self.assertEqual(track_kind.tile_screen(1, 32, 0, 0), (-32, -16))
        self.assertEqual(track_kind.tile_screen(2, 32, 0, 0), (32, -16))
        self.assertEqual(track_kind.tile_screen(3, 32, 0, 0), (32, 16))
        self.assertEqual(track_kind.tile_screen(0, 3, 0, 5), (-3, -4), "odd sums halve with a floor, z up is screen up")

    def test_the_anchor_of_a_paint_point_is_the_same_for_every_view_rotation(self):
        # CreateNormalPaintStruct rotates the offset by DirectionFlipXAxis and Translate3DTo2DWithZ rotates it back
        for r in range(4):
            self.assertEqual(track_kind.anchor_of({"paint": [4, 6, 8]}, r), (2, -3), r)

    def test_surface_corners_come_out_in_screen_order_north_east_south_west(self):
        flat = (0, 0, 0, 0)  # world corner heights at (0,0), (32,0), (32,32), (0,32)
        self.assertEqual(track_kind.surface_corners(0, flat, (0, 0)), [(0, 0), (32, 16), (0, 32), (-32, 16)])
        for r in range(4):  # the tile's own origin moves round the diamond with the view; its shape does not
            n, e, s, w = track_kind.surface_corners(r, flat, (0, 0))
            self.assertEqual((n[0] == s[0], e[1] == w[1], e[0] - w[0], s[1] - n[1]), (True, True, 64, 32), r)
            self.assertTrue(n[1] < e[1] < s[1] and w[0] < n[0] < e[0], r)

    def test_a_raised_corner_moves_up_the_screen(self):
        n, _, _, _ = track_kind.surface_corners(0, (8, 0, 0, 0), (0, 0))
        self.assertEqual(n, (0, -8))

    def test_path_points_project_relative_to_the_anchor(self):
        points = [(0, 0, 0), (16, 0, 4), (32, 0, 8)]
        self.assertEqual(track_kind.project_points(points, 0, (0, -8)), [(0, 8), (-16, 12), (-32, 16)])

    def test_path_points_on_a_tile_are_the_ones_inside_it_in_path_order(self):
        path = [[0, 0, 0, 0, 0], [16, 0, 0, 0, 0], [32, 0, 0, 0, 0], [48, 0, 0, 0, 0]]
        self.assertEqual(track_kind.points_on_tile(path, (32, 0)), [(0, 0, 0), (16, 0, 0)])
        self.assertEqual(track_kind.points_on_tile(path, (0, 0)), [(0, 0, 0), (16, 0, 0)])

    def test_edge_crossings_are_where_the_path_meets_the_tile_edges(self):
        path = [[-8, 16, 0, 0, 0], [8, 16, 4, 0, 0], [40, 16, 12, 0, 0]]
        self.assertEqual(track_kind.edge_crossings(path, (0, 0)), [(0, 16, 2), (32, 16, 10)])


class TrackImages(unittest.TestCase):
    def test_one_image_per_truth_id(self):
        t = truth({"100": [use()], "101": [use()], "205": [use(kind="track")]})
        named, ranges = track_kind.build(t, drawers())
        self.assertEqual(sorted(named), ["track.100", "track.101", "track.205"])

    def test_the_drawn_pixel_sits_on_the_truth_point_through_the_g1_offsets(self):
        t = truth({"100": [use()]})
        named, _ = track_kind.build(t, drawers())
        rows, w, h, xo, yo = named["track.100"]
        marks = [(x + xo, y + yo) for y, row in enumerate(rows) for x, v in enumerate(row) if v == MARK]
        self.assertEqual(marks, [tuple(use()["rail"][0])])

    def test_the_sprite_is_anchored_at_the_truth_anchor_after_packing(self):
        t = truth({"100": [use()]})
        named, _ = track_kind.build(t, drawers())
        with tempfile.TemporaryDirectory() as tmp:
            record = sheets.pack(named, tmp, "track.png")["track.100"]
        # the engine draws pixel (i, j) at anchor + (x + i, y + j): the marker is pixel (-x, -y) of the record
        self.assertEqual((record["x"], record["y"]), (-32, 8))

    def test_uses_that_agree_on_anchor_relative_geometry_are_one_image(self):
        agree = use(rotation=1, direction=1, piece="other")
        t = truth({"100": [use(), agree]})
        uses = track_kind.uses_of(t, 100)
        self.assertEqual(len(uses), 2)
        named, _ = track_kind.build(t, drawers())
        self.assertIn("track.100", named)

    def test_uses_that_disagree_are_refused(self):
        t = truth({"100": [use(), use(rotation=1, rail=[[-32, 8], [0, 24], [31, 8]])]})
        with self.assertRaisesRegex(track_kind.TruthError, "100.*disagree"):
            track_kind.build(t, drawers())

    def test_an_id_whose_kind_has_no_drawer_is_refused(self):
        t = truth({"100": [use(kind="station")]})
        with self.assertRaisesRegex(track_kind.TruthError, "station"):
            track_kind.build(t, drawers())

    def test_an_id_with_no_uses_is_refused(self):
        with self.assertRaises(track_kind.TruthError):
            track_kind.build(truth({"100": []}), drawers())

    def test_a_drawer_that_returns_nothing_is_refused(self):
        registry = track_kind.Drawers()
        registry.register("track")(lambda uses: raster.Sprite())
        with self.assertRaisesRegex(track_kind.TruthError, "100.*empty"):
            track_kind.build(truth({"100": [use()]}), registry)

    def test_a_use_carries_an_anchor_relative_bounding_box_of_its_paint_box(self):
        u = track_kind.uses_of(truth({"100": [use()]}), 100)[0]
        self.assertEqual(u.bbox, (-32, 5, 32, 40))
        self.assertEqual((u.kind, u.piece, u.direction, u.sequence, u.rotation), ("track", "flat", 0, 0, 0))


class Blocks(unittest.TestCase):
    def test_contiguous_ids_form_one_block_and_a_gap_starts_another(self):
        t = truth({"100": [use()], "101": [use()], "102": [use()], "200": [use()], "201": [use()]})
        _, ranges = track_kind.build(t, drawers())
        self.assertEqual(ranges, [{"start": 100, "sprites": ["track.100", "track.101", "track.102"]},
                                  {"start": 200, "sprites": ["track.200", "track.201"]}])

    def test_blocks_merge_through_make_base_gfx_without_moving_a_slot(self):
        t = truth({"100": [use()], "101": [use()], "300": [use()]})
        named, ranges = make_base_gfx.build_track(t, drawers())
        self.assertEqual([r["start"] for r in ranges], [100, 300])
        for block in ranges:
            for name in block["sprites"]:
                self.assertIn(name, named)

    def test_no_drawers_means_no_track_art(self):
        named, ranges = make_base_gfx.build_track(truth({"100": [use()]}), track_kind.Drawers())
        self.assertEqual((named, ranges), ({}, []))


class RailTop(unittest.TestCase):
    def test_the_rail_top_constant_is_exposed_for_track_and_car(self):
        self.assertIsInstance(zc.RAIL_TOP_BELOW_PATH, int)


class PaintTruthFile(unittest.TestCase):
    PATH = os.path.join(HERE, "..", "..", "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")

    @unittest.skipUnless(os.path.exists(PATH), "the harness has not written the monorail paint truth yet")
    def test_the_real_truth_loads_and_every_id_has_agreeing_uses(self):
        t = track_kind.load_truth(self.PATH)
        for gid in t["g1"]:
            uses = track_kind.uses_of(t, int(gid))
            self.assertTrue(uses, gid)


if __name__ == "__main__":
    unittest.main()
