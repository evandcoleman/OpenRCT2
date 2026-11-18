"""gate_check: the staged gate capture's verdicts (python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py')."""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gate_check as gc  # noqa: E402

GRASS, WOOD = b"\x40\x80\x40", b"\x80\x50\x20"


def still(painted):
    """A 10x10 window of grass with `painted` pixels in wood."""
    return {(x, y): (WOOD if (x, y) in painted else GRASS) for x in range(10) for y in range(10)}


def column(x, y0=2, y1=8):
    return {(x, y) for y in range(y0, y1)}


def tick(n, level, visible=True):
    return {"tick": n, "level": level, "visible": visible}


class PoseTests(unittest.TestCase):
    def test_a_door_that_does_not_move_fails(self):
        door = column(5)
        problems, _ = gc.pose_problems({"shut": still(door), "half": still(door), "open": still(door)}, still(set()),
                                       min_change=0.35, min_pixels=1)
        self.assertEqual(len(problems), 3)

    def test_three_clearly_different_leaves_pass(self):
        poses = {"shut": still(column(1)), "half": still(column(4)), "open": still(column(8))}
        problems, metrics = gc.pose_problems(poses, still(set()), min_change=0.35, min_pixels=6)
        self.assertEqual(problems, [])
        self.assertEqual(metrics["shut-open"], {"silhouetteChange": 1.0, "changedPixels": 12})

    def test_a_pose_identical_to_the_background_fails(self):
        poses = {"shut": still(set()), "half": still(column(4)), "open": still(column(8))}
        problems, _ = gc.pose_problems(poses, still(set()), min_change=0.0, min_pixels=0)
        self.assertIn("shut: no door drawn (identical to the background)", problems)

    def test_too_few_changed_pixels_fails_even_with_a_new_shape(self):
        poses = {"shut": still({(1, 1)}), "half": still({(4, 4)}), "open": still({(8, 8)})}
        problems, _ = gc.pose_problems(poses, still(set()), min_change=0.35, min_pixels=6)
        self.assertEqual(len(problems), 3)


class WindowTests(unittest.TestCase):
    def test_stills_are_aligned_on_their_own_windows(self):
        rows = [bytearray(b"".join(bytes((x, y, 0, 255)) for x in range(8))) for y in range(8)]
        a = gc.window_pixels(rows, {"left": 1, "top": 1, "right": 3, "bottom": 3})
        b = gc.window_pixels(rows, {"left": 2, "top": 1, "right": 4, "bottom": 3})
        self.assertEqual(a[(0, 0)], bytes((1, 1, 0)))
        self.assertEqual(b[(0, 0)], bytes((2, 1, 0)))
        self.assertEqual(sorted(a), sorted(b))


class SheetTests(unittest.TestCase):
    def test_sheet_lays_rotations_in_rows_and_poses_in_columns_at_native_pixels(self):
        crops = {0: [still(set()), still(column(1)), still(column(4)), still(column(8))],
                 1: [still(set()), still(column(2)), still(column(5)), still(column(7))]}
        width, height, rows = gc.pose_sheet(crops, (10, 10))
        self.assertEqual((width, height), (4 * 10 + 3 * gc.SHEET_GAP, 2 * 10 + gc.SHEET_GAP))
        pixel = lambda x, y: bytes(rows[y][x * 4:x * 4 + 3])  # noqa: E731
        self.assertEqual(pixel(10 + gc.SHEET_GAP + 1, 3), WOOD)  # row 0, shut: column x=1
        self.assertEqual(pixel(10 + gc.SHEET_GAP + 2, 10 + gc.SHEET_GAP + 3), WOOD)  # row 1, shut: column x=2
        self.assertEqual(pixel(10, 0), gc.SHEET_GAP_RGB)


class RotationTests(unittest.TestCase):
    def test_a_tour_that_drops_a_rotation_fails(self):
        stills = [{"rotation": r, "pose": p, "occluders": []} for r in (0, 1, 2) for p in ("background", *gc.POSES)]
        with tempfile.TemporaryDirectory() as out_dir:
            with open(os.path.join(out_dir, "gate.json"), "w", encoding="utf-8") as handle:
                json.dump({"stills": stills, "crossing": [tick(0, 0)]}, handle)
            problems, _ = gc.check(out_dir)
        self.assertIn("rotations captured [0, 1, 2], expected [0, 1, 2, 3]", problems)


class OccluderTests(unittest.TestCase):
    def test_an_entity_in_the_window_fails_its_still(self):
        gate = {"stills": [{"pose": "shut", "occluders": []}, {"pose": "open", "occluders": [{"id": 7, "type": 0}]}]}
        self.assertEqual(len(gc.occluder_problems(gate)), 1)
        self.assertIn("open", gc.occluder_problems(gate)[0])


class CrossingTests(unittest.TestCase):
    def test_one_smooth_swing_passes(self):
        levels = [0, 0, 1, 2, 3, 4, 4, 4, 3, 2, 1, 0]
        self.assertEqual(gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)]), [])

    def test_a_jump_of_two_levels_fails(self):
        levels = [0, 1, 3, 4, 3, 2, 1, 0]
        self.assertTrue(any("jumped" in p for p in gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)])))

    def test_reopening_after_it_starts_to_shut_fails(self):
        levels = [0, 1, 2, 3, 4, 3, 4, 3, 2, 1, 0]
        problems = gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)])
        self.assertTrue(any("open once and shut once" in p for p in problems))

    def test_in_and_back_out_is_two_smooth_swings(self):
        levels = [1, 2, 3, 4, 3, 2, 1, 0, 0, 1, 2, 3, 4, 4, 3, 2, 1, 0]
        self.assertEqual(gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)]), [])

    def test_ending_open_fails(self):
        levels = [0, 1, 2, 3, 4]
        problems = gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)])
        self.assertTrue(any("still open" in p for p in problems))

    def test_the_keeper_vanishing_for_a_tick_fails(self):
        trace = [tick(0, 0), tick(1, 1), tick(2, 2, visible=False), tick(3, 3), tick(4, 4), tick(5, 2 + 1),
                 tick(6, 2), tick(7, 1), tick(8, 0)]
        self.assertEqual(gc.crossing_problems(trace), ["crossing tick 2: keeper not drawn"])

    def test_a_door_that_never_opens_fully_fails(self):
        levels = [0, 1, 2, 3, 2, 1, 0]
        problems = gc.crossing_problems([tick(i, lv) for i, lv in enumerate(levels)])
        self.assertTrue(any("never opens fully" in p for p in problems))


if __name__ == "__main__":
    unittest.main()
