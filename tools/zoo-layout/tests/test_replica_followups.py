"""M29b replica follow-ups: species against zones, gate walks, ponds, the land outside the fence.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import osm, outlines, paths as netpaths, vegetation, water  # noqa: E402
from replica.tables import A, AVIARY, DIR_STEP, HOUSES, ZONE_ROSTER, display_species  # noqa: E402

_BUILT = {}


def built():
    """The park, built once for every test in this module."""
    if not _BUILT:
        _BUILT["park"], _BUILT["heights"], _BUILT["slopes"] = make_replica.build()
    return _BUILT["park"]


class SpeciesBelongToTheirZone(unittest.TestCase):
    def test_every_pen_species_is_on_its_zones_roster(self):
        for pen in built().pens:
            if pen["species"]:
                self.assertIn(pen["species"], {A(s) for s in ZONE_ROSTER[pen["zone"]]},
                              f"{pen['id']} holds {pen['species']} but zone {pen['zone']} does not")

    def test_every_house_display_and_the_aviary_species_is_on_its_zones_roster(self):
        park = built()
        for house in park.houses:
            zone = house["piece"]["zone"]
            for entry in HOUSES[house["piece"]["id"]][2]:
                for species, _ in display_species(entry):
                    self.assertIn(species, {A(s) for s in ZONE_ROSTER[zone]}, f"{house['piece']['id']}: {species}")
        self.assertIn(AVIARY[1], {A(s) for s in ZONE_ROSTER[park.piece(AVIARY[0])["zone"]]})

    def test_a_pen_in_an_outlined_zone_starts_mostly_inside_that_zones_box(self):
        """The first rect (the gate rect the v0 pens fixed) must not stand in a neighbouring zone's ground: the tigers sat
        beside the Wild Asia elephants because their rect was mostly in Wild Asia's box, not Tiger Mountain's."""
        boxes = {z.id: z.box for z in outlines.ZONES}
        boxes_of_pen = {"dholes": (48, 82, 50, 84)}  # REFERENCE row 22 puts the dholes beside, not inside, the Big Bears box
        added = {p["id"] for p in built().leftover}
        for pen in built().pens:
            box = boxes_of_pen.get(pen["id"], boxes.get(pen["zone"]))
            if box is None or pen["id"] in added:
                continue
            x0, y0, x1, y1 = pen["seed"]
            tiles = [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]
            inside = sum(1 for x, y in tiles if box[0] <= x <= box[2] and box[1] <= y <= box[3])
            with self.subTest(pen=pen["id"]):
                self.assertGreaterEqual(inside / len(tiles), 0.5, f"{pen['id']}'s first rect {pen['seed']} is outside zone box {box}")


# A gate may be at most this many steps of footpath farther from the entrance than the pen's best possible gate. The generator
# moves a gate only for a saving of GATE_MARGIN (2) steps, because a move costs a spur tile and a stub: so a gate can be one step
# worse than the best, and 2 leaves no room for a real detour such as the old strip behind a neighbouring pen (67 steps).
GATE_SLACK = 2


class GatesAreNearTheEntranceByFoot(unittest.TestCase):
    def test_every_gate_is_reachable_on_foot_from_the_entrance(self):
        park = built()
        walk = park.walk_from_entrance()
        for pen in park.pens:
            inside, edge = park.gates[pen["id"]]
            dx, dy = DIR_STEP[edge]
            self.assertIn((inside[0] + dx, inside[1] + dy), walk, f"{pen['id']}'s gate front is not on the walkable network")

    def test_no_gate_is_much_farther_by_path_than_the_pens_best_possible_gate(self):
        park = built()
        walk = park.walk_from_entrance()
        for pen in park.pens:
            pen_tiles = set(pen["tiles"])
            x0, y0, x1, y1 = pen["rects"][0]  # the loader wants the gate on the first rect
            best = min(walk[(x + dx, y + dy)] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) for dx, dy in DIR_STEP.values()
                       if (x + dx, y + dy) not in pen_tiles and (x + dx, y + dy) in park.paths and (x + dx, y + dy) in walk)
            inside, edge = park.gates[pen["id"]]
            front = (inside[0] + DIR_STEP[edge][0], inside[1] + DIR_STEP[edge][1])
            with self.subTest(pen=pen["id"]):
                self.assertLessEqual(walk[front], best + GATE_SLACK,
                                     f"{pen['id']}: gate is {walk[front]} steps from the entrance, a gate {best} steps away was possible")


# the OSM ponds of the northern chain (REFERENCE section 5, "Northern Ponds"): the upper pond and the small one beside the path
NORTHERN_POND_IDS = ("way/742062936", "way/1133167833")


class NorthernPonds(unittest.TestCase):
    def test_every_northern_pond_of_osm_is_a_water_body(self):
        park = built()
        wet = water.all_wet(park.bodies)
        for fid in NORTHERN_POND_IDS:
            with self.subTest(pond=fid):
                tiles = water.feature_tiles(fid)
                self.assertTrue(tiles)
                self.assertTrue(tiles <= wet, f"{fid} is not water in the layout")

    def test_every_body_sits_below_its_level_and_its_banks_rise_from_it(self):
        """Bank below level: a body tile is dug under its level, and the land beside it steps up from the level."""
        park = built()
        heights = _BUILT["heights"]
        for body in park.bodies:
            for t in body.tiles:
                self.assertLess(heights[t], body.level, f"{body.name} tile {t}")
            for t, (low, high) in water.shore_bounds([body]).items():
                if t not in water.all_wet(park.bodies):
                    self.assertTrue(low <= heights[t] <= high, f"{body.name} bank {t}: {heights[t]} outside {low}..{high}")


def region_tiles(region):
    if "polygon" in region:
        return water.rasterise([tuple(v) for v in region["polygon"]])
    return {(x, y) for x0, y0, x1, y1 in region["rects"] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}


def inside_zoo(t):
    x0, y0, x1, y1 = netpaths.ZOO_BOX
    return x0 <= t[0] <= x1 and y0 <= t[1] <= y1


class OutsideTheZoo(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.scatter = vegetation.scatter_entries()
        cls.outer = [s for s in cls.scatter if not any(inside_zoo(t) for t in region_tiles(s["region"]))]

    def test_woodland_and_lawn_are_scattered_outside_the_zoo_box(self):
        wooded = [s for s in self.outer if s["density"] == vegetation.DENSITY["woods"]]
        self.assertGreaterEqual(len(wooded), 3, "Bronx Park's woods around the zoo")
        self.assertTrue(any(s["density"] == vegetation.DENSITY["lawn"] for s in self.outer))

    def test_outer_woods_stand_on_osm_woodland_and_outer_lawn_on_osm_grass_or_park(self):
        woods = {t for t in vegetation._tiles_with(vegetation.WOODS_TAGS)}
        open_ground = {t for t in vegetation._tiles_with(vegetation.LAWN_TAGS + vegetation.PARK_TAGS)}
        for s in self.outer:
            tiles = region_tiles(s["region"])
            allowed = woods if s["density"] == vegetation.DENSITY["woods"] else open_ground | woods
            self.assertTrue(tiles <= allowed, "a scatter region outside the zoo covers ground OSM does not tag as woods or grass")

    def test_the_outer_scatter_keeps_clear_of_paths_pens_and_water(self):
        for s in self.outer:
            self.assertTrue(all(s["avoid"][k] for k in ("paths", "pens", "houses", "footprints", "water", "shops")))


class StaircasePaths(unittest.TestCase):
    def test_the_final_network_has_no_staircase_run(self):
        """Three or more corner tiles in a row read as a staircase. The gate spurs and links laid after the OSM network used to
        add some (the geometry test only checks the network before them)."""
        tiles = built().paths
        corners = {t for t in tiles if netpaths._is_corner(t, tiles)}
        runs = [sorted(c) for c in netpaths.components(corners) if len(c) >= 3]
        self.assertEqual(runs, [])

    def test_straightening_keeps_every_gate_front_and_deck_landing_on_the_network(self):
        park = built()
        for pen in park.pens:
            self.assertIn(park.spur_tile[pen["id"]], park.paths, pen["id"])
        for deck in park.decks:
            for landing in deck.landings:
                self.assertIn(landing, park.paths)
        self.assertTrue(park.connected())


if __name__ == "__main__":
    unittest.main()
