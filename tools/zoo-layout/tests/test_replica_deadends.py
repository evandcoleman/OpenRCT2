"""Bronx polish: the walking network has no stubs, and every kiosk is one of RCT2's own stalls.

Dead ends: Evan played the shipped park and found "lots of dead ends in the paths" (OSM footways the zone outlines and houses cut
short, running along a pen or off to nowhere, and a bridge whose far landing met a pen). A path may stop only where something
stands at its end; queue lines end at a house door by design (D-3794). The check reads the emitted layout JSON.
Stalls: the open-art zoo.ride.* kiosks show OpenRCT2's graphics in RCT2 mode (D-3459 did the same for the starters), so the
replica places RCT2's stall objects.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import deadends, emit  # noqa: E402
from replica.park import door_geometry  # noqa: E402
from replica.tables import BRONX_META, SHOPS  # noqa: E402

FACING = {name: d for d, name in emit.DIR_NAME.items()}
RCT2_STALLS = {"rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1", "rct2.ride.infok", "rct2.ride.faid1", "rct2.ride.souvs"}


def door_fronts(house):
    return door_geometry(tuple(house["tile"]), FACING[house["facing"]])[1]


def tiny_layout(paths, **extra):
    base = {"paths": [{"from": a, "to": b} for a, b in paths], "peepSpawns": [], "entrances": [], "shops": [], "pens": [],
            "houses": [], "footprints": [], "rides": []}
    return {**base, **extra}


class DeadEndRule(unittest.TestCase):
    def test_a_stub_that_leads_nowhere_is_a_dead_end(self):
        layout = tiny_layout([([5, 5], [12, 5]), ([8, 5], [8, 9])])
        self.assertEqual(deadends.dead_ends(layout, door_fronts), [(5, 5), (8, 9), (12, 5)])

    def test_a_path_may_end_at_a_gate_a_kiosk_and_a_building(self):
        gate = {"gate": {"tile": [8, 8], "edge": "north"}}
        layout = tiny_layout([([5, 5], [12, 5]), ([8, 5], [8, 7])], pens=[gate],
                             shops=[{"tile": [5, 4], "facing": "south"}, {"tile": [13, 5], "facing": "west"}])
        self.assertEqual(deadends.dead_ends(layout, door_fronts), [])

    def test_a_queue_line_ends_at_the_house_door_in_front_of_its_first_tile(self):
        house = {"tile": [10, 1], "facing": "south"}  # doors on its south row, fronts at y 5
        (entrance_front, _) = door_fronts(house)
        layout = tiny_layout([([2, 8], [16, 8]), (list(entrance_front), [entrance_front[0], 8])], houses=[house])
        self.assertEqual(deadends.dead_ends(layout, door_fronts), [(2, 8), (16, 8)])


class OrphanLandingRule(unittest.TestCase):
    deck = {"from": [5, 5], "to": [8, 5], "bridge": {"height": 14}}  # landings at (4, 5) and (9, 5)

    def layout(self, *runs):
        return {**tiny_layout([]), "paths": [self.deck, *({"from": a, "to": b} for a, b in runs)]}

    def test_a_landing_with_no_walk_beside_it_is_an_orphan(self):
        layout = self.layout(([4, 5], [4, 5]), ([9, 5], [9, 9]))
        self.assertEqual(deadends.orphan_landings(layout), [(4, 5)])

    def test_a_landing_missing_from_the_network_is_an_orphan(self):
        self.assertEqual(deadends.orphan_landings(self.layout(([4, 5], [4, 9]))), [(9, 5)])

    def test_landings_that_join_a_walk_are_not(self):
        self.assertEqual(deadends.orphan_landings(self.layout(([4, 5], [4, 9]), ([9, 5], [9, 9]))), [])


class BronxV1Network(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        park, heights, _ = make_replica.build()
        high = max(heights.values()) + (max(heights.values()) % 2)
        cls.park = park
        cls.layout = emit.layout_json(park, heights, make_replica.LOW, high, [], BRONX_META)
        cls.queue = set().union(*(deadends._line(p) for p in cls.layout["paths"] if p.get("queue")))

    def test_the_emitted_network_has_no_dead_ends(self):
        self.assertEqual(deadends.dead_ends(self.layout, door_fronts), [])

    def test_every_bridge_landing_has_a_walk_beside_it(self):
        self.assertEqual(deadends.orphan_landings(self.layout), [])

    def test_every_pen_keeps_most_of_the_path_tiles_it_is_watched_from(self):
        """Guests watch a pen from the path tiles beside it. Pruning stubs must not cost a pen more than 30% of them: a stub
        that runs along a pen is joined to the network, not deleted. The one loss it may not recover is a tail that no join can
        save (a one or two tile stub with nowhere to go), so the baseline is the pre-prune count less those tiles; a pen that was
        watched from 5 or more tiles must also keep 70% of its raw count."""
        walk = deadends.path_tiles(self.layout) - self.queue
        for pen in self.park.pens:
            before = self.park.viewing_tiles(pen["id"], self.park.pre_prune_paths)
            after = len(self.park.viewing_tiles(pen["id"], walk))
            stub_free = len(before - self.park.unjoinable_view)
            self.assertGreaterEqual(after, 0.7 * stub_free, f"{pen['id']} is watched from {after} tiles, was {len(before)}")
            if len(before) >= 5:
                self.assertGreaterEqual(after, 0.7 * len(before), f"{pen['id']} is watched from {after} tiles, was {len(before)}")

    def test_every_kiosk_is_an_rct2_stall(self):
        objects = {s["object"] for s in self.layout["shops"]}
        self.assertTrue(objects, "the layout lost its kiosks")
        self.assertLessEqual(objects, RCT2_STALLS)
        self.assertFalse({o for o in (s[0] for s in SHOPS)} - RCT2_STALLS, "tables.SHOPS names a stall RCT2 does not have")


if __name__ == "__main__":
    unittest.main()
