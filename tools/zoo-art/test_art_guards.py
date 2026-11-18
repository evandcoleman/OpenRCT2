"""M14 art guards on the committed packaged objects (D-2402).

  python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'

Each guard reads `data/zoo/objects` through art_guards, as the engine imports it, so it holds for the art that ships
and needs no Blender. Thresholds and the numbers they were calibrated on are in docs/zoo/DECISIONS.md (D-24xx).
Readability of animals and staff stays with verify_sprites, which judges the render geometry's tallest view (D-2402).
"""
import json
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


class DistinctnessTests(unittest.TestCase):
    def test_every_pair_of_sprites_from_different_assets_is_distinct_at_zoom_0(self):
        """D-2401: animals (adult and juvenile), staff and scenery; an adult and its own juvenile are not compared."""
        sets = ag.all_sprite_sets()
        confusable = {}
        for i, a in enumerate(sets):
            for b in sets[i + 1:]:
                if a.asset != b.asset and ag.confusable_frames(a, b):
                    confusable[f"{a.name} vs {b.name}"] = ag.confusable_frames(a, b)
        self.assertEqual(confusable, {})


GENERATED_PROPERTIES = {"animations", "juvenileAnimations", "dungImage"}  # written by the packager


def gameplay_fields(obj: dict) -> dict:
    fields = {k: v for k, v in obj.items() if k not in ("images", "properties", "animationGroups")}
    fields.update({f"properties.{k}": v for k, v in obj.get("properties", {}).items() if k not in GENERATED_PROPERTIES})
    return fields


class TemplateTests(unittest.TestCase):
    def test_art_templates_carry_the_shipped_gameplay_values(self):
        """D-2409: packaging copies art/zoo/<asset>.object.json over the shipped object, so a value tuned only in
        data/zoo/objects (M12's illnessChance) would silently revert on the next art rebuild."""
        for asset, object_id in ag.zc.ASSET_IDS.items():
            with self.subTest(asset=asset):
                with open(os.path.join(ag.ART, f"{asset}.object.json"), encoding="utf-8") as handle:
                    template = json.load(handle)
                self.assertEqual(gameplay_fields(template), gameplay_fields(ag.object_json(object_id)))


if __name__ == "__main__":
    unittest.main()
