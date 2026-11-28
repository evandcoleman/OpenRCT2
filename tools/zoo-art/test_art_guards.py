"""M14 art guards on the committed packaged objects (D-2402).

  python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'

Each guard reads `data/zoo/objects` through art_guards, as the engine imports it, so it holds for the art that ships
and needs no Blender. Thresholds and the numbers they were calibrated on are in docs/zoo/DECISIONS.md (D-24xx).
Readability of animals and staff stays with verify_sprites, which judges the render geometry's tallest view (D-2402).
"""
import json
import os
import re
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


def assets_with(key: str) -> list:
    return [asset for asset in ag.zc.ASSET_IDS if key in ag.sprite_spec(asset)]


class StripeTests(unittest.TestCase):
    def test_striped_hides_show_bold_stripes_on_the_barrel_in_every_view(self):
        """D-2410: on walk frame 0 of each view, the barrel shows both stripe and hide in real shares, with at least
        one stripe bounded by hide in a row (`pattern` in the asset's .sprite.json). A foal's barrel is about 5 px long,
        too short for hide on both sides of a stripe, so `juvenileMinBands` relaxes that rule for the young."""
        self.assertIn("zebra", assets_with("pattern"))
        for asset in assets_with("pattern"):
            pattern = ag.sprite_spec(asset)["pattern"]
            for age in ("adult", ag.JUVENILE):
                for direction in ag.DIRECTIONS:
                    sprite = ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "walk", 0, direction, age))
                    window = ag.barrel_window(sprite, pattern, direction, ag.model_scale(asset, age))
                    dark, light, bands = ag.stripe_stats(window, pattern)
                    with self.subTest(asset=asset, age=age, direction=direction, dark=dark, light=light, bands=bands):
                        self.assertGreaterEqual(dark, pattern["minDarkShare"])
                        self.assertGreaterEqual(light, pattern["minLightShare"])
                        min_bands = pattern["juvenileMinBands"] if age == ag.JUVENILE else pattern["minBands"]
                        self.assertGreaterEqual(bands, min_bands)


class SilhouetteTests(unittest.TestCase):
    def test_bulky_animals_fill_their_box_in_every_view(self):
        """D-2412: walk frame 0 of each adult view is at least `minAspect` tall for its width and fills at least
        `minFill` of its bbox; the idle (readability) frame stands `idleHeight` px. Juveniles share the model, and
        their 5-8 px sprites do not separate a loaf from a lizard (the M13 pup filled 0.65 in d1)."""
        self.assertIn("capybara", assets_with("silhouette"))
        for asset in assets_with("silhouette"):
            rule = ag.sprite_spec(asset)["silhouette"]
            for direction in ag.DIRECTIONS:
                sprite = ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "walk", 0, direction))
                aspect, fill = ag.silhouette_shape(sprite)
                with self.subTest(asset=asset, direction=direction, aspect=aspect, fill=fill):
                    self.assertGreaterEqual(aspect, rule["minAspect"])
                    self.assertGreaterEqual(fill, rule["minFill"])
            with self.subTest(asset=asset, idle=True):
                self.assertEqual(ag.sprite_height(ag.readability_sprite(asset)), rule["idleHeight"])


# Readability (D-2008) as verify_sprites applies it, here for scenery on the packaged images (M14, D-2414)
READABILITY_MIN_HEIGHT = 8
READABILITY_MIN_GROUPS = 2
READABILITY_MIN_GROUP_SHARE = 0.15
READABILITY_MIN_LUMA_SPAN = 64.0
MODELS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "models")


def readability_problems(sprite: ag.Sprite) -> list:
    shares = sorted(ag.tone_shares(sprite).values(), reverse=True)
    lumas = [ag.luma_of(i) for i in sprite.pixels.values()]
    problems = []
    if ag.sprite_height(sprite) < READABILITY_MIN_HEIGHT:
        problems.append(f"height {ag.sprite_height(sprite)}")
    if sum(1 for share in shares if share >= READABILITY_MIN_GROUP_SHARE) < READABILITY_MIN_GROUPS:
        problems.append(f"tone groups {[round(share, 2) for share in shares[:4]]}")
    if max(lumas) - min(lumas) < READABILITY_MIN_LUMA_SPAN:
        problems.append(f"luma span {max(lumas) - min(lumas):.1f}")
    return problems


