"""zoo_palette: per-asset ramp allowlist (M14, D-2403). python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_palette as zp  # noqa: E402

GREY_RAMP = 0  # indices 10..21
NEAR_BLACK = (15, 12, 12)  # a shaded near-black stripe as the zebra renders it
WARM_GREY = (128, 124, 118)  # a shaded stone face


class RampAllowlistTests(unittest.TestCase):
    def test_without_an_allowlist_near_black_snaps_to_dark_red(self):
        self.assertEqual(zp.nearest_rgb(NEAR_BLACK), (35, 0, 0))

    def test_grey_allowlist_keeps_near_black_in_the_grey_ramp(self):
        self.assertEqual(zp.nearest_rgb(NEAR_BLACK, (GREY_RAMP,)), zp.standard_palette()[10])

    def test_allowlist_picks_only_from_the_listed_ramps(self):
        index_of = {rgb: i for i, rgb in enumerate(zp.standard_palette())}
        for ramps in ((17,), (2, 17)):
            index = index_of[zp.nearest_rgb(WARM_GREY, ramps)]
            self.assertIn((index - 10) // 12, ramps)

    def test_quantise_row_applies_the_allowlist(self):
        row = bytes((*NEAR_BLACK, 255))
        self.assertEqual(zp.quantise_row(row, (GREY_RAMP,))[:3], bytes(zp.standard_palette()[10]))

    def test_allowlist_rejects_remap_and_unknown_ramps(self):
        for bad in ((3,), (16,), (19,), (-1,)):
            with self.assertRaises(ValueError):
                zp.allowed_entries(bad)


if __name__ == "__main__":
    unittest.main()
