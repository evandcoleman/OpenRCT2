"""Guards for the m22b reviewer (M22b step 17): its geometry and the C++ trace harness must agree on the same numbers."""
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import m22b_review as rv  # noqa: E402
from models import monorail_car_parts as mcp  # noqa: E402
import zoo_common as zc  # noqa: E402

HEADER = os.path.join(HERE, "..", "..", "src", "openrct2", "zoo", "harness", "MonorailTrainTrace.h")
SOURCE = os.path.join(HERE, "..", "..", "src", "openrct2", "zoo", "harness", "MonorailTrainTrace.cpp")


def cpp_constant(path, name):
    with open(path) as fh:
        match = re.search(rf"{name}\s*=\s*(-?[0-9.]+);", fh.read())
    return float(match.group(1))


class ReviewerAgreesWithTheHarness(unittest.TestCase):
    def test_the_bogie_patch_is_the_car_parts(self):
        self.assertEqual(cpp_constant(HEADER, "kBogieX"), mcp.BOGIE_X)
        self.assertEqual(cpp_constant(HEADER, "kBogieHalfLength"), mcp.BOGIE_HALF_LENGTH)
        self.assertEqual(cpp_constant(HEADER, "kBogieHalfWidth"), mcp.BOGIE_HALF_WIDTH)
        self.assertEqual(cpp_constant(HEADER, "kRailTopBelowPath"), zc.RAIL_TOP_BELOW_PATH)
        self.assertEqual(cpp_constant(HEADER, "kBogieRamp"), mcp.BOGIE_RAMP)

    def test_the_step_budget_is_the_harness_budget(self):
        self.assertEqual(cpp_constant(SOURCE, "kCheapestStepCost"), rv.CHEAPEST_STEP)
        self.assertEqual(cpp_constant(SOURCE, "kStepCarrySlack"), rv.STEP_SLACK)

    def test_piece_ids_are_the_engines(self):
        with open(os.path.join(HERE, "..", "..", "src", "openrct2", "ride", "ted", "TrackElemType.h")) as fh:
            text = fh.read()
        for number, name in rv.PIECE_NAMES.items():
            self.assertRegex(text, rf"\b{name} = {number},")


class Geometry(unittest.TestCase):
    def test_lowest_row_is_the_lowest_pixel_centre_inside(self):
        square = [(0.0, 0.0), (4.0, 0.0), (4.0, 3.0), (0.0, 3.0)]
        self.assertEqual(rv.lowest_row_inside(square), 2)          # rows 0..2: centres 0.5, 1.5, 2.5
        thin = [(0.0, 0.0), (0.2, 0.0), (0.2, 2.9), (0.0, 2.9)]
        self.assertIsNone(rv.lowest_row_inside(thin))               # no pixel centre (x = 0.5) inside

    def test_projection_matches_the_engines_rotation(self):
        self.assertEqual(rv.screen(32, 0, 0, 0), (-32, 16))
        self.assertEqual(rv.screen(32, 0, 0, 1), (-32, -16))      # rotation 1: (x, y) -> (y, -x)
        self.assertEqual(rv.screen(10, 20, 6, 2), (10 - 20, -15 - 6))

    def test_a_flat_car_on_the_truth_has_its_bogies_below_its_anchor(self):
        truth = rv.Truth()
        car = {"x": 40, "y": 40, "z": 8, "anchorZ": 8, "piece": 0, "direction": 0, "progress": 0, "track": (32, 32, 0),
               "group": 0, "rank": 0, "paintedYaw": 0}
        row = truth.expected_bottom_row(dict(car, x=32 + 31, y=32 + 16, anchorZ=8), 0)
        self.assertIsNotNone(row)
        self.assertGreaterEqual(row, 0)


if __name__ == "__main__":
    unittest.main()
