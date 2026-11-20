"""M24b aquarium icon guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_aquarium_icon_guards.py').

Measured on the committed object PNGs as the Tanks page draws them (aquarium_icon_guards.py), within each group (the
four tanks, the four species):
  original      every icon is rendered art in its slot (species image 0, the aquarium's last four images in TankKind
                order), and no target object is still a placeholder;
  cell          each icon fits its window cell (20 x 20 species, 24 x 24 tanks) and fills most of it;
  distinctness  identity ramps (the most used ramp outside the shared greys and browns) at least HUE_GAP_MIN apart, and
                silhouettes overlapping by at most IOU_MAX, pair by pair;
  readability   at window size the icon's edge stands out from the ride window's page colour by CONTRAST_MIN of luma,
                and it has at least MIN_COLOURS colours (a picture, not a blob).
These ran red on the M24a placeholders (D-3441): no tank icons at all, the species flagged placeholder art.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_icon_guards as ig  # noqa: E402
import aquarium_icon_parts as ip  # noqa: E402

# Thresholds (plan step 14): hue 18 degrees and IoU 0.90 as the stall and kiosk guards (D-3010, D-3349); contrast 50 as
# the sign readability guard. Calibrated on the first committed icons; the measured values are in D-3442.
HUE_GAP_MIN = 18.0
IOU_MAX = 0.90
CONTRAST_MIN = 50.0
MIN_COLOURS = 4
# An icon fills at least this share of its cell's longer side: a speck in the corner reads as nothing.
FILL_MIN = 0.75


def groups():
    return ("tank", "species")


class OriginalArt(unittest.TestCase):
    def test_every_icon_is_in_its_slot(self):
        for icon in ip.ICONS:
            with self.subTest(icon=icon.name):
                self.assertIsNotNone(ig.icon_entry(icon)[1], f"{icon.name}: no icon in {icon.target} ({icon.slot})")

    def test_tank_icons_are_the_aquariums_last_images_in_tank_order(self):
        _, obj = ig.sg.load_object(ig.AQUARIUM_ID)
        tail = [e["path"] for e in obj["images"][-len(ip.TANK_ORDER):]]
        self.assertEqual(tail, [f"images/icon_{name}.png" for name in ip.TANK_ORDER])

    def test_no_species_is_a_placeholder(self):
        for icon in ip.ICONS:
            if icon.group == "species":
                with self.subTest(icon=icon.name):
                    self.assertFalse(ig.is_placeholder(icon), f"{icon.target} is still placeholder art")


class Cell(unittest.TestCase):
    def test_each_icon_fits_and_fills_its_cell(self):
        for icon in ip.ICONS:
            with self.subTest(icon=icon.name):
                px = ig.pixels(icon)
                self.assertTrue(px, f"{icon.name}: no pixels")
                x0, y0, x1, y1 = ig.extent(px)
                w, h = icon.cell
                self.assertTrue(x0 >= 0 and y0 >= 0 and x1 <= w and y1 <= h,
                                f"{icon.name}: covers {(x0, y0, x1, y1)}, the cell is {w} x {h}")
                self.assertGreaterEqual(max(x1 - x0, y1 - y0), FILL_MIN * max(w, h), f"{icon.name}: too small")


class Distinctness(unittest.TestCase):
    def test_identity_ramps_are_the_designed_ones(self):
        for icon in ip.ICONS:
            with self.subTest(icon=icon.name):
                self.assertEqual(ig.identity_hue(ig.pixels(icon) or {})[0], icon.ramps[0])

    def test_identity_hues_are_apart(self):
        for group in groups():
            for a, b, gap in ig.hue_pairs(group):
                with self.subTest(pair=(a, b)):
                    self.assertGreaterEqual(gap, HUE_GAP_MIN, f"{a} and {b} are {gap:.1f} degrees apart")

    def test_silhouettes_are_distinct(self):
        for group in groups():
            for a, b, iou in ig.iou_pairs(group):
                with self.subTest(pair=(a, b)):
                    self.assertLessEqual(iou, IOU_MAX, f"{a} and {b} overlap {iou:.2f}")


class Readability(unittest.TestCase):
    def test_each_icon_stands_out_from_the_page(self):
        for icon in ip.ICONS:
            with self.subTest(icon=icon.name):
                px = ig.pixels(icon) or {}
                self.assertGreaterEqual(ig.page_contrast(px), CONTRAST_MIN)
                self.assertGreaterEqual(ig.colour_count(px), MIN_COLOURS)


class GuardsFailOnWhatTheyStop(unittest.TestCase):
    """Synthetic icons: each guard rejects the art it exists to stop."""

    def square(self, rgb, size=20):
        return {(x, y): rgb for x in range(size) for y in range(size)}

    def test_a_flat_page_coloured_square_is_unreadable(self):
        px = self.square(ig.page_colour())
        self.assertLess(ig.page_contrast(px), CONTRAST_MIN)
        self.assertLess(ig.colour_count(px), MIN_COLOURS)

    def test_the_same_shape_twice_overlaps_completely(self):
        a = set(self.square((0, 0, 0)))
        self.assertGreater(ig.sg.iou(a, set(a)), IOU_MAX)

    def test_neighbouring_ramps_are_too_close(self):
        # Orange (14) and light brown-orange (8): 5 degrees apart.
        self.assertLess(ig.sg.hue_gap(14, 8), HUE_GAP_MIN)


if __name__ == "__main__":
    unittest.main()
