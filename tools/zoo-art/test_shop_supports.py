"""Guards for the supports and plank floors under shops and facilities (M15 review, D-2520).

Ground truth is the engine's own tables, read here independently of the generator:
  Shop.cpp / Facility.cpp      draw DrawSupportForSequenceA<flatTrack1x1A> with the ride type's wooden support type,
                               and SPR_FLOOR_PLANKS (+ _90_DEG for odd directions) under the stall when it has supports;
  TED.FlatRide.h               kFlatTrack1x1ASeq0 carries one wooden subtype, rotated by direction
                               (rotatedWoodenSupportSubTypes) into both straight orientations;
  rtd/shops/*.h                no shop sets a supportType, so the wooden type is the default, truss;
  WoodenSupports.cpp           WoodenSupportImageIds[truss] gives {Full, Half, Flat, Slope} per orientation;
                               WoodenSupportsPaintSetupCommon paints Slope + word_97B3C4[slope] at the ground's base
                               height (a steep slope adds + 4 one step higher), Full / Half pieces of 32 / 16 z above,
                               and Flat 2 z under the first piece when the stall stands above a path or scenery.
Every slot that reach gives must be outside the out-of-scope list, carry an open sprite, and sit on the engine's
geometry: a piece fills its tile column from the ground to its top, a floor is the tile plate at the stall's base.
"""
import json
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
from test_base_gfx import ROOT, cpp_table, footprint, polygon_pixels, project  # noqa: E402
from test_path_gfx import CORNER_XY, LEGS, check_support, ground_z, solid_pixels  # noqa: E402

SRC = os.path.join(ROOT, "src", "openrct2")
WOODEN_CPP = os.path.join(SRC, "paint", "support", "WoodenSupports.cpp")
SHOP_PAINT = [os.path.join(SRC, "paint", "track", "shops", f) for f in ("Shop.cpp", "Facility.cpp")]
TED_FLAT = os.path.join(SRC, "ride", "ted", "TED.FlatRide.h")
SHOP_RTDS = os.path.join(SRC, "ride", "rtd", "shops")
TRACK_PAINT_H = os.path.join(SRC, "ride", "TrackPaint.h")
SLOPE_H = os.path.join(SRC, "world", "tile_element", "Slope.h")
OUT_OF_SCOPE = os.path.join(ROOT, "docs", "zoo", "audit", "m15-out-of-scope.json")

PLANK_DEPTH = 2      # z: the floor is a board this thick under the stall's base
DIAGONAL = 0x10      # kTileSlopeDiagonalFlag


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def surface_slopes():
    """Every slope a surface tile can take: one to three corners raised, and the four steep diagonals."""
    gentle = [s for s in range(1, 15)]
    three = [s for s in gentle if bin(s).count("1") == 3]
    return gentle + [DIAGONAL | s for s in three]


def shop_subtypes():
    """The straight orientations a shop's supports take: its sequence's subtype under every direction."""
    seq = re.search(r"kFlatTrack1x1ASeq0\s*=\s*\{(.*?)\};", read(TED_FLAT), re.S).group(1)
    subtype = re.search(r"woodenSupports\s*=\s*\{\s*WoodenSupportSubType::(\w+)", seq).group(1)
    table = re.search(r"rotatedWoodenSupportSubTypes[^=]*=\s*\{(.*?)\};", read(WOODEN_CPP), re.S).group(1)
    rows = re.findall(r"\{([^{}]*)\}", table)
    order = ["neSw", "nwSe", "corner0", "corner1", "corner2", "corner3"]
    return set(re.findall(r"WoodenSupportSubType::(\w+)", rows[order.index(subtype)]))


def truss_ids():
    """{orientation: (Full, Half, Flat, Slope)} from WoodenSupportImageIds' truss block."""
    text = read(WOODEN_CPP)
    block = text[text.index("WoodenSupportImageIds"):text.index("// WoodenSupportType::mine")]
    rows = re.findall(r"\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\},\s*//\s*WoodenSupportSubType::(\w+)", block)
    return {name: tuple(int(n) for n in row) for *row, name in rows}


def plank_ids():
    text = read(TRACK_PAINT_H)
    return tuple(int(re.search(r"\b%s\s*=\s*(\d+)" % name, text).group(1))
                 for name in ("SPR_FLOOR_PLANKS", "SPR_FLOOR_PLANKS_90_DEG"))


def shop_slots():
    """g1 slot -> (role, orientation, slope, z band low, z band high) for every support or floor a shop can draw."""
    word = cpp_table(WOODEN_CPP, "word_97B3C4")
    ids = truss_ids()
    out = {}
    for name in shop_subtypes():
        full, half, flat, slope_base = ids[name]
        out[full] = ("full", name, 0, 0, 32)
        out[half] = ("half", name, 0, 0, 16)
        out[flat] = ("flat", None, 0, 0, 2)
        for slope in surface_slopes():
            out[slope_base + word[slope]] = ("slope", name, slope, 0, 16)
            if slope & DIAGONAL:
                out[slope_base + word[slope] + 4] = ("slope", name, slope, 16, 32)
    floor, floor_90 = plank_ids()
    out[floor] = ("planks", "x", 0, 0, 0)
    out[floor_90] = ("planks", "y", 0, 0, 0)
    return out


