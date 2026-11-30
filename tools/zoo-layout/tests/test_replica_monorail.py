"""M30 S4: the Wild Asia Monorail in replica v1 (replica/monorail.py). Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import emit, monorail, terrain, track  # noqa: E402
from replica.tables import BRONX_META, DIR_NAME, SIZE  # noqa: E402

WILD_ASIA_BOX = (55, 49, 84, 140)  # REFERENCE section 4, row 28 (x0, y0, x1, y1)
STATION_PIECES = ["beginStation"] + ["middleStation"] * 4 + ["endStation"]
DIRECTION_OF_NAME = {name: d for d, name in DIR_NAME.items()}


class WildAsiaMonorail(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.park, cls.heights, cls.slopes = make_replica.build()
        high = max(cls.heights.values()) + (max(cls.heights.values()) % 2)
        cls.layout = emit.layout_json(cls.park, cls.heights, make_replica.LOW, high, [], BRONX_META)

    def laid(self, ride):
        spec = ride["track"]
        start = track.Cursor(tuple(spec["start"]), DIRECTION_OF_NAME[spec["direction"]], spec["z"])
        return start, track.trace(spec["pieces"], start)

    def test_v1_has_open_monorail_through_wild_asia(self):
        rides = self.layout.get("rides", [])
        self.assertEqual(len(rides), 1, "bronx-v1 has one ride, the Wild Asia Monorail")
        ride = rides[0]
        self.assertEqual(ride["object"], "rct2.ride.mono1")
        self.assertEqual(ride["name"], "Wild Asia Monorail")
        self.assertTrue(ride["open"])
        self.assertEqual(ride["price"], 0)
        self.assertEqual(ride["track"]["pieces"][:6], STATION_PIECES)
        self.assertNotIn("beginStation", ride["track"]["pieces"][6:], "a single station")
        start, layout = self.laid(ride)
        ground = monorail.ground_of(self.park, self.park.grid, self.slopes)
        self.assertEqual(track.check(ride["track"]["pieces"], start, ground, SIZE), [])
        x0, y0, x1, y1 = WILD_ASIA_BOX
        for placement in layout.placements:
            for x, y in placement.footprint:
                self.assertTrue(x0 <= x <= x1 and y0 <= y <= y1, f"pieces[{placement.index}] leaves Wild Asia at {(x, y)}")
                self.assertNotIn((x, y), self.park.wet, f"pieces[{placement.index}] crosses the river at {(x, y)}")
        # deterministic: planning again from the same park gives the same ride
        self.assertEqual(monorail.ride_entry(self.park, monorail.plan(self.park, self.park.grid, self.slopes)), ride)

    def test_entrance_and_exit_open_onto_the_path_network_at_station_height(self):
        ride = self.layout["rides"][0]
        start, layout = self.laid(ride)
        station = [t for p in layout.placements if p.name in track.STATIONS for t in p.footprint]
        grid = self.park.grid
        for which in ("entrance", "exit"):
            door = tuple(ride[which])
            beside = [s for s in station if abs(s[0] - door[0]) + abs(s[1] - door[1]) == 1]
            self.assertEqual(len(beside), 1, f"the {which} {door} is beside one station tile")
            front = (2 * door[0] - beside[0][0], 2 * door[1] - beside[0][1])
            self.assertIn(front, self.park.paths, f"the {which} {door} opens onto a path")
            for tile in (door, front):
                self.assertFalse(self.slopes[tile], f"{tile} in front of the {which} is flat")
                self.assertEqual(grid[tile[1]][tile[0]], start.z, f"{tile} by the {which} is at station height")

    def test_pen_foliage_and_scatter_keep_off_the_ride(self):
        """The loader's HabitatAvoidTiles keeps foliage and pen scatter off every ride tile (track, entrance, exit)."""
        ride = self.layout["rides"][0]
        _, layout = self.laid(ride)
        tiles = {t for p in layout.placements for t in p.footprint} | {tuple(ride["entrance"]), tuple(ride["exit"])}
        under = 0
        for pen in self.park.pens:
            on_ride = tiles & set(pen["tiles"])
            under += len(on_ride)
            with self.subTest(pen=pen["id"]):
                self.assertFalse(on_ride & set(self.park.laid_out_foliage(pen, self.slopes)))
                self.assertFalse(on_ride & set(self.park.free_tiles(pen)))
        self.assertGreater(under, 0, "the monorail runs over Wild Asia pens")


if __name__ == "__main__":
    unittest.main()
