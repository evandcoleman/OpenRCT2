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


class AppendedAnimationTests(unittest.TestCase):
    """D-3610: a species that gains an animation after its first art pass gets it after the dung pile (D-2010)."""

    LAND = [("walk", 8), ("idle", 4), ("eat", 6), ("juvenile_walk", 8), ("juvenile_idle", 4), ("juvenile_eat", 6)]

    def test_without_appended_animations_the_table_is_unchanged(self):
        order, dung = pk.table_order(self.LAND, set())
        self.assertEqual(order, [name for name, _ in self.LAND])
        self.assertIsNone(dung)

    def test_an_appended_animation_goes_after_the_dung_slot_and_moves_nothing_before_it(self):
        anims = self.LAND[:3] + [("swim", 8)] + self.LAND[3:] + [("juvenile_swim", 8)]
        order, dung = pk.table_order(anims, {"swim", "juvenile_swim"})
        self.assertEqual(order, [name for name, _ in self.LAND] + ["swim", "juvenile_swim"])
        self.assertEqual(dung, 144)  # the M9 dung index stays where every land animal has it
        offsets = pk.table_offsets(anims, {"swim", "juvenile_swim"})
        self.assertEqual({name: offsets[name] for name, _ in self.LAND},
                         {"walk": 0, "idle": 32, "eat": 48, "juvenile_walk": 72, "juvenile_idle": 104,
                          "juvenile_eat": 120})
        self.assertEqual((offsets["swim"], offsets["juvenile_swim"]), (145, 177))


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
