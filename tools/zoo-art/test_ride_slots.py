"""Guards for the g1 slots the carousel paints besides its own object (M22a, D-3211, D-3217).

python3 -I -m unittest discover -s tools/zoo-art -p 'test_ride_slots.py'

Ground truth is the engine source, read here independently of the generator:
  TrackPaint.h          kFloorSpritesMulch {SE_SW, SW, SE, none} and kFenceSpritesRope {NE, SE, SW, NW} with their slots;
                        TrackPaintUtilPaintFloor paints the floor at {0, 0, height} with a {32, 32, 1} box, the fences
                        at {0, 0, height} on their tile edge (the boxes the coverage harness recorded);
  Paint.Entrance.cpp    the station's back image + direction in the box {2, 2, h} {28, 8, 30} rotated with the
                        direction (the screen-far edge), the front image over the tile from h + 30, and for an
                        entrance the ride name as scrolling text at h + station height in the station's scroll mode;
  ScrollingText.cpp     the scroll mode's pixel strip (kScrollPos2 for rct2.station.plain, scrollingMode 2, height 32).
Each sprite is checked against those boxes in absolute terms: its pixels lie inside the projection of its own box, it
reaches the ground where the box does, and the entrance's sign board lies under every pixel the engine may write text to.
"""
import json
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
import zoo_palette  # noqa: E402
from base_gfx import ride_slots  # noqa: E402
from test_base_gfx import ROOT, footprint, polygon_pixels, project  # noqa: E402

SRC = os.path.join(ROOT, "src", "openrct2")
TRACK_PAINT_H = os.path.join(SRC, "ride", "TrackPaint.h")
ENTRANCE_CPP = os.path.join(SRC, "paint", "tile_element", "Paint.Entrance.cpp")
SCROLLING_CPP = os.path.join(SRC, "drawing", "ScrollingText.cpp")
OUT_OF_SCOPE = os.path.join(ROOT, "docs", "zoo", "audit", "m15-out-of-scope.json")
STATION_PLAIN = range(22664, 22680)   # rct2.station.plain: $G1[22664..22679] (images.dat[0] is the preview)
STATION_HEIGHT = 32                   # rct2.station.plain properties.height
GLYPH_ROWS = 8                        # ScrollingText.cpp: a scrolling glyph is 8 rows below its strip point
TOLERANCE_PX = 1


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def sprite_ids(array):
    """Slots of a TrackPaint.h sprite array, in array order."""
    text = read(TRACK_PAINT_H)
    names = re.findall(r"(SPR_\w+)", re.search(r"%s\[\]\s*=\s*\{(.*?)\};" % array, text, re.S).group(1))
    return [int(re.search(r"\b%s\s*=\s*(\d+)" % name, text).group(1)) for name in names]


def scroll_strip(mode):
    text = read(SCROLLING_CPP)
    order = re.findall(r"kScrollPos\d+,", text[text.index("static constexpr const int16_t* kScrollPositions"):])
    table = order[mode].rstrip(",")
    body = re.search(r"%s\[\]\s*=\s*\{(.*?)\};" % table, text, re.S).group(1)
    return [(int(x), int(y)) for x, y in re.findall(r"ScrollPos\(\s*(\d+),\s*(\d+)\s*\)", body)]


