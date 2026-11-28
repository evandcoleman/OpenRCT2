"""M26 exhibit-house guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_house_guards.py').

Measured on each theme's committed PNGs (the theme object, or its stage while track A's object does not exist), each
view drawn as the engine draws it (the nine tile slices back to front), with the aquarium's thresholds (D-3010, M24c):
  layout        3 previews, 9 slices for each of the 4 views, then the theme's display-kind icons in theme order
                (D-3732); not a placeholder;
  tiling        no slice leaves its tile's screen column or hangs below its bottom vertex, and its lowest row sits on
                that vertex within 1 px;
  readability   the sign's glyph is at least GLYPH_MIN_PX and stands out from its field by CONTRAST_MIN of luma in all
                four views, and enough glyph survives zoom-1 point sampling;
  distinctness  each theme's identity ramp is the one it is painted in, HUE_GAP_MIN or more from every other theme's
                and the aquarium's, so the houses tell apart at a glance (D-3746); a house is 3 x 3, so against the
                1 x 1 stalls its silhouette is what differs (IoU at most IOU_MAX): a nocturnal house may share the
                toilets' purple, a bird house the information kiosk's teal;
  shape         every part stays inside the 3 x 3 footprint and under the ride's clearance, on whole units, with no
                vertical face on a tile seam, and every colour is in the theme's ramp allowlist (the sprite spec's).
The synthetic cases show the theme guards failing on what they exist to stop; the aquarium guards' own cases cover the
shared tiling and shape checks.
"""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_guards as ag  # noqa: E402
import aquarium_parts as ap  # noqa: E402
import house_guards as hg  # noqa: E402
import house_parts as hp  # noqa: E402
import stall_guards as sg  # noqa: E402
import test_aquarium_guards as tag  # noqa: E402
import test_stall_guards as tsg  # noqa: E402
import zoo_common as zc  # noqa: E402

GLYPH_MIN_PX = tsg.GLYPH_MIN_PX
FIELD_MIN_PX = tsg.FIELD_MIN_PX
CONTRAST_MIN = tsg.CONTRAST_MIN
GLYPH_MIN_PX_ZOOM1 = tsg.GLYPH_MIN_PX_ZOOM1
HUE_GAP_MIN = tag.HUE_GAP_MIN
IOU_MAX = tag.IOU_MAX
ROW_TOLERANCE_PX = tag.ROW_TOLERANCE_PX
SPECS = os.path.join(HERE, "..", "..", "art", "zoo")


def views(theme):
    folder, obj = hg.load(theme)
    return {v: ag.view_pixels(folder, obj, v) for v in range(zc.BUILDING_VIEWS)}


class Layout(unittest.TestCase):
    def test_previews_slices_then_the_theme_kind_icons(self):
        for theme in hp.THEME_ORDER:
            with self.subTest(theme=theme):
                _, obj = hg.load(theme)
                building = len(zc.building_slots())
                self.assertEqual([e["path"] for e in obj["images"][building:]], hg.icon_paths(theme))
                self.assertFalse(any(e["path"].startswith("images/icon_") for e in obj["images"][:building]))
                self.assertFalse(obj.get("placeholderArt", False), f"{theme} is still placeholder art")

    def test_the_kind_order_is_d3732s(self):
        sys.path.insert(0, os.path.join(HERE, "models"))
        import house_icon_parts as hip
        self.assertEqual(hip.THEME_KINDS, hg.THEME_KINDS)
        self.assertEqual(tuple(hg.THEME_KINDS), hp.THEME_ORDER)


class Tiling(unittest.TestCase):
    def test_every_slice_stays_in_its_tile_column_and_stands_on_its_tile(self):
        for theme in hp.THEME_ORDER:
            folder, obj = hg.load(theme)
            for view in range(zc.BUILDING_VIEWS):
                for tile in range(zc.BUILDING_TILES):
                    with self.subTest(theme=theme, view=view, tile=tile):
                        pixels = ag.slice_pixels(folder, obj, view, tile)
                        self.assertTrue(pixels, "an empty slice")
                        self.assertEqual(ag.column_misses(pixels, tile), [])
                        self.assertLessEqual(abs(ag.bottom_row_gap(pixels, tile)), ROW_TOLERANCE_PX)


