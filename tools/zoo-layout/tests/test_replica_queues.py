"""D-3794: every exhibit house opens onto a queue line, the way an RCT2 ride does (a queueless ride holds one waiting guest,
so a house on a bare path turns visitors away). The check reads the emitted layout JSON, not the generator's internals.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import emit  # noqa: E402
from replica.park import door_geometry  # noqa: E402
from replica.tables import BRONX_META, DIR_STEP, GATES  # noqa: E402

FACING = {name: d for d, name in emit.DIR_NAME.items()}
MIN_QUEUE, MAX_QUEUE = 3, 8


def line_tiles(entry):
    (x0, y0), (x1, y1) = entry["from"], entry["to"]
    return {(x, y) for y in range(min(y0, y1), max(y0, y1) + 1) for x in range(min(x0, x1), max(x0, x1) + 1)}


def flood(start, allowed):
    seen, todo = set(), deque([start])
    while todo:
        t = todo.popleft()
        if t in seen or t not in allowed:
            continue
        seen.add(t)
        todo.extend((t[0] + dx, t[1] + dy) for dx, dy in DIR_STEP.values())
    return seen


class EveryHouseHasAQueueLine(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.park, heights, _ = make_replica.build()
        high = max(heights.values()) + (max(heights.values()) % 2)
        cls.layout = emit.layout_json(cls.park, heights, make_replica.LOW, high, [], BRONX_META)
        entries = cls.layout["paths"]  # bridge decks are walking path too
        cls.queue = set().union(*(line_tiles(p) for p in entries if p.get("queue")))
        cls.walk = set().union(*(line_tiles(p) for p in entries if not p.get("queue")))

    def fronts(self, house):
        _, (entrance_front, exit_front) = door_geometry(tuple(house["tile"]), FACING[house["facing"]])
        return entrance_front, exit_front

    def test_each_house_entrance_opens_onto_a_queue_tile(self):
        self.assertTrue(self.layout["houses"])
        for house in self.layout["houses"]:
            with self.subTest(house=house["name"]):
                self.assertIn(self.fronts(house)[0], self.queue)

    def test_each_queue_run_is_three_to_eight_tiles_and_ends_on_the_walking_network(self):
        for house in self.layout["houses"]:
            with self.subTest(house=house["name"]):
                front = self.fronts(house)[0]
                run = flood(front, self.queue)
                self.assertTrue(MIN_QUEUE <= len(run) <= MAX_QUEUE, f"queue of {len(run)} tiles at {front}")
                joins = {(x + dx, y + dy) for x, y in run for dx, dy in DIR_STEP.values()} & self.walk
                self.assertTrue(joins, f"the queue at {front} touches no walking path")

    def test_queues_are_dead_ends_so_walking_paths_alone_reach_every_exit_and_gate(self):
        """A wandering guest does not walk through a queue, so the network must stay whole without the queue tiles."""
        reached = flood(GATES[0].front, self.walk) | flood(GATES[1].front, self.walk)  # guests enter at either gate
        outside = {t for g in GATES for t in g.approach}  # the street outside, joined to the park by the gate building
        self.assertEqual(reached, self.walk - outside, f"{len(self.walk - outside - reached)} walking tiles cut off by the queues")
        for house in self.layout["houses"]:
            self.assertIn(self.fronts(house)[1], reached, f"{house['name']}'s exit is not on the walking network")

    def test_a_queue_touches_a_walking_path_only_at_its_join_and_beside_the_exit(self):
        """A mid-queue side contact would let wanderers step in; the exit front beside the entrance front is the one allowed."""
        for house in self.layout["houses"]:
            front, exit_front = self.fronts(house)
            run = flood(front, self.queue)
            touching = {(x + dx, y + dy) for x, y in run for dx, dy in DIR_STEP.values()} & self.walk
            touching.discard(exit_front)
            with self.subTest(house=house["name"]):
                self.assertEqual(len(touching), 1, f"queue at {front} touches walking tiles {sorted(touching)}")


if __name__ == "__main__":
    unittest.main()
