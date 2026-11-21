"""Zoo award icon guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_award_icons.py'), D-3563.

Measured on the committed PNGs of zoo.scenery_group.care as the park window's awards page draws them
(award_icon_guards.py), on the page's own colour:
  slots         images 2..11 of the group are the ten icons in award id order (17..26), after its two own images;
  palette       every pixel is a 'normal' palette colour, so the image importer keeps it exactly;
  cell          each icon is non-blank, fits the 28 x 28 award cell and fills most of it;
  distinctness  identity ramps (the most used ramp outside the shared greys and browns) are the designed ones and at
                least HUE_GAP_MIN apart; silhouettes overlap by at most IOU_MAX; and at least PIXEL_DIFF_MIN of the
                cell looks different on the page, pair by pair;
  readability   the icon's edge stands out from the page by CONTRAST_MIN of luma, its body does not melt into the
                page, and it has at least MIN_COLOURS colours (a picture, not a blob).
Before make_award_icons.py packaged them, the group had no images past its preview, so every per-icon test failed.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import award_icon_guards as ag  # noqa: E402
import make_award_icons as mi  # noqa: E402
import zoo_palette as zp  # noqa: E402

# Thresholds. Hue 18 degrees, IoU 0.90 and contrast 50 as the aquarium icon guards (D-3442). The rest are calibrated
# on the first committed icons (D-3563): closest hue pair 19.5 (breeding / worst care), largest IoU 0.83 (gentle
# rides / walk-through), smallest pixel difference 0.48 (encounters / aquarium), every body 100% apart from the page,
# 7..17 colours, edge contrast 59..61.
HUE_GAP_MIN = 18.0
IOU_MAX = 0.90
PIXEL_DIFF_MIN = 0.30
CONTRAST_MIN = 50.0
BODY_APART_MIN = 0.85
MIN_COLOURS = 5
FILL_MIN = 0.75  # an icon's longer side is at least this share of the cell: RCT2's badges are 26..28 px


def table():
    return {icon.name: ag.pixels(icon) for icon in mi.ICONS}


class Slots(unittest.TestCase):
    def test_award_ids_map_to_consecutive_images_after_the_groups_own(self):
        self.assertEqual(mi.AWARD_IMAGE_INDEX, {award_id: award_id - 15 for award_id in range(17, 27)})

    def test_the_groups_images_are_its_own_two_then_the_icons_in_award_order(self):
        paths = [e["path"] for e in ag.image_entries()]
        self.assertEqual(len(paths), mi.FIRST_IMAGE + len(mi.ICONS))
        self.assertFalse(any(p.startswith(mi.IMAGE_PREFIX) for p in paths[:mi.FIRST_IMAGE]))
        self.assertEqual(paths[mi.FIRST_IMAGE:], [mi.entry_path(icon) for icon in mi.ICONS])

    def test_packaging_is_idempotent(self):
        before = ag.image_entries()
        self.assertEqual(mi.merged_images(before, before[mi.FIRST_IMAGE:]), before)


class Palette(unittest.TestCase):
    def test_every_pixel_is_a_normal_palette_colour(self):
        palette = zp.standard_palette()
        normal = {palette[i] for i in range(256) if zp.index_type(i) == "normal"}
        for name, px in table().items():
            with self.subTest(icon=name):
                stray = {rgb for rgb in px.values() if rgb not in normal}
                self.assertFalse(stray, f"{name}: colours the importer would change {sorted(stray)[:4]}")


class Cell(unittest.TestCase):
    def test_each_icon_is_non_blank_fits_and_fills_its_cell(self):
        for name, px in table().items():
            with self.subTest(icon=name):
                self.assertTrue(px, f"{name}: no pixels")
                x0, y0, x1, y1 = ag.extent(px)
                self.assertTrue(x0 >= 0 and y0 >= 0 and x1 <= mi.CELL and y1 <= mi.CELL,
                                f"{name}: covers {(x0, y0, x1, y1)}, the cell is {mi.CELL} x {mi.CELL}")
                self.assertGreaterEqual(max(x1 - x0, y1 - y0), FILL_MIN * mi.CELL, f"{name}: too small")


class Distinctness(unittest.TestCase):
    def test_identity_ramps_are_the_designed_ones(self):
        for icon in mi.ICONS:
            with self.subTest(icon=icon.name):
                self.assertEqual(ag.identity_ramp(ag.pixels(icon)), icon.ramp)

    def test_identity_hues_are_apart(self):
        for a, b, gap in ag.hue_pairs(table()):
            with self.subTest(pair=(a, b)):
                self.assertGreaterEqual(gap, HUE_GAP_MIN, f"{a} and {b} are {gap:.1f} degrees apart")

    def test_silhouettes_are_distinct(self):
        for a, b, iou in ag.iou_pairs(table()):
            with self.subTest(pair=(a, b)):
                self.assertLessEqual(iou, IOU_MAX, f"{a} and {b} overlap {iou:.2f}")

    def test_pixels_differ_on_the_page(self):
        for a, b, share in ag.difference_pairs(table(), ag.page_colour()):
            with self.subTest(pair=(a, b)):
                self.assertGreaterEqual(share, PIXEL_DIFF_MIN, f"{a} and {b} differ in only {share:.0%} of the cell")


class Readability(unittest.TestCase):
    def test_each_icon_stands_out_from_the_awards_page(self):
        page = ag.page_colour()
        for name, px in table().items():
            with self.subTest(icon=name):
                self.assertGreaterEqual(ag.page_contrast(px, page), CONTRAST_MIN)
                self.assertGreaterEqual(ag.body_share_apart(px, page), BODY_APART_MIN)
                self.assertGreaterEqual(ag.colour_count(px), MIN_COLOURS)


class GuardsFailOnWhatTheyStop(unittest.TestCase):
    """Synthetic icons: each guard rejects the art it exists to stop."""

    def square(self, rgb, size=20):
        return {(x, y): rgb for x in range(size) for y in range(size)}

    def test_the_page_is_the_park_windows_dark_yellow(self):
        self.assertEqual(ag.page_colour(), zp.standard_palette()[49])

    def test_a_flat_page_coloured_square_is_unreadable(self):
        page = ag.page_colour()
        px = self.square(page)
        self.assertLess(ag.page_contrast(px, page), CONTRAST_MIN)
        self.assertLess(ag.body_share_apart(px, page), BODY_APART_MIN)
        self.assertLess(ag.colour_count(px), MIN_COLOURS)

    def test_the_same_icon_twice_is_rejected(self):
        a = self.square((0, 0, 0))
        self.assertGreater(ag.sg.iou(set(a), set(a)), IOU_MAX)
        self.assertLess(ag.pixel_difference(a, dict(a), ag.page_colour()), PIXEL_DIFF_MIN)

    def test_a_recolour_alone_is_rejected_by_the_silhouette_guard(self):
        a, b = self.square((0, 0, 0)), self.square((240, 240, 240))
        self.assertGreater(ag.sg.iou(set(a), set(b)), IOU_MAX)

    def test_neighbouring_ramps_are_too_close(self):
        # Olive (1) and the remap gold (3) are 17.7 degrees apart.
        self.assertLess(ag.sg.hue_gap(1, 3), HUE_GAP_MIN)

    def test_a_blank_canvas_cannot_be_packaged(self):
        with self.assertRaises(ValueError):
            mi.Canvas(mi.CELL, mi.CELL).bbox()


if __name__ == "__main__":
    unittest.main()
