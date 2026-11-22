"""Land-species art guards (S0, new species): python3 -I -m unittest discover -s tools/zoo-art -p 'test_land_guards.py'."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_guards as ag  # noqa: E402
import land_guards as lg  # noqa: E402


class LandGuardsCoverEveryPenSpecies(unittest.TestCase):
    def test_walkers_are_exactly_the_pen_species_in_assets_txt(self):
        self.assertEqual(sorted(lg.WALKERS), sorted(lg.pen_species_in_assets()))

    def test_every_walker_has_art(self):
        for asset in lg.WALKERS:
            with self.subTest(asset=asset):
                self.assertIn(asset, ag.zc.ASSET_IDS)


class GuardsCatchBadArt(unittest.TestCase):
    def setUp(self):
        self.sprite = ag.sprite_set(lg.WALKERS[0]).readability

    def test_a_twin_is_not_distinct(self):
        self.assertFalse(ag.frames_distinct(self.sprite, self.sprite._replace(path="twin")))

    def test_a_one_colour_speck_is_unreadable(self):
        speck = self.sprite._replace(pixels={p: 10 for p in list(self.sprite.pixels)[:3]})
        self.assertNotEqual(lg.readability_problems(speck), [])

    def test_an_opaque_edge_pixel_is_a_crop(self):
        self.assertEqual(lg.crop_problems((8, 8), {(0, 0): 10}), [])
        self.assertNotEqual(lg.crop_problems((8, 8), {(-4, 0): 10}), [])
        self.assertNotEqual(lg.crop_problems((8, 8), {(0, 3): 10}), [])


class LandSpeciesArt(unittest.TestCase):
    def test_every_walker_is_distinct_from_the_rest_of_the_roster(self):
        confusable = {f"{a.name} vs {b.name}": ag.confusable_frames(a, b) for a, b in lg.roster_pairs()
                      if ag.confusable_frames(a, b)}
        self.assertEqual(confusable, {})

    def test_every_walker_reads_in_every_view(self):
        for asset in lg.WALKERS:
            for age, sets in lg.age_sets(asset):
                for sprite in sets.views + (sets.readability,):
                    with self.subTest(asset=asset, age=age, path=sprite.path):
                        self.assertEqual(lg.readability_problems(sprite), [])

    def test_no_walker_image_touches_the_canvas_edge(self):
        problems = {asset: lg.image_crop_problems(asset) for asset in lg.WALKERS}
        self.assertEqual({k: v for k, v in problems.items() if v}, {})


if __name__ == "__main__":
    unittest.main()
