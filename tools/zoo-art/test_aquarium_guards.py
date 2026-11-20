"""M24c aquarium house guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_aquarium_guards.py').

Measured on the committed object PNGs, each view drawn as the engine draws it (the nine tile slices back to front):
  layout        3 previews, 9 slices for each of the 4 views, then the 4 tank icons (D-3419, D-3420); not a placeholder;
  tiling        no slice's opaque pixels leave its tile's screen column or hang below its bottom vertex, and its
                lowest row sits on that vertex within 1 px;
  readability   the sign's glyph is at least GLYPH_MIN_PX and stands out from its field by CONTRAST_MIN of luma in all
                four views, and enough glyph survives the zoom-1 point sampling (D-3010's stall thresholds);
  distinctness  the house's identity ramp is HUE_GAP_MIN or more from every stall's identity, and its silhouette
                overlaps each stall's by at most IOU_MAX;
  shape         every part stays inside the 3 x 3 footprint and under the ride's clearance, and no face lies on a tile
                seam (the slices are cut there).
The synthetic cases show each guard failing on the art it exists to stop. These ran red on the M24a placeholder: one
image per view, no sign truth (D-3448).
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import aquarium_guards as ag  # noqa: E402
import stall_guards as sg  # noqa: E402
import test_stall_guards as tsg  # noqa: E402
import zoo_common as zc  # noqa: E402
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_parts as ap  # noqa: E402

GLYPH_MIN_PX = tsg.GLYPH_MIN_PX
FIELD_MIN_PX = tsg.FIELD_MIN_PX
CONTRAST_MIN = tsg.CONTRAST_MIN
GLYPH_MIN_PX_ZOOM1 = tsg.GLYPH_MIN_PX_ZOOM1
HUE_GAP_MIN = 18.0
IOU_MAX = 0.90
ROW_TOLERANCE_PX = 1  # the bottom row against the tile's bottom vertex: the projection rounds half a pixel
CLEARANCE = 96        # kAquariumRTD.Heights.ClearanceHeight


def committed():
    return ag.load()


class Layout(unittest.TestCase):
    def test_previews_slices_then_icons(self):
        _, obj = committed()
        expected = len(zc.building_slots()) + ag.ICON_SLOTS
        self.assertEqual(len(obj["images"]), expected)
        self.assertFalse(obj.get("placeholderArt", False), "the aquarium is still placeholder art")


class Tiling(unittest.TestCase):
    def test_every_slice_stays_in_its_tile_column(self):
        object_dir, obj = committed()
        for view in range(zc.BUILDING_VIEWS):
            for tile in range(zc.BUILDING_TILES):
                with self.subTest(view=view, tile=tile):
                    pixels = ag.slice_pixels(object_dir, obj, view, tile)
                    self.assertTrue(pixels, "an empty slice")
                    self.assertEqual(ag.column_misses(pixels, tile), [])

    def test_every_slice_stands_on_its_tile(self):
        object_dir, obj = committed()
        for view in range(zc.BUILDING_VIEWS):
            for tile in range(zc.BUILDING_TILES):
                with self.subTest(view=view, tile=tile):
                    gap = ag.bottom_row_gap(ag.slice_pixels(object_dir, obj, view, tile), tile)
                    self.assertLessEqual(abs(gap), ROW_TOLERANCE_PX)


class Readability(unittest.TestCase):
    def test_every_view_shows_a_readable_sign(self):
        object_dir, obj = committed()
        truth = ag.load_truth()
        for view in range(zc.BUILDING_VIEWS):
            glyph, field, contrast, zoom1 = sg.readability(ag.view_pixels(object_dir, obj, view),
                                                           truth["views"][str(view)])
            with self.subTest(view=view):
                self.assertGreaterEqual(glyph, GLYPH_MIN_PX)
                self.assertGreaterEqual(field, FIELD_MIN_PX)
                self.assertGreaterEqual(contrast, CONTRAST_MIN)
                self.assertGreaterEqual(zoom1, GLYPH_MIN_PX_ZOOM1)


class Distinctness(unittest.TestCase):
    def test_it_differs_from_every_stall_in_colour_and_shape(self):
        object_dir, obj = committed()
        views = {v: ag.view_pixels(object_dir, obj, v) for v in range(zc.BUILDING_VIEWS)}
        for asset in tsg.STALL_IDS:
            stall = tsg.views(asset)
            for v, pixels in views.items():
                ours, theirs = sg.identity_ramp(pixels), sg.identity_ramp(stall[v][0])
                with self.subTest(stall=asset, view=v):
                    self.assertEqual(ours, ap.IDENTITY_RAMP)
                    self.assertGreaterEqual(sg.hue_gap(ours, theirs), HUE_GAP_MIN)
                    self.assertLessEqual(sg.iou(set(pixels), sg.placed(stall[v][0], stall[v][1])), IOU_MAX)


class Shape(unittest.TestCase):
    def test_the_parts_stay_on_the_footprint_and_under_the_clearance(self):
        self.assertEqual(ap.outside_footprint(), [])
        self.assertLessEqual(ap.HEIGHT, CLEARANCE)

    def test_no_face_lies_on_a_tile_seam(self):
        self.assertEqual(ap.faces_on_seams(), [])

    def test_every_coordinate_is_a_whole_unit(self):
        self.assertEqual(ap.off_grid(), [])


class GuardsFailOnWhatTheyStop(unittest.TestCase):
    """Synthetic art: each guard rejects what it exists to stop."""

    def test_a_slice_spilling_into_the_next_column_is_caught(self):
        x0, x1, bottom = zc.building_tile_column(7)
        pixels = {(x1, bottom - 4): (0, 0, 0), (x0, bottom - 1): (0, 0, 0)}
        self.assertEqual(ag.column_misses(pixels, 7), [(x1, bottom - 4)])

    def test_a_slice_floating_above_its_tile_is_caught(self):
        _, _, bottom = zc.building_tile_column(1)
        self.assertGreater(abs(ag.bottom_row_gap({(0, bottom - 9): (0, 0, 0)}, 1)), ROW_TOLERANCE_PX)

    def test_a_face_on_a_seam_is_caught(self):
        part = ap.box("bad", (-16.0, 0.0), (0.0, 4.0), (0.0, 4.0), "tile")
        self.assertEqual(ap.faces_on_seams([part]), ["bad"])

    def test_a_half_unit_edge_is_caught(self):
        part = ap.box("sliver", (-18.0, -14.5), (45.0, 48.0), (8.0, 38.0), "tile")
        self.assertEqual(ap.off_grid([part]), ["sliver"])

    def test_a_part_off_the_footprint_is_caught(self):
        part = ap.box("awning", (40.0, 52.0), (0.0, 4.0), (20.0, 24.0), "white")
        self.assertEqual(ap.outside_footprint([part]), ["awning"])

    def test_the_drink_stalls_blue_is_too_close(self):
        # Ramp 10 is the drink stall's identity: tank glass alone would not tell the house from it.
        drink = sg.identity_ramp(tsg.views("stall_drink")[0][0])
        self.assertLess(sg.hue_gap(10, drink), HUE_GAP_MIN)


if __name__ == "__main__":
    unittest.main()
