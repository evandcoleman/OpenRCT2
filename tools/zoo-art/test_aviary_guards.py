"""M21c aviary art guards (D-3128): python3 -I -m unittest discover -s tools/zoo-art -p 'test_aviary_guards.py'.

Measured on the committed object PNGs and sprite-truth files through aviary_guards (see its docstring for the measures
and the calibration). GuardsCatchBadArt runs each guard on synthetic art it must refuse; the other classes hold the
shipped art to the same guards.
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_guards as ag  # noqa: E402
import aviary_guards as vg  # noqa: E402

AGES = ("adult", ag.JUVENILE)


def recoloured(sprite: ag.Sprite, index: int) -> ag.Sprite:
    return sprite._replace(pixels={p: index for p in sprite.pixels})


def shifted(sprite: ag.Sprite, dx: int, dy: int) -> ag.Sprite:
    return sprite._replace(pixels={(x + dx, y + dy): i for (x, y), i in sprite.pixels.items()})


class GuardsCatchBadArt(unittest.TestCase):
    """Red cases: each guard on synthetic art it must refuse."""

    def setUp(self):
        self.macaw = vg.bird_sprite("scarlet_macaw", "fly", 0, 1)
        self.kookaburra = vg.bird_sprite("kookaburra", "fly", 0, 1)
        self.truth = vg.fly_truth("scarlet_macaw", 0, 1)
        self.idle = vg.bird_sprite("scarlet_macaw", "idle", 0, 1)

    def test_a_one_colour_flier_is_unreadable(self):
        problems = vg.readability_problems(recoloured(self.macaw, next(iter(self.macaw.pixels.values()))))
        self.assertTrue(any(p.startswith("tone groups") for p in problems), problems)
        self.assertTrue(any(p.startswith("luma span") for p in problems), problems)

    def test_a_speck_in_the_air_is_unreadable(self):
        top = min(y for _, y in self.macaw.pixels)
        speck = self.macaw._replace(pixels={p: i for p, i in self.macaw.pixels.items() if p[1] <= top + 1})
        problems = " ".join(vg.readability_problems(speck))
        self.assertIn("height", problems)

    def test_a_macaw_painted_like_a_kookaburra_is_not_distinct(self):
        self.assertFalse(ag.frames_distinct(self.macaw, self.macaw._replace(path="twin")))
        self.assertFalse(ag.frames_distinct(recoloured(self.macaw, 10), recoloured(self.macaw, 10)))

    def test_a_flier_drawn_off_its_geometry_fails_the_anchor(self):
        self.assertEqual(vg.anchor_problems(self.macaw, self.truth, self.idle), [])
        self.assertIn("is not the projected geometry", " ".join(vg.anchor_problems(shifted(self.macaw, 0, 3), self.truth,
                                                                                    self.idle)))
        self.assertIn("off the anchor column", " ".join(vg.anchor_problems(shifted(self.macaw, 6, 0), self.truth,
                                                                            self.idle)))

    def test_a_flier_hanging_below_its_anchor_fails(self):
        dangling = dict(self.truth, zMin=-4.0)
        self.assertIn("not on the anchor", " ".join(vg.anchor_problems(self.macaw, dangling, self.idle)))

    def test_a_landing_that_jumps_fails(self):
        self.assertIn("landing shifts", " ".join(vg.anchor_problems(self.macaw, self.truth, shifted(self.idle, 7, 0))))

    def test_a_perch_drawn_too_low_or_too_high_fails(self):
        post = vg.perch_sprite("perch_post", 0)
        self.assertEqual(vg.perch_top_problems(post, 40), [])
        self.assertIn("projects to", " ".join(vg.perch_top_problems(shifted(post, 0, 3), 40)))  # sunk 3 px
        self.assertIn("projects to", " ".join(vg.perch_top_problems(shifted(post, 0, -5), 40)))  # floating 5 px
        self.assertIn("projects to", " ".join(vg.perch_top_problems(post, 48)))  # a taller object than the art

    def test_a_spike_over_the_perch_top_fails(self):
        post = vg.perch_sprite("perch_post", 0)
        spiked = dict(post.pixels)
        top = min(y for (x, y) in post.pixels if x in (-1, 0))
        spiked[(1, top - 4)] = spiked[(0, top)]
        self.assertIn("above the perch top", " ".join(vg.perch_top_problems(post._replace(pixels=spiked), 40)))

    def test_a_fence_height_net_is_too_short(self):
        panel = vg.object_image(vg.NET_WALL, "panel_x")
        self.assertEqual(vg.net_height_problems(panel), [])
        top = ag.bbox(panel)[1]
        short = panel._replace(pixels={p: i for p, i in panel.pixels.items() if p[1] > top + 88})
        self.assertIn("height", " ".join(vg.net_height_problems(short)))

    def test_a_solid_net_is_not_see_through(self):
        panel = vg.object_image(vg.NET_WALL, "panel_x")
        x0, y0, x1, y1 = ag.bbox(panel)
        index = next(iter(panel.pixels.values()))
        solid = panel._replace(pixels={(x, y): index for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)})
        self.assertGreater(vg.net_cover(solid), vg.NET_MAX_COVER)

    def test_a_door_lower_than_the_net_leaves_a_notch(self):
        _, upper = vg.door_pair("x")
        panel = vg.object_image(vg.NET_WALL, "panel_x")
        self.assertEqual(vg.door_meets_net(upper, panel), [])
        top = ag.bbox(upper)[1]
        low = upper._replace(pixels={p: i for p, i in upper.pixels.items() if p[1] > top + 20})
        self.assertIn("door top row", " ".join(vg.door_meets_net(low, panel)))


class FliersRead(unittest.TestCase):
    def test_every_fly_frame_reads(self):
        for bird in vg.BIRDS:
            for age in AGES:
                for frame in range(vg.FLY_FRAMES):
                    for d in ag.DIRECTIONS:
                        with self.subTest(bird=bird, age=age, frame=frame, d=d):
                            self.assertEqual(vg.readability_problems(vg.bird_sprite(bird, "fly", frame, d, age)), [])


class MacawAndKookaburraAreDistinct(unittest.TestCase):
    def test_every_animation_view_and_age(self):
        anims = dict(vg.LAND_ANIMS, fly=vg.FLY_FRAMES)
        for anim, frames in anims.items():
            for age in AGES:
                for frame in range(frames):
                    for d in ag.DIRECTIONS:
                        with self.subTest(anim=anim, age=age, frame=frame, d=d):
                            a = vg.bird_sprite("scarlet_macaw", anim, frame, d, age)
                            b = vg.bird_sprite("kookaburra", anim, frame, d, age)
                            self.assertTrue(ag.frames_distinct(a, b), f"dE {ag.colour_difference(a, b):.1f}")


class FliersAreDrawnAtTheirSimPosition(unittest.TestCase):
    def test_every_fly_frame_sits_on_its_anchor(self):
        for bird in vg.BIRDS:
            for age in AGES:
                for d in ag.DIRECTIONS:
                    idle = vg.bird_sprite(bird, "idle", 0, d, age)
                    for frame in range(vg.FLY_FRAMES):
                        with self.subTest(bird=bird, age=age, frame=frame, d=d):
                            sprite = vg.bird_sprite(bird, "fly", frame, d, age)
                            self.assertEqual(vg.anchor_problems(sprite, vg.fly_truth(bird, frame, d, age), idle), [])


class PerchesHoldBirdsAtTheirTop(unittest.TestCase):
    def test_every_rotation(self):
        for asset, height in vg.PERCHES.items():
            for d in ag.DIRECTIONS:
                with self.subTest(asset=asset, d=d):
                    self.assertEqual(vg.perch_top_problems(vg.perch_sprite(asset, d), height), [])


class TheNetEnclosesTheFlight(unittest.TestCase):
    def test_both_edges_are_net_height(self):
        for axis in ("x", "y"):
            with self.subTest(axis=axis):
                self.assertEqual(vg.net_height_problems(vg.object_image(vg.NET_WALL, f"panel_{axis}")), [])

    def test_a_bird_at_the_ceiling_is_drawn_inside_the_net(self):
        self.assertLessEqual(vg.ceiling_rise() + vg.tallest_flier_px(), vg.NET_TOP)

    def test_the_net_is_see_through(self):
        for axis in ("x", "y"):
            with self.subTest(axis=axis):
                cover = vg.net_cover(vg.object_image(vg.NET_WALL, f"panel_{axis}"))
                self.assertGreaterEqual(cover, vg.NET_MIN_COVER)
                self.assertLessEqual(cover, vg.NET_MAX_COVER)

    def test_the_closed_door_is_as_tall_as_the_net(self):
        for axis in ("x", "y"):
            with self.subTest(axis=axis):
                _, upper = vg.door_pair(axis)
                self.assertEqual(vg.door_meets_net(upper, vg.object_image(vg.NET_WALL, f"panel_{axis}")), [])


if __name__ == "__main__":
    unittest.main()