def out_of_scope_g1():
    with open(OUT_OF_SCOPE, encoding="utf-8") as handle:
        return [tuple(e["g1"]) for e in json.load(handle) if "g1" in e]


def pixels(index):
    open_set = g1_open.default_set()
    return open_set.g1_pixels(index) if open_set.has_g1(index) else {}


class ReachTests(unittest.TestCase):
    def test_shops_and_facilities_draw_the_flat_track_supports_and_planks(self):
        for path in SHOP_PAINT:
            text = read(path)
            self.assertIn("DrawSupportForSequenceA<TrackElemType::flatTrack1x1A>", text, path)
            self.assertIn("supportType.wooden", text, path)
        self.assertIn("SPR_FLOOR_PLANKS_90_DEG", read(SHOP_PAINT[0]))

    def test_no_shop_ride_type_changes_the_wooden_support_type(self):
        for name in os.listdir(SHOP_RTDS):
            self.assertNotIn("supportType", read(os.path.join(SHOP_RTDS, name)), name)

    def test_steep_slopes_are_the_diagonal_ones(self):
        self.assertIn("kTileSlopeDiagonalFlag = 0b00010000", read(SLOPE_H))
        word = cpp_table(WOODEN_CPP, "word_97B3C4")
        self.assertEqual(sorted(word[s] for s in surface_slopes() if s & DIAGONAL), [14, 15, 16, 17])

    def test_the_reach_is_fifty_one_slots(self):
        slots = shop_slots()
        self.assertEqual(len(slots), 51)
        self.assertEqual(sorted(slots), list(range(3390, 3397)) + list(range(3514, 3558)))

    def test_no_shop_slot_is_out_of_scope(self):
        hidden = sorted(i for i in shop_slots() for lo, hi in out_of_scope_g1() if lo <= i <= hi)
        self.assertEqual(hidden, [])

    def test_every_shop_slot_has_an_open_sprite(self):
        open_set = g1_open.default_set()
        missing = [i for i in sorted(shop_slots()) if not open_set.has_g1(i) or not pixels(i)]
        self.assertEqual(missing, [])


class SupportGeometryTests(unittest.TestCase):
    """Absolute: each piece against the tile column its paint anchor names and the ground of its slope."""

    def test_full_and_half_pieces_stack_from_their_base_to_their_top(self):
        for index, (role, name, _, _, hi) in sorted(shop_slots().items()):
            if role in ("full", "half"):
                check_support(self, pixels(index), "%d %s %s" % (index, role, name), lambda x, y: 0.0, hi, (name,))

    def test_slope_pieces_stand_on_the_ground_and_reach_the_flat_top(self):
        for index, (role, name, slope, lo, hi) in sorted(shop_slots().items()):
            if role != "slope":
                continue

            def ground(x, y, slope=slope, lo=lo):
                return ground_z(slope, x, y) - lo
            check_support(self, pixels(index), "%d %s slope %d (%d..%d)" % (index, name, slope, lo, hi), ground,
                          hi - lo, (name,))

    def test_flat_base_is_a_sill_under_both_orientations(self):
        flat = [i for i, (role, *_) in shop_slots().items() if role == "flat"]
        self.assertEqual(len(flat), 1)
        check_support(self, pixels(flat[0]), "%d flat" % flat[0], lambda x, y: 0.0, 2, tuple(LEGS))


class PlankTests(unittest.TestCase):
    """The floor is the whole tile plate at the stall's base (Shop.cpp paints it at {0, 0, height}), boards on edge."""

    def floors(self):
        return {i: axis for i, (role, axis, *_) in shop_slots().items() if role == "planks"}

    def test_floor_covers_the_tile_plate_at_the_stall_base(self):
        for index in self.floors():
            px = set(pixels(index))
            plate = footprint((0, 0, 0, 0))
            self.assertEqual(sorted(plate - px)[:4], [], "%d leaves part of the plate open" % index)
            slab = [(x, y, z) for x, y in CORNER_XY for z in (0, -PLANK_DEPTH)]
            self.assertEqual(sorted(px - solid_pixels(slab))[:4], [], "%d leaves the floor slab" % index)
            above = {x: min(y for (cx, y) in plate if cx == x) for x, _ in plate}
            self.assertEqual([p for p in px if p[0] in above and p[1] < above[p[0]]][:4], [], "%d rises" % index)

    def test_boards_run_along_their_axis(self):
        """Seams between boards are lines along the board axis: colour changes more often across it than along.
        Steps of 2 world units are whole screen pixels (project(2, 0) = (-2, 1), project(0, 2) = (2, 1))."""
        steps = {"x": project(2, 0, 0), "y": project(0, 2, 0)}
        for index, axis in self.floors().items():
            px = pixels(index)
            inner = polygon_pixels([project(x, y, 0) for x, y in ((4, 4), (28, 4), (28, 28), (4, 28))])
            changes = {}
            for name, (dx, dy) in steps.items():
                changes[name] = sum(px.get(p) != px.get((p[0] + int(dx), p[1] + int(dy))) for p in inner)
            across = "y" if axis == "x" else "x"
            self.assertGreater(changes[across], 4 * changes[axis] + 20, "%d boards along %s: %r"
                               % (index, axis, changes))


if __name__ == "__main__":
    unittest.main()