class Readability(unittest.TestCase):
    def test_every_view_shows_a_readable_sign(self):
        for theme in hp.THEME_ORDER:
            truth = hg.load_truth(theme)
            for view, pixels in views(theme).items():
                glyph, field, contrast, zoom1 = sg.readability(pixels, truth["views"][str(view)])
                with self.subTest(theme=theme, view=view):
                    self.assertGreaterEqual(glyph, GLYPH_MIN_PX)
                    self.assertGreaterEqual(field, FIELD_MIN_PX)
                    self.assertGreaterEqual(contrast, CONTRAST_MIN)
                    self.assertGreaterEqual(zoom1, GLYPH_MIN_PX_ZOOM1)


class Distinctness(unittest.TestCase):
    def test_each_theme_is_painted_in_its_identity_ramp(self):
        for theme in hp.THEME_ORDER:
            for view, pixels in views(theme).items():
                with self.subTest(theme=theme, view=view):
                    self.assertEqual(sg.identity_ramp(pixels), hp.THEMES[theme].identity_ramp)

    def test_the_themes_and_the_aquarium_differ_in_colour(self):
        ramps = {t: hp.THEMES[t].identity_ramp for t in hp.THEME_ORDER}
        ramps["aquarium"] = ap.IDENTITY_RAMP
        self.assertEqual(hg.close_pairs(ramps, HUE_GAP_MIN), [])

    def test_a_house_never_looks_like_a_stall(self):
        for theme in hp.THEME_ORDER:
            ours = views(theme)
            for asset in tsg.STALL_IDS:
                stall = tsg.views(asset)
                for v, pixels in ours.items():
                    with self.subTest(theme=theme, stall=asset, view=v):
                        self.assertLessEqual(sg.iou(set(pixels), sg.placed(stall[v][0], stall[v][1])), IOU_MAX)


class Shape(unittest.TestCase):
    def test_the_parts_stay_on_the_footprint_on_whole_units_off_the_seams(self):
        for theme in hp.THEME_ORDER:
            parts = hp.house(theme)
            with self.subTest(theme=theme):
                self.assertEqual(hp.outside_footprint(parts), [])
                self.assertLessEqual(hp.height(theme), hp.CLEARANCE)
                self.assertEqual(hp.faces_on_seams(parts), [])
                self.assertEqual(hp.off_grid(parts), [])

    def test_every_colour_is_named_and_allowed(self):
        for theme in hp.THEME_ORDER:
            with self.subTest(theme=theme):
                self.assertEqual(hp.unknown_colours(theme), [])
                self.assertEqual(hp.colours_off_allowlist(theme), [])
                with open(os.path.join(SPECS, f"house_{theme}.sprite.json")) as fh:
                    self.assertEqual(tuple(json.load(fh)["rampAllowlist"]), hp.THEMES[theme].ramps)
                self.assertIn(hp.THEMES[theme].identity_ramp, hp.THEMES[theme].ramps)


class GuardsFailOnWhatTheyStop(unittest.TestCase):
    """Synthetic art: each theme guard rejects what it exists to stop."""

    def test_two_themes_in_one_colour_are_caught(self):
        # a nocturnal house repainted in the aquarium's blue, and a jungle house in first aid's green beside the bird
        # house's teal: the first is too close, the second still clears
        self.assertEqual(hg.close_pairs({"nocturnal": 9, "aquarium": 9}, HUE_GAP_MIN), [("aquarium", "nocturnal")])
        self.assertEqual(hg.close_pairs({"jungle": 7, "bird": 15}, HUE_GAP_MIN), [])

    def test_a_glyph_edge_on_a_seam_moves_off_it(self):
        # a run ending on the seam unit would put a vertical face on x = -16
        self.assertEqual(hp._off_seams([(10, hp.SEAM_U[0])]), [(10, hp.SEAM_U[0] + 1)])
        self.assertEqual(hp._off_seams([(hp.SEAM_U[1], 50)]), [(hp.SEAM_U[1] - 1, 50)])

    def test_a_gable_end_on_a_seam_is_caught(self):
        part = hp.gable("bad", (-16.0, 0.0), (-40.0, 40.0), (44.0, 60.0), "roof")
        self.assertEqual(hp.faces_on_seams([part]), ["bad"])

    def test_an_unnamed_colour_is_caught(self):
        part = hp.box("odd", (0.0, 4.0), (0.0, 4.0), (0.0, 4.0), "chartreuse")
        self.assertEqual(hp.unknown_colours("bird", [part]), ["odd"])

if __name__ == "__main__":
    unittest.main()
