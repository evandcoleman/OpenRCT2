"""M14 art guards on the committed packaged objects (D-2402).

  python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'

Each guard reads `data/zoo/objects` through art_guards, as the engine imports it, so it holds for the art that ships
and needs no Blender. Thresholds and the numbers they were calibrated on are in docs/zoo/DECISIONS.md (D-24xx).
Readability of animals and staff stays with verify_sprites, which judges the render geometry's tallest view (D-2402).
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_guards as ag  # noqa: E402


class HarnessTests(unittest.TestCase):
    def test_every_sprite_set_has_four_drawn_views_and_a_readability_frame(self):
        sets = ag.all_sprite_sets()
        names = {s.name for s in sets}
        self.assertIn("meerkat/juvenile", names)
        self.assertIn("rock", names)
        self.assertNotIn("fence_stone", names)
        for sprite_set in sets:
            with self.subTest(sprite_set=sprite_set.name):
                self.assertEqual(len(sprite_set.views), 4)
                self.assertTrue(all(view.pixels for view in sprite_set.views))
                self.assertIn(f"_{ag.readability_anim(sprite_set.kind)}_f00_", sprite_set.readability.path)
                self.assertEqual(sprite_set.age == "juvenile", "_juvenile_" in sprite_set.readability.path)


if __name__ == "__main__":
    unittest.main()
