"""M22b step 14: absolute monorail guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_track_guards.py').

The guards measure the shipped g1-open art against the paint truth (docs/plans/2026-11-19-zoo-m22b-truth.md), never
art against art. The shipped art must pass, and art moved by 2 px, or a beam drawn 2 units too high, must not.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import monorail_track_sheet  # noqa: E402
import track_guards  # noqa: E402
from base_gfx import monorail, track_kind  # noqa: E402


def shifted(pix, dx, dy):
    return {(x + dx, y + dy): v for (x, y), v in pix.items()}


@unittest.skipUnless(os.path.exists(track_guards.TRUTH), "the harness has not written the monorail paint truth yet")
class BeamJoins(unittest.TestCase):
    """Images on either side of a join clip one beam per piece, so the pieces must hand over at the same point: a
    closed loop of every piece, laid from the truth's paths, meets itself at every join."""

    def test_each_piece_ends_where_the_next_begins_on_the_tile_edge(self):
        truth = track_kind.load_truth(track_guards.TRUTH)
        placed = monorail_track_sheet.lay_loop(truth)

        def world(piece, direction, origin, base):
            line = monorail.graded(monorail.centreline(truth["paths"][f"{piece}/{direction}"]))
            return [(x + origin[0], y + origin[1], z + base) for x, y, z in line]

        for a, b in zip(placed, placed[1:] + placed[:1]):
            end, start = world(*a)[-1], world(*b)[0]
            self.assertTrue(all(abs(p - q) < 1e-9 for p, q in zip(end, start)),
                            f"{a[0]}/{a[1]} ends at {end}, {b[0]}/{b[1]} begins at {start}")
            self.assertTrue(any(c % track_kind.TILE == 0 for c in end[:2]), f"{a[0]}/{a[1]} ends off a tile edge")


@unittest.skipUnless(os.path.exists(track_guards.TRUTH), "the harness has not written the monorail paint truth yet")
class ShippedMonorailArt(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.truth = track_kind.load_truth(track_guards.TRUTH)
        cls.art = track_guards.load_g1_open(track_guards.G1_OPEN)
        cls.owned = sorted(int(g) for g, raws in cls.truth["g1"].items()
                           if raws[0]["kind"] in monorail.drawers(cls.truth).kinds())

    def guard(self, art, ids=None):
        return track_guards.check(self.truth, art, ids)

    def test_every_track_support_and_station_slot_the_monorail_paints_is_drawn(self):
        self.assertEqual([g for g in self.owned if not self.art.get(g)], [])

    def test_the_shipped_art_passes_every_guard(self):
        errors = self.guard(self.art)
        self.assertEqual(errors, [], "\n".join(errors[:20]))

    def test_the_entrance_slots_are_left_to_the_plain_station(self):
        entrances = [int(g) for g, raws in self.truth["g1"].items() if raws[0]["kind"] == "entrance"]
        self.assertTrue(entrances)
        self.assertTrue(all(self.art.get(g) for g in entrances))
        self.assertFalse(set(entrances) & set(self.owned))

    def test_the_monorail_slots_are_the_ones_the_truth_names(self):
        self.assertEqual(len(self.owned), 82)
        self.assertEqual([g for g in self.owned if 23231 <= g <= 23340],
                         [23231, 23232] + list(range(23253, 23265)) + list(range(23281, 23293)))
        # every platform, fence and light TrackPaintUtilDrawStationImpl draws for station base b
        self.assertEqual([g for g in self.owned if 22362 <= g <= 22429],
                         list(range(22362, 22376)) + list(range(22380, 22392)) + [22428, 22429])

    def test_a_beam_two_pixels_off_fails(self):
        for gid in (23231, 23253, 23282, 23287):
            art = {**self.art, gid: shifted(self.art[gid], 0, -2)}
            self.assertTrue([e for e in self.guard(art, {gid}) if f"g1 {gid}" in e], gid)

    def test_a_beam_two_units_shallow_fails_though_its_top_is_right(self):
        # the rail and ends still lie on the running surface; only the outline of the sides can see the depth
        pix = self.art[23231]
        bottoms = track_guards.outline(pix)
        shallow = {(x, y): v for (x, y), v in pix.items() if y <= bottoms[x][1] - 2 or v in monorail.TOP_COLOURS}
        errors = self.guard({**self.art, 23231: shallow}, {23231})
        self.assertTrue(errors)
        self.assertTrue(all("bottom at" in e or "empty" in e for e in errors), errors[:5])

    def test_a_column_one_unit_short_fails(self):
        art = {**self.art, 3326: self.art[3324]}   # 8 units where the slot is 10
        self.assertTrue([e for e in self.guard(art, {3326}) if "g1 3326" in e])

    def test_a_foot_on_the_wrong_slope_fails(self):
        art = {**self.art, 3337: self.art[3340]}
        self.assertTrue([e for e in self.guard(art, {3337}) if "g1 3337" in e and "sole" in e])

    def test_a_platform_two_pixels_off_fails(self):
        art = {**self.art, 22362: shifted(self.art[22362], 2, 0)}
        self.assertTrue([e for e in self.guard(art, {22362}) if "g1 22362" in e])

    def test_station_fences_decks_and_signals_two_pixels_off_fail(self):
        # a fence off the deck, a fenced and a green-lit deck, and a signal's back off its box
        for gid, dx, dy in ((22370, 0, -2), (22375, 2, 0), (22364, 2, 0), (22390, 0, 2), (22384, 0, -2),
                            (22386, 0, -2)):
            art = {**self.art, gid: shifted(self.art[gid], dx, dy)}
            self.assertTrue([e for e in self.guard(art, {gid}) if f"g1 {gid}" in e], gid)


class SupportStacks(unittest.TestCase):
    @unittest.skipUnless(os.path.exists(track_guards.TRUTH), "no truth")
    def test_every_stack_under_the_beam_reaches_it_and_stays_inside(self):
        truth = track_kind.load_truth(track_guards.TRUTH)
        self.assertEqual(track_guards.check_stacks(truth), [])

    def test_land_folds_along_the_level_diagonal(self):
        one_up = monorail.land((0, 0, 16, 0))          # the bottom corner raised one step
        self.assertEqual((one_up(16, 16), one_up(24, 24), one_up(8, 8)), (0, 8, 0))
        valley = monorail.land((16, 0, 16, 0))         # top and bottom raised: the crease is the low diagonal
        self.assertEqual((valley(16, 16), valley(8, 8)), (0, 8))
        plane = monorail.land((-8, -8, 8, 8))
        self.assertEqual((plane(16, 16), plane(0, 32)), (0, -8))


if __name__ == "__main__":
    unittest.main()
