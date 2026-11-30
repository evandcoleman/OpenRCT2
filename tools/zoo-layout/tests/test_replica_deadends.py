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
from replica.tables import SHOPS  # noqa: E402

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


class BronxV1Network(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        park, heights, _ = make_replica.build()
        high = max(heights.values()) + (max(heights.values()) % 2)
        cls.layout = emit.layout_json(park, heights, make_replica.LOW, high, [])

    def test_the_emitted_network_has_no_dead_ends(self):
        self.assertEqual(deadends.dead_ends(self.layout, door_fronts), [])

    def test_every_bridge_landing_has_a_walk_beside_it(self):
        tiles = deadends.path_tiles(self.layout)
        for entry in self.layout["paths"]:
            if "bridge" not in entry:
                continue
            ends = (tuple(entry["from"]), tuple(entry["to"]))
            for end, away in zip(ends, (ends[0], ends[1])):
                outside = [m for m in deadends.neighbours(end, tiles) if m not in deadends._line(entry)]
                self.assertTrue(outside, f"the deck {entry['from']}->{entry['to']} opens onto nothing at {away}")

    def test_every_kiosk_is_an_rct2_stall(self):
        objects = {s["object"] for s in self.layout["shops"]}
        self.assertTrue(objects, "the layout lost its kiosks")
        self.assertLessEqual(objects, RCT2_STALLS)
        self.assertFalse({o for o in (s[0] for s in SHOPS)} - RCT2_STALLS, "tables.SHOPS names a stall RCT2 does not have")


if __name__ == "__main__":
    unittest.main()
