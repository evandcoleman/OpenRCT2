"""D-3790: bronx-v1 has two park entrances, the Fordham Road Gate and the Asia Gate (REFERENCE section 3), each with an unowned
approach outside it where guests spawn.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica.tables import DIR_NAME, DIR_STEP  # noqa: E402

EDGE_OF_NAME = {name: edge for edge, name in DIR_NAME.items()}
REVERSE = {"north": "south", "south": "north", "east": "west", "west": "east"}
GATES = [{"tile": [47, 18], "facing": "south"},  # Fordham Road Gate
         {"tile": [49, 135], "facing": "north"}]  # Asia Gate, the south gate by JungleWorld


def step_of(entrance):
    return DIR_STEP[EDGE_OF_NAME[entrance["facing"]]]


def moved(tile, step, k):
    return (tile[0] + k * step[0], tile[1] + k * step[1])


def approach_of(entrance):
    """The two tiles outside the gate, outer first: the way guests come in."""
    tile, step = tuple(entrance["tile"]), step_of(entrance)
    return [moved(tile, step, -2), moved(tile, step, -1)]


def building_of(entrance):
    """The entrance's three tiles, across the way guests walk."""
    tile, (dx, dy) = tuple(entrance["tile"]), step_of(entrance)
    return [(tile[0] - dy, tile[1] - dx), tile, (tile[0] + dy, tile[1] + dx)]


class TheReplicaHasTwoGates(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        cls.park, heights, _ = make_replica.build()
        make_replica.write(cls.dir.name, cls.park, heights)
        with open(os.path.join(cls.dir.name, "bronx-v1.json")) as fh:
            cls.layout = json.load(fh)

    @classmethod
    def tearDownClass(cls):
        cls.dir.cleanup()

    def test_the_layout_lists_the_fordham_road_and_asia_gates(self):
        self.assertNotIn("entrance", self.layout)
        self.assertEqual(self.layout["entrances"], GATES)

    def test_each_gate_has_an_unowned_approach_with_a_spawn_at_its_outer_end_walking_in(self):
        unowned = {(x, y) for x0, y0, x1, y1 in self.layout["ownership"]["unown"]
                   for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}
        spawns = [(tuple(s["tile"]), s["facing"]) for s in self.layout["peepSpawns"]]
        self.assertEqual(len(spawns), len(GATES))
        for entrance in self.layout["entrances"]:
            outer, inner = approach_of(entrance)
            with self.subTest(gate=entrance["tile"]):
                self.assertLessEqual({outer, inner}, unowned)
                self.assertLessEqual({outer, inner}, self.park.paths)
                # the engine walks a new guest the opposite way to its spawn's facing: in through the gate
                self.assertIn((outer, REVERSE[entrance["facing"]]), spawns)

    def test_no_other_path_touches_a_gates_approach(self):
        """A path beside the approach would let a guest outside the park wander onto park paths without passing the gate."""
        walkable = self.park.paths | {t for d in self.park.decks for t in d.tiles}
        for entrance in self.layout["entrances"]:
            approach = approach_of(entrance)
            around = {(x + dx, y + dy) for x, y in approach for dx in (-1, 0, 1) for dy in (-1, 0, 1)}
            with self.subTest(gate=entrance["tile"]):
                self.assertEqual(sorted((around - set(approach) - set(building_of(entrance))) & walkable), [])

    def test_each_gate_stands_on_its_own_tiles_and_opens_onto_the_network(self):
        walk = self.park.walk_from_entrance()
        for entrance in self.layout["entrances"]:
            front = moved(tuple(entrance["tile"]), step_of(entrance), 1)
            with self.subTest(gate=entrance["tile"]):
                self.assertEqual({self.park.anchor_of.get(t) for t in building_of(entrance)}, {"entrance"})
                self.assertIn(front, walk)


if __name__ == "__main__":
    unittest.main()
