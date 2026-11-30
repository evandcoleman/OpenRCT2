"""M31 S3: the replica core works on any park, not only the Bronx Zoo. Stub pruning (replica/stubs.py), house access
(replica/access.py) and the layout emitter (emit.layout_json with a meta table) run on a hand-built 20x20 grid.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import types
import unittest
from types import MappingProxyType

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

from replica import access, emit, stubs  # noqa: E402
from replica.tables import DIR_NAME, GATE, N4, NORTH, SOUTH, STEEL, Gate  # noqa: E402

GRID = 20
MARGIN = 2  # the outer two rows of the grid are not ground a piece may take


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


def line(a, b):
    return set(rect_tiles((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1]))))


def inside(t):
    return MARGIN <= t[0] <= GRID - 1 - MARGIN and MARGIN <= t[1] <= GRID - 1 - MARGIN


def ground(paths, anchors=frozenset(), field=None):
    """A Ground over the test grid: free ground is inside the margin and off every anchored tile."""
    return access.Ground(paths=paths, is_free=lambda t, blocked: inside(t) and t not in blocked and t not in anchors,
                         walkable=inside, field=field or (lambda: {}))


def dead_ends(paths):
    return {t for t in paths if sum((t[0] + dx, t[1] + dy) in paths for dx, dy in N4) <= 1}


def connected(paths):
    start = min(paths)
    seen, todo = {start}, [start]
    while todo:
        t = todo.pop()
        for dx, dy in N4:
            n = (t[0] + dx, t[1] + dy)
            if n in paths and n not in seen:
                seen.add(n)
                todo.append(n)
    return seen == set(paths)


# a ring walk round the grid, a blind tail off its west side, and a tail along the south side of a pen off its east side
LOOP = line((3, 3), (16, 3)) | line((3, 16), (16, 16)) | line((3, 3), (3, 16)) | line((16, 3), (16, 16))
BLIND_TAIL = line((4, 13), (7, 13))
PEN = (10, 6, 13, 8)
VIEW_TAIL = line((10, 9), (15, 9))
GATE_FRONT = (8, 4)  # a one-tile stub that something stands at the end of (a pen gate's front): a dead end that stays


class PruneStubsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        paths = LOOP | BLIND_TAIL | VIEW_TAIL | {GATE_FRONT}
        cls.before, cls.given = frozenset(paths), set(paths)
        cls.pen_tiles = [rect_tiles(PEN)]
        cls.after, cls.unjoinable = stubs.prune_pass(ground(cls.given, anchors=frozenset(rect_tiles(PEN))), {GATE_FRONT},
                                                     cls.pen_tiles, avoid=set())

    def test_a_tail_that_views_nothing_is_pruned_back_to_its_junction(self):
        self.assertFalse(BLIND_TAIL & self.after)
        self.assertIn((3, 13), self.after)

    def test_a_viewing_tail_is_joined_to_the_network_and_keeps_its_pen_side(self):
        viewing = stubs.viewing_tiles(self.pen_tiles, self.before)
        self.assertTrue(viewing)
        self.assertLessEqual(viewing, self.after)
        self.assertFalse(self.unjoinable)

    def test_no_dead_end_is_left_but_the_kept_tiles(self):
        self.assertEqual(dead_ends(self.after), {GATE_FRONT})
        self.assertTrue(connected(self.after))

    def test_the_input_network_is_not_changed(self):
        self.assertEqual(self.given, self.before)
        self.assertNotEqual(self.after, self.given)

    def test_the_loop_is_untouched(self):
        self.assertLessEqual(LOOP, self.after)


# a house plot north of an east-west walk; the plot is the house's own ground
WALK = line((2, 15), (17, 15))
PLOT = (6, 4, 12, 8)


class HouseAccessTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        anchors = {t: "plot" for t in rect_tiles(PLOT)}
        cls.paths = frozenset(WALK)
        blocked = access.ring(list(anchors), 1)

        def free_tile(t, owner=None):
            return inside(t) and anchors.get(t, owner) == owner

        cls.plan = access.place_house(ground(set(WALK), anchors=frozenset(anchors)), "plot", PLOT, free_tile, blocked)

    def test_the_house_gets_a_queue_from_its_entrance_to_beside_the_walk(self):
        self.assertIsNotNone(self.plan)
        entrance, exit_front = self.plan.fronts
        queue = self.plan.queue
        self.assertEqual(queue[0], entrance)
        self.assertTrue(3 <= len(queue) <= 8, queue)
        self.assertFalse(set(queue) & self.paths)
        self.assertIn(access.queue_join(queue, self.paths), self.paths)

    def test_the_exit_joins_the_walk(self):
        route = self.plan.exit_route
        self.assertEqual(route[0], self.plan.fronts[1])
        self.assertIn(route[-1], self.paths)

    def test_the_doors_stand_on_free_ground_beside_the_house(self):
        x, y = self.plan.nw
        body = set(rect_tiles((x, y, x + 2, y + 2)))
        self.assertLessEqual(body, set(rect_tiles(PLOT)))
        for door in self.plan.doors:
            self.assertNotIn(door, body)
            self.assertTrue(any((door[0] + dx, door[1] + dy) in body for dx, dy in N4))

    def test_a_plot_with_no_way_out_gets_no_house(self):
        walled = {t: "plot" for t in rect_tiles((2, 2, 17, 17))}
        plan = access.place_house(ground(set(WALK), anchors=frozenset(walled)), "plot", PLOT,
                                  lambda t, owner=None: inside(t) and walled.get(t, owner) == owner and t in rect_tiles(PLOT),
                                  access.ring(list(walled), 1))
        self.assertIsNone(plan)


def objective(counts):
    return {"kind": "guestsBy", "year": 2, "target": 100 + counts["animals"]}


META = MappingProxyType({
    "stem": "test-zoo",
    "name": "Test Zoo",
    "details": "{pens} pen, {houses} house, {species} species: {target} guests by year {year}.",
    "category": "beginner",
    "objective": objective,
    "finances": {"cash": 10000.0, "loan": 5000.0, "maxLoan": 20000.0},
    "entranceFee": 2.5,
    "startingGuests": 0,
    "staff": {"zookeepers": 1, "vets": 0, "mechanics": 0},
    "credits": "A hand-built test grid.",
    "seed": (7, 8),
})


class EmitTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        gate = Gate("Test Gate", (10, 16), NORTH)
        pen = {"id": "yard", "rects": [PEN], "barrier": STEEL, "habitat": (1, 1, 0, 0), "species": "zoo.animal.zebra",
               "count": 3, "surface": None, "pool": None}
        house = {"spec": ("zoo.ride.house_jungle", "Test House", [("terrarium", "zoo.animal.fosa", 1)]), "nw": (4, 4),
                 "facing": SOUTH}
        queue = [(6, 8), (6, 9), (6, 10)]
        cls.park = types.SimpleNamespace(
            size=GRID, entrances=(gate,), bodies=[], pens=[pen], gates={"yard": ((11, 8), SOUTH)}, no_scatter={"yard"},
            aviary=None, houses=[house], moats=[], queue_tiles=set(queue), decks=[], footprints=[], shops=[], ride=None,
            runs=[((6, 8), (6, 10)), ((3, 11), (16, 11))])
        cls.layout = emit.layout_json(cls.park, {}, 2, 6, [], META)

    def test_the_scenario_comes_from_the_meta(self):
        self.assertEqual(self.layout["scenario"], {
            "name": "Test Zoo", "details": "1 pen, 1 house, 2 species: 103 guests by year 2.", "category": "beginner",
            "objective": {"kind": "guestsBy", "year": 2, "target": 103}})

    def test_money_staff_guests_credits_and_seed_come_from_the_meta(self):
        self.assertEqual(self.layout["finances"], {"cash": 10000.0, "loan": 5000.0, "maxLoan": 20000.0})
        self.assertEqual(self.layout["entranceFee"], 2.5)
        self.assertEqual(self.layout["startingGuests"], 0)
        self.assertEqual(self.layout["staff"], {"zookeepers": 1, "vets": 0, "mechanics": 0})
        self.assertEqual(self.layout["credits"], "A hand-built test grid.")
        self.assertEqual(self.layout["seed"], [7, 8])

    def test_the_map_and_entrances_come_from_the_park(self):
        self.assertEqual(self.layout["map"], {"width": GRID, "height": GRID})
        self.assertEqual(self.layout["terrain"]["heightmap"]["png"], "test-zoo-height.png")
        self.assertEqual(self.layout["entrances"], [{"tile": [10, 16], "facing": "north"}])
        self.assertEqual(self.layout["peepSpawns"], [{"tile": [10, 18], "facing": "south"}])

    def test_pens_houses_and_queues_are_emitted(self):
        (pen, house) = (self.layout["pens"][0], self.layout["houses"][0])
        self.assertEqual(pen["gate"], {"tile": [11, 8], "edge": DIR_NAME[SOUTH], "object": GATE})
        self.assertEqual(house["name"], "Test House")
        self.assertEqual(house["displays"], [{"kind": "terrarium", "species": [{"id": "zoo.animal.fosa", "count": 1}]}])
        self.assertEqual(self.layout["paths"][0], {"from": [6, 8], "to": [6, 10], "queue": True})
        self.assertNotIn("queue", self.layout["paths"][1])

    def test_the_meta_is_not_changed(self):
        self.layout["finances"]["cash"] = 0
        self.layout["staff"]["vets"] = 9
        self.assertEqual(META["finances"]["cash"], 10000.0)
        self.assertEqual(META["staff"]["vets"], 0)


if __name__ == "__main__":
    unittest.main()