class SceneryTests(unittest.TestCase):
    def test_scenery_reads_in_every_view_at_zoom_0(self):
        """Every view, not only the tallest: a scenery object is placed in any rotation."""
        for asset in ag.zc.ASSET_IDS:
            if ag.asset_kind(asset) != "scenery":
                continue
            for direction in ag.DIRECTIONS:
                sprite = ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "scenery", 0, direction))
                with self.subTest(asset=asset, direction=direction):
                    self.assertEqual(readability_problems(sprite), [])

    def test_no_model_is_still_a_placeholder(self):
        """M14 closes the M10 deferral: every shipped asset's model is final (its docstring does not say Placeholder)."""
        for asset in ag.zc.ASSET_IDS:
            with open(os.path.join(MODELS, f"{asset}.py"), encoding="utf-8") as handle:
                header = handle.read().split('"""')[1]
            with self.subTest(asset=asset):
                self.assertNotIn("placeholder", header.lower())


def animation_ramps(spec: dict, path: str) -> list:
    """The ramps an image may use: its animation's own `rampAllowlist` (D-3610), else the asset's."""
    for anim, info in spec.get("animations", {}).items():
        if "rampAllowlist" in info and re.search(rf"_{anim}_f\d\d_d\d\.png$", path):
            return info["rampAllowlist"]
    return spec["rampAllowlist"]


class RampAllowlistTests(unittest.TestCase):
    def test_an_animation_may_widen_its_ramps_and_no_other_frame_takes_them(self):
        spec = {"rampAllowlist": [8, 17], "animations": {"walk": {}, "swim": {"rampAllowlist": [8, 17, 0, 4]}}}
        self.assertEqual(animation_ramps(spec, "images/capybara_swim_f03_d2.png"), [8, 17, 0, 4])
        self.assertEqual(animation_ramps(spec, "images/capybara_z1_juvenile_swim_f03_d2.png"), [8, 17, 0, 4])
        self.assertEqual(animation_ramps(spec, "images/capybara_walk_f03_d2.png"), [8, 17])
        self.assertEqual(animation_ramps(spec, "images/capybara_dung.png"), [8, 17])

    def test_every_unmasked_pixel_of_an_allowlisted_asset_is_in_its_ramps(self):
        """D-2403: the quantiser honoured the asset's `rampAllowlist` in every packaged image, zoom images included."""
        for asset in assets_with("rampAllowlist"):
            spec = ag.sprite_spec(asset)
            object_id = ag.zc.ASSET_IDS[asset]
            stray = {}
            dung = ag.object_json(object_id).get("properties", {}).get("dungImage")
            for n, entry in enumerate(ag.object_json(object_id)["images"]):
                if n == dung:
                    continue  # the dung pile is drawn by make_dung.py, not rendered
                if entry["path"].startswith("images/icon_"):
                    continue  # a window icon merged in from the aquarium_icons asset, with its own ramps (D-3443)
                ramps = set(animation_ramps(spec, entry["path"]))
                for index in ag.load_sprite(object_id, entry["path"]).pixels.values():
                    ramp = ag.ramp_of(index)
                    if ramp not in ramps and not str(ramp).endswith("Remap"):
                        stray[ramp] = stray.get(ramp, 0) + 1
            with self.subTest(asset=asset):
                self.assertEqual(stray, {})


GENERATED_PROPERTIES = {"animations", "juvenileAnimations", "dungImage", "shadowImage"}  # written by the packager


def gameplay_fields(obj: dict) -> dict:
    fields = {k: v for k, v in obj.items() if k not in ("images", "properties", "animationGroups")}
    fields.update({f"properties.{k}": v for k, v in obj.get("properties", {}).items() if k not in GENERATED_PROPERTIES})
    return fields


class TemplateTests(unittest.TestCase):
    def test_art_templates_carry_the_shipped_gameplay_values(self):
        """D-2409: packaging copies art/zoo/<asset>.object.json over the shipped object, so a value tuned only in
        data/zoo/objects (M12's illnessChance) would silently revert on the next art rebuild."""
        for asset, object_id in ag.zc.ASSET_IDS.items():
            if ag.sprite_spec(asset)["kind"] == "icon":
                continue  # window icons are merged into their targets, never packaged from a template (M24b)
            if ag.sprite_spec(asset).get("package") == "merge":
                continue  # nor are exhibit houses: their images merge into the theme object (M26, D-3746)
            with self.subTest(asset=asset):
                with open(os.path.join(ag.ART, f"{asset}.object.json"), encoding="utf-8") as handle:
                    template = json.load(handle)
                self.assertEqual(gameplay_fields(template), gameplay_fields(ag.object_json(object_id)))


if __name__ == "__main__":
    unittest.main()
