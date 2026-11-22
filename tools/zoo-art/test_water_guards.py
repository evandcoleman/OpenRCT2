"""M21b water-exhibit art guards (D-3120): python3 -I -m unittest discover -s tools/zoo-art -p 'test_water_guards.py'.

Measured on the committed object PNGs and sprite-truth files through water_guards (see its docstring for the measures
and the calibration). GuardsCatchBadArt runs each guard on synthetic art it must refuse; the other classes hold the
shipped art to the same guards.
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_guards as ag  # noqa: E402
import water_guards as wg  # noqa: E402

AGES = ("adult", ag.JUVENILE)


def recoloured(sprite: ag.Sprite, index: int) -> ag.Sprite:
    return sprite._replace(pixels={p: index for p in sprite.pixels})


def shifted(sprite: ag.Sprite, dy: int) -> ag.Sprite:
    return sprite._replace(pixels={(x, y + dy): i for (x, y), i in sprite.pixels.items()})


class GuardsCatchBadArt(unittest.TestCase):
    """Red cases: each guard on synthetic art it must refuse."""

    def setUp(self):
        self.otter = wg.swim_sprite("otter", 0, 1)
        self.penguin = wg.swim_sprite("humboldt_penguin", 0, 1)

    def test_a_one_colour_swimmer_is_unreadable(self):
        problems = wg.readability_problems(recoloured(self.otter, next(iter(self.otter.pixels.values()))))
        self.assertTrue(any(p.startswith("tone groups") for p in problems), problems)
        self.assertTrue(any(p.startswith("luma span") for p in problems), problems)

    def test_a_speck_in_the_water_is_unreadable(self):
        bottom = max(y for _, y in self.otter.pixels)
        speck = self.otter._replace(pixels={p: i for p, i in self.otter.pixels.items() if p[1] >= bottom - 1})
        self.assertIn("height", " ".join(wg.readability_problems(speck)))

    def test_an_otter_painted_like_a_penguin_is_not_distinct(self):
        twin = self.otter._replace(path="twin")
        self.assertFalse(ag.frames_distinct(self.otter, twin))
        self.assertFalse(ag.frames_distinct(recoloured(self.otter, 10), recoloured(self.otter, 10)))

    def test_a_capybara_swimming_on_all_fours_is_not_low_in_the_water(self):
        standing = ag.load_sprite(ag.zc.ASSET_IDS["capybara"], ag.image_path("capybara", "idle", 0, 1))
        walking = ag.load_sprite(ag.zc.ASSET_IDS["capybara"], ag.image_path("capybara", "walk", 0, 1))
        self.assertIn("rises", " ".join(wg.low_in_water_problems("capybara", walking, standing)))
        self.assertIn("no coat", " ".join(wg.low_in_water_problems("capybara", recoloured(walking, 10), standing)))

    def test_an_elephant_standing_in_the_water_is_not_low_even_with_its_trunk_allowance(self):
        standing = ag.load_sprite(ag.zc.ASSET_IDS["elephant"], ag.image_path("elephant", "idle", 0, 1))
        walking = ag.load_sprite(ag.zc.ASSET_IDS["elephant"], ag.image_path("elephant", "walk", 0, 1))
        self.assertGreater(wg.rise_limit("elephant"), wg.SWIM_MAX_RISE_SHARE)
        self.assertEqual(wg.rise_limit("capybara"), wg.SWIM_MAX_RISE_SHARE)
        self.assertIn("rises", " ".join(wg.low_in_water_problems("elephant", walking, standing)))

    def test_an_uncut_swimmer_fails_the_waterline(self):
        truth = next(t for t in wg.truth_images("otter") if t["anim"] == "swim" and t["frame"] == 0 and t["dir"] == 1)
        self.assertEqual(wg.waterline_problems(self.otter, truth), [])
        uncut = dict(truth, zMin=-5.0)
        self.assertIn("is not the water surface", " ".join(wg.waterline_problems(self.otter, uncut)))
        unflagged = {k: v for k, v in truth.items() if k != "waterline"}
        self.assertIn("not cut", " ".join(wg.waterline_problems(self.otter, unflagged)))

    def test_a_swimmer_drawn_below_the_surface_fails_the_waterline(self):
        truth = next(t for t in wg.truth_images("otter") if t["anim"] == "swim" and t["frame"] == 0 and t["dir"] == 1)
        problems = wg.waterline_problems(shifted(self.otter, 3), truth)
        self.assertIn("is not the projected waterline", " ".join(problems))

    def test_a_flamingo_standing_on_the_water_is_not_wading(self):
        standing = ag.load_sprite(ag.zc.ASSET_IDS["flamingo"], ag.image_path("flamingo", "idle", 0, 1))
        self.assertIn("legs not cut", " ".join(wg.wade_problems("flamingo", standing, standing)))

    def test_a_flamingo_sunk_to_its_body_is_not_wading(self):
        standing = ag.load_sprite(ag.zc.ASSET_IDS["flamingo"], ag.image_path("flamingo", "idle", 0, 1))
        top = min(y for _, y in standing.pixels)
        depth = (wg.rise_above_anchor(standing) + 1) // 2
        sunk = standing._replace(pixels={(x, y + depth): i for (x, y), i in standing.pixels.items() if y + depth < 0})
        self.assertLess(min(y for _, y in sunk.pixels), 0)
        self.assertGreater(min(y for _, y in sunk.pixels), top)
        self.assertIn("body in the water", " ".join(wg.wade_problems("flamingo", sunk, standing)))

    def test_a_flamingo_without_shins_above_the_water_is_not_wading(self):
        standing = ag.load_sprite(ag.zc.ASSET_IDS["flamingo"], ag.image_path("flamingo", "idle", 0, 1))
        self.assertTrue(wg.legs_above_water("flamingo", standing))
        rows = {}
        for (_, y) in standing.pixels:
            rows[y] = rows.get(y, 0) + 1
        belly = max(y for y, width in rows.items() if width > wg.WADE_SHIN_MAX_PX)  # the body's lowest row
        legless = standing._replace(pixels={p: i for p, i in standing.pixels.items() if p[1] <= belly})
        self.assertIn("no legs", " ".join(wg.wade_problems("flamingo", legless, standing)))

    def test_a_missing_or_spilling_pane_fails(self):
        frame = wg.wall_sprite(wg.FRAME_SLOTS["x"])
        pane = wg.wall_sprite(wg.FRAME_SLOTS["x"] + wg.GLASS_OFFSET)
        half = pane._replace(pixels={p: i for p, i in pane.pixels.items() if p[0] < sum(x for x, _ in pane.pixels) / len(pane.pixels)})
        self.assertLess(wg.pane_measures(frame, half)[0], wg.PANE_MIN_COVER)
        self.assertLess(wg.pane_measures(frame, pane._replace(pixels={}))[0], wg.PANE_MIN_COVER)
        self.assertGreater(wg.pane_measures(frame, shifted(pane, 12))[1], wg.PANE_SPILL_MAX_PX)

    def test_a_species_that_swims_but_is_not_listed_is_reported(self):
        art = {"otter": {"gaits": {"swim": 0.8}}, "tiger": {"gaits": {"swim": 0.6}}, "zebra": {"gaits": {"run": 0.9}}}
        self.assertEqual(wg.roster_problems(("otter",), art), ["tiger swims in its object data but is not in SWIMMERS"])

    def test_a_listed_swimmer_that_cannot_swim_is_reported(self):
        art = {"otter": {"gaits": {"swim": 0.8}}, "zebra": {"gaits": {"run": 0.9}}}
        self.assertEqual(wg.roster_problems(("otter", "zebra"), art), ["zebra is in SWIMMERS but its object data has no swim gait"])

    def test_a_swimmer_without_swim_frames_or_waterline_is_reported(self):
        good = {"animations": {"swim": {"frames": 8, "waterline": True}}}
        self.assertEqual(wg.swim_spec_problems("x", good, {"swim": {"frameOffsets": list(range(8))}}), [])
        no_swim = {"animations": {"walk": {"frames": 8}}}
        self.assertIn("swim", " ".join(wg.swim_spec_problems("x", no_swim, {})))
        uncut = {"animations": {"swim": {"frames": 8}}}
        self.assertIn("waterline", " ".join(wg.swim_spec_problems("x", uncut, {"swim": {"frameOffsets": list(range(8))}})))
        short = {"animations": {"swim": {"frames": 6, "waterline": True}}}
        self.assertIn("8 frames", " ".join(wg.swim_spec_problems("x", short, {"swim": {"frameOffsets": list(range(8))}})))
        self.assertIn("juvenile", " ".join(wg.swim_spec_problems("x", good, None)))


class SwimArtTests(unittest.TestCase):
    def test_swimmers_match_object_data(self):
        """D-3653: SWIMMERS is computed from each asset's object data; a species that gains a swim gait must be listed
        and carry adult and juvenile swim at 8 frames plus a waterline."""
        self.assertEqual(wg.roster_problems(wg.SWIMMERS, wg.art_object_properties()), [])
        for asset in wg.swimmers_from_data():
            with self.subTest(asset=asset):
                self.assertEqual(wg.swim_spec_problems(asset, ag.sprite_spec(asset), wg.committed_juvenile_animations(asset)), [])

    def test_every_swim_frame_reads_in_every_view_and_age(self):
        for asset in wg.SWIMMERS:
            for age in AGES:
                for frame in range(wg.SWIM_FRAMES):
                    for direction in ag.DIRECTIONS:
                        with self.subTest(asset=asset, age=age, frame=frame, direction=direction):
                            self.assertEqual(wg.readability_problems(wg.swim_sprite(asset, frame, direction, age)), [])

    def test_every_two_swimmers_are_told_apart_in_the_water(self):
        pairs = [(a, b) for i, a in enumerate(wg.SWIMMERS) for b in wg.SWIMMERS[i + 1:]]
        for first, second in pairs:
            for age in AGES:
                for frame in range(wg.SWIM_FRAMES):
                    for direction in ag.DIRECTIONS:
                        a = wg.swim_sprite(first, frame, direction, age)
                        b = wg.swim_sprite(second, frame, direction, age)
                        with self.subTest(pair=(first, second), age=age, frame=frame, direction=direction):
                            self.assertTrue(ag.frames_distinct(a, b))

    def test_every_low_swimmer_shows_only_its_head_and_back(self):
        for asset in wg.LOW_SWIMMERS:
            for age in AGES:
                for direction in ag.DIRECTIONS:
                    standing = ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "idle", 0, direction, age))
                    for frame in range(wg.SWIM_FRAMES):
                        swim = wg.swim_sprite(asset, frame, direction, age)
                        with self.subTest(asset=asset, age=age, frame=frame, direction=direction):
                            self.assertEqual(wg.low_in_water_problems(asset, swim, standing), [])

    def test_every_swim_image_ends_at_the_water_surface(self):
        for asset in wg.SWIMMERS:
            swims = [t for t in wg.truth_images(asset) if t["anim"].endswith("swim")]
            self.assertEqual(len(swims), 2 * wg.SWIM_FRAMES * 4)
            for truth in swims:
                age = ag.JUVENILE if truth["anim"].startswith(ag.JUVENILE) else "adult"
                sprite = wg.swim_sprite(asset, truth["frame"], truth["dir"], age)
                with self.subTest(asset=asset, anim=truth["anim"], frame=truth["frame"], direction=truth["dir"]):
                    self.assertEqual(wg.waterline_problems(sprite, truth), [])

    def test_no_land_frame_is_cut(self):
        for asset in wg.SWIMMERS:
            for truth in wg.truth_images(asset):
                if not truth["anim"].endswith("swim"):
                    self.assertNotIn("waterline", truth, f"{asset} {truth['anim']}")


class WadeArtTests(unittest.TestCase):
    """D-3652: a wader's swim slot is a wade pose: cut at the surface, the body above it, the legs cut at the shins."""

    def test_every_wade_frame_stands_in_the_water_to_its_shins(self):
        for asset in wg.WADERS:
            for age in AGES:
                for direction in ag.DIRECTIONS:
                    standing = ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "idle", 0, direction, age))
                    for frame in range(wg.SWIM_FRAMES):
                        wade = wg.swim_sprite(asset, frame, direction, age)
                        with self.subTest(asset=asset, age=age, frame=frame, direction=direction):
                            self.assertEqual(wg.wade_problems(asset, wade, standing), [])
                            self.assertEqual(wg.readability_problems(wade), [])

    def test_every_wade_image_ends_at_the_water_surface(self):
        for asset in wg.WADERS:
            wades = [t for t in wg.truth_images(asset) if t["anim"].endswith("swim")]
            self.assertEqual(len(wades), 2 * wg.SWIM_FRAMES * 4)
            for truth in wades:
                age = ag.JUVENILE if truth["anim"].startswith(ag.JUVENILE) else "adult"
                sprite = wg.swim_sprite(asset, truth["frame"], truth["dir"], age)
                with self.subTest(asset=asset, anim=truth["anim"], frame=truth["frame"], direction=truth["dir"]):
                    self.assertEqual(wg.waterline_problems(sprite, truth), [])

    def test_no_wader_land_frame_is_cut(self):
        for asset in wg.WADERS:
            for truth in wg.truth_images(asset):
                if not truth["anim"].endswith("swim"):
                    self.assertNotIn("waterline", truth, f"{asset} {truth['anim']}")

    def test_a_wader_is_not_a_swimmer(self):
        self.assertFalse(set(wg.WADERS) & set(wg.SWIMMERS))


class GlassWallTests(unittest.TestCase):
    def test_the_pane_fills_the_frame_on_both_edges(self):
        for axis, slot in wg.FRAME_SLOTS.items():
            cover, spill = wg.pane_measures(wg.wall_sprite(slot), wg.wall_sprite(slot + wg.GLASS_OFFSET))
            with self.subTest(axis=axis, cover=cover, spill=spill):
                self.assertGreaterEqual(cover, wg.PANE_MIN_COVER)
                self.assertLessEqual(spill, wg.PANE_SPILL_MAX_PX)

    def test_the_wall_is_drawn_as_glass(self):
        obj = ag.object_json(ag.zc.ASSET_IDS[wg.GLASS_WALL])
        self.assertTrue(obj["properties"]["hasGlass"])
        self.assertEqual(obj["properties"]["zooBarrier"], "glass")
        self.assertGreaterEqual(len(obj["images"]), wg.GLASS_OFFSET + 2)  # frames 0-5, panes 6 and 7


if __name__ == "__main__":
    unittest.main()
