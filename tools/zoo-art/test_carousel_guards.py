"""M22a step 6: the carousel guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_carousel_guards.py').

The committed carousel passes every guard, and each guard fails on the fault it exists for: a structure frame drawn
2 px low, a structure frame drawn at the wrong angle, and riders drawn at another frame's step.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import carousel_guards as cg  # noqa: E402
import zoo_common as zc  # noqa: E402


@unittest.skipUnless(os.path.exists(os.path.join(cg.OBJECT_DIR, "object.json")), "zoo.ride.carousel not packaged")
class CarouselGuards(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.obj = cg.load_object()

    def structure(self, frame):
        return cg.image_pixels(cg.OBJECT_DIR, self.obj["images"][cg.structure_slot(frame)])

    def riders(self, frame):
        return cg.image_pixels(cg.OBJECT_DIR, self.obj["images"][cg.rider_slot(frame)])

    def test_the_committed_carousel_passes(self):
        self.assertEqual(cg.problems(), [])

    def test_a_structure_frame_drawn_2_px_low_fails_the_deck_guard(self):
        low = {(x, y + 2): c for (x, y), c in self.structure(0).items()}
        self.assertTrue(cg.deck_problems(low, "low"))

    def test_a_structure_frame_at_the_wrong_angle_fails_the_saddle_guard(self):
        failures = [f for f in range(zc.CAROUSEL_ROTATION_FRAMES)
                    if cg.saddle_problems(self.structure((f + 6) % zc.CAROUSEL_ROTATION_FRAMES), f, "turned")]
        self.assertGreaterEqual(len(failures), zc.CAROUSEL_ROTATION_FRAMES // 2,
                                "a frame turned 6 steps (17 degrees) puts the front saddle elsewhere")

    def test_riders_at_another_step_fail_the_rider_guard(self):
        failures = [k for k in range(zc.CAROUSEL_RIDER_FRAMES - 6) if cg.rider_problems(self.riders(k + 6), k, "late")]
        self.assertGreaterEqual(len(failures), (zc.CAROUSEL_RIDER_FRAMES - 6) * 3 // 4)


if __name__ == "__main__":
    unittest.main()