def box_pixels(x0, x1, y0, y1, z0, z1):
    """Screen pixels of a world box's projection (its hexagonal outline)."""
    corners = [project(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    out = set()
    for a in corners:
        for b in corners:
            for c in corners:
                out |= polygon_pixels([a, b, c])
    return out


def grow(pixels, by=TOLERANCE_PX):
    return {(x + dx, y + dy) for x, y in pixels for dx in range(-by, by + 1) for dy in range(-by, by + 1)}


def pixels(index):
    gfx = g1_open.default_set()
    return gfx.g1_pixels(index) if gfx.has_g1(index) else {}


def index_of(rgba):
    return {rgb: i for i, rgb in enumerate(zoo_palette.standard_palette())}[tuple(rgba[:3])]


# StationObject.cpp: entranceBack is the first image after the preview (g1 22664), front + 4, exit back + 8, front + 12.
# The world box of each fence (TrackPaint.cpp TrackPaintUtilPaintFences: offset and box per edge, from the recorder).
FENCE_BOXES = {"NE": (2, 3, 0, 32), "SE": (0, 32, 30, 31), "SW": (30, 31, 0, 32), "NW": (0, 32, 2, 3)}
FENCE_TOP = 9                 # the box's z 2 + 7
# Floor edges (screen-relative): SW is the x = 32 edge, SE the y = 32 edge.
FLOOR_EDGES = ({"SE", "SW"}, {"SW"}, {"SE"}, set())


class ReachTests(unittest.TestCase):
    def test_the_slots_are_the_engines(self):
        self.assertEqual(sprite_ids("kFloorSpritesMulch"), list(range(22134, 22138)))
        self.assertEqual(sprite_ids("kFenceSpritesRope"), list(range(22138, 22142)))
        self.assertEqual(ride_slots.FLOOR_SLOTS, tuple(range(22134, 22138)))
        self.assertEqual(ride_slots.FENCE_SLOTS, tuple(range(22138, 22142)))
        self.assertEqual(ride_slots.STATION_FIRST, STATION_PLAIN.start)

    def test_the_entrance_paint_is_what_the_guards_assume(self):
        text = read(ENTRANCE_CPP)
        self.assertIn("{ { 2, 2, height }, { 28, 8, 30 } }", text)
        self.assertIn("{ { 2, 2, height + 30 }, { 28, 28, frontBoundBoxZ } }", text)
        self.assertIn("const auto frontBoundBoxZ = isExit ? 1 : 17;", text)
        self.assertIn("{ 0, 0, height + stationObj.Height }", text)

    def test_no_carousel_slot_is_out_of_scope(self):
        with open(OUT_OF_SCOPE, encoding="utf-8") as handle:
            ranges = [tuple(e["g1"]) for e in json.load(handle) if "g1" in e]
        slots = list(range(22134, 22142)) + list(STATION_PLAIN)
        self.assertEqual([i for i in slots for lo, hi in ranges if lo <= i <= hi], [])

    def test_every_slot_has_an_open_sprite(self):
        slots = list(range(22134, 22142)) + list(STATION_PLAIN)
        self.assertEqual([i for i in slots if not pixels(i)], [])


class FloorTests(unittest.TestCase):
    def test_each_floor_covers_its_tile_and_draws_edging_only_on_its_edges(self):
        tile = footprint((0, 0, 0, 0))
        for slot, edges in zip(range(22134, 22138), FLOOR_EDGES):
            got = set(pixels(slot))
            self.assertEqual(tile - got, set(), f"{slot}: the tile plate has holes")
            allowed = set(tile)
            for edge in edges:
                allowed |= box_pixels(*ride_slots.FLOOR_EDGING[edge], -ride_slots.FLOOR_DEPTH, ride_slots.EDGING_TOP)
            self.assertEqual(got - grow(allowed, 0), set(), f"{slot}: pixels off the tile and its edging")
            if edges:
                self.assertGreater(len(got - tile), 0, f"{slot}: no edging drawn")


class FenceTests(unittest.TestCase):
    def test_each_fence_stands_on_its_edge_along_the_whole_tile(self):
        for slot, (edge, (x0, x1, y0, y1)) in zip(range(22138, 22142), FENCE_BOXES.items()):
            got = set(pixels(slot))
            allowed = grow(box_pixels(x0, x1, y0, y1, 0, FENCE_TOP))
            self.assertEqual(got - allowed, set(), f"{slot} {edge}: pixels off its edge's box")
            ends = [project(x0, y0, 0), project(x1, y1, 0)]
            for ex, ey in ends:
                near = {(x, y) for x, y in got if abs(x + 0.5 - ex) <= 2 and abs(y + 0.5 - ey) <= 2}
                self.assertTrue(near, f"{slot} {edge}: the fence does not reach the edge's end {ex, ey}")


def back_box(direction):
    """World box of the back image: {2, 2} {28, 8} rotated, i.e. 28 x 8 for even directions, 8 x 28 for odd."""
    return (2, 30, 2, 10) if direction % 2 == 0 else (2, 10, 2, 30)


class EntranceTests(unittest.TestCase):
    def test_each_back_image_stands_in_its_box_on_the_ground(self):
        for kind, first in (("entrance", STATION_PLAIN.start), ("exit", STATION_PLAIN.start + 8)):
            for d in range(4):
                got = set(pixels(first + d))
                x0, x1, y0, y1 = back_box(d)
                allowed = grow(box_pixels(x0, x1, y0, y1, 0, 30))
                self.assertEqual(got - allowed, set(), f"{kind} back {d}: pixels off its box")
                ground = max(project(x1, y1, 0)[1], project(x0, y1, 0)[1], project(x1, y0, 0)[1])
                self.assertLessEqual(abs(max(y for _x, y in got) + 1 - ground), TOLERANCE_PX,
                                     f"{kind} back {d}: does not stand on the ground")

    def test_each_front_image_stays_over_its_tile(self):
        for kind, first in (("entrance", STATION_PLAIN.start + 4), ("exit", STATION_PLAIN.start + 12)):
            for d in range(4):
                got = set(pixels(first + d))
                self.assertTrue(got, f"{kind} front {d}: empty")
                allowed = grow(box_pixels(0, 32, 0, 32, 0, ride_slots.SIGN_TOP + 2))
                self.assertEqual(got - allowed, set(), f"{kind} front {d}: pixels off its tile column")

    def test_the_entrance_sign_lies_under_every_scrolling_text_pixel(self):
        board = set(ride_slots.SIGN_BOARD)
        # the text image: 64 x 40, x offset -32, painted at {0, 0, h + station height}
        strip = {(x - 32, y + r - STATION_HEIGHT) for x, y in scroll_strip(2) for r in range(GLYPH_ROWS)}
        for d in range(4):
            front = pixels(STATION_PLAIN.start + 4 + d)
            off = sorted(p for p in strip if p not in front or index_of(front[p]) not in board)
            self.assertEqual(off, [], f"entrance front {d}: text pixels off the sign board")


if __name__ == "__main__":
    unittest.main()
