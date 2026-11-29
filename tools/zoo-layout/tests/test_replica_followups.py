"""M29b replica follow-ups: species against zones, gate walks, ponds, the land outside the fence.
Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import make_replica  # noqa: E402
from replica import outlines  # noqa: E402
from replica.tables import A, AVIARY, HOUSES, ZONE_ROSTER, display_species  # noqa: E402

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


if __name__ == "__main__":
    unittest.main()
