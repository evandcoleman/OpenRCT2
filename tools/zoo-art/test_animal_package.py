"""M21b: the packager records a species' optional swim (and fly) frames, adult and juvenile (D-3117).

  python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py'
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import package_parkobj as pk  # noqa: E402


def offsets(names, frames):
    out, at = {}, 0
    for name in names:
        out[name] = {"offset": at, "frames": frames[name.removeprefix("juvenile_")]}
        at += out[name]["frames"] * 4
    return out


FRAMES = {"walk": 8, "idle": 4, "eat": 6, "swim": 8}


class AnimalSlotTests(unittest.TestCase):
    def test_a_land_animal_keeps_exactly_the_three_required_slots(self):
        adult, juvenile = pk.animal_slots(offsets(["walk", "idle", "eat"], FRAMES), "capybara")
        self.assertEqual(list(adult), ["walk", "idle", "eat"])
        self.assertIsNone(juvenile)

    def test_a_swimmer_records_its_swim_frames_for_both_ages(self):
        names = ["walk", "idle", "eat", "swim", "juvenile_walk", "juvenile_idle", "juvenile_eat", "juvenile_swim"]
        table = offsets(names, FRAMES)
        adult, juvenile = pk.animal_slots(table, "otter")
        self.assertEqual(adult["swim"], {"offset": table["swim"]["offset"], "frameOffsets": list(range(8))})
        self.assertEqual(juvenile["swim"]["offset"], table["juvenile_swim"]["offset"])
        self.assertEqual(list(juvenile), list(adult))

    def test_a_juvenile_set_missing_the_swim_frames_is_refused(self):
        names = ["walk", "idle", "eat", "swim", "juvenile_walk", "juvenile_idle", "juvenile_eat"]
        with self.assertRaises(SystemExit):
            pk.animal_slots(offsets(names, FRAMES), "otter")


if __name__ == "__main__":
    unittest.main()
