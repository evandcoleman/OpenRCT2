"""M20 stall guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_stall_guards.py').

Measured on the committed object PNGs, every body view (directions 0..3) at zoom 0:
  readability   the sign's glyph and its field are both drawn (pixel counts), the glyph stands out from the field by
                a luma contrast, and enough glyph survives the engine's zoom-1 point sampling in its worst phase;
  distinctness  for every pair of stalls, in every view: a different identity ramp at least HUE_GAP_MIN degrees
                apart, ramp distributions at least RAMP_DISTANCE_MIN apart, and silhouettes (placed at the paint
                origin) overlapping at most IOU_MAX. Toilets vs first aid and food vs drink are the pairs that matter;
  D-3003        first aid draws no pixel in a red ramp.
The synthetic cases show each guard failing on the art it exists to stop.
"""
import itertools
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stall_guards as sg  # noqa: E402
import zoo_palette as zp  # noqa: E402

STALL_IDS = {
    "stall_food": "zoo.ride.food_stall",
    "stall_drink": "zoo.ride.drink_stall",
    "stall_toilets": "zoo.ride.toilets",
    "stall_info": "zoo.ride.info_kiosk",
    "stall_first_aid": "zoo.ride.first_aid",
    "stall_gift": "zoo.ride.gift_shop",
}
RED_RAMPS = (4, 13)

# Thresholds (D-3010), calibrated on the first committed art (2026-11-19), every view of every stall at zoom 0:
#   glyph px min 39 (info kiosk, dir 2), field px min 83 (drink cup), contrast min 58.1 (first aid's cream cross on
#   green), zoom-1 glyph min 9 (info kiosk); hue gap min 20.9 (food orange vs gift red), ramp distance min 0.28 (food
#   vs gift, dir 0), IoU max 0.854 (first aid vs gift); toilets vs first aid IoU 0.838, food vs drink 0.61..0.64.
# Each threshold sits below (above, for IoU) the measured value with room for a small repaint, and far from what the
# synthetic bad art scores (identical silhouettes IoU 1.0, one colour ramp distance 0, a two-red hue gap under 3).
GLYPH_MIN_PX = 24
FIELD_MIN_PX = 50
CONTRAST_MIN = 50.0
GLYPH_MIN_PX_ZOOM1 = 6
HUE_GAP_MIN = 18.0
RAMP_DISTANCE_MIN = 0.25
IOU_MAX = 0.90


def ramp_colour(ramp, shade=6):
    return zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * ramp + shade]


def committed(asset):
    object_dir, obj = sg.load_object(STALL_IDS[asset])
    with open(os.path.join(sg.SIGN_TRUTH, f"{STALL_IDS[asset]}.json")) as fh:
        truth = json.load(fh)
    return object_dir, obj, truth


def views(asset):
    """{direction: (pixels, image entry, sign-truth slot)} for the four body views."""
    object_dir, obj, truth = committed(asset)
    out = {}
    for d, slot in sg.body_slots(obj).items():
        entry = obj["images"][slot]
        out[d] = (sg.load_image(object_dir, entry), entry, truth["slots"][str(slot)])
    return out


class GuardsCatchBadArt(unittest.TestCase):
    """Red cases: each guard on synthetic art it must refuse."""

    def square(self, colour, x0=0, y0=0, size=10):
        return {(x, y): colour for x in range(x0, x0 + size) for y in range(y0, y0 + size)}

    def test_a_glyph_the_colour_of_its_field_is_unreadable(self):
        pixels = self.square(ramp_colour(7))
        truth = {"glyph": sg.runs([(x, y) for x in range(3, 7) for y in range(3, 7)]),
                 "field": sg.runs([(x, y) for x in range(10) for y in range(10) if not (3 <= x < 7 and 3 <= y < 7)])}
        _, _, contrast, _ = sg.readability(pixels, truth)
        self.assertLess(contrast, CONTRAST_MIN)

    def test_a_one_pixel_glyph_vanishes_at_zoom_1(self):
        pixels = self.square(ramp_colour(7))
        pixels[(5, 5)] = ramp_colour(17, 11)
        truth = {"glyph": sg.runs([(5, 5)]), "field": sg.runs([p for p in pixels if p != (5, 5)])}
        glyph, _, _, zoom1 = sg.readability(pixels, truth)
        self.assertLess(glyph, GLYPH_MIN_PX)
        self.assertLess(zoom1, GLYPH_MIN_PX_ZOOM1)

    def test_two_stalls_in_one_colour_and_shape_are_not_distinct(self):
        a = self.square(ramp_colour(12))
        b = self.square(ramp_colour(12, 7))
        entry = {"x": 0, "y": 0}
        self.assertEqual(sg.identity_ramp(a), sg.identity_ramp(b))
        self.assertLess(sg.ramp_distance(a, b), RAMP_DISTANCE_MIN)
        self.assertGreater(sg.iou(sg.placed(a, entry), sg.placed(b, entry)), IOU_MAX)

    def test_neighbouring_hues_are_too_close(self):
        self.assertLess(sg.hue_gap(13, 4), HUE_GAP_MIN)  # two reds


class StallReadability(unittest.TestCase):
    def test_every_view_shows_a_readable_sign(self):
        for asset in STALL_IDS:
            for d, (pixels, _, slot) in views(asset).items():
                glyph, field, contrast, zoom1 = sg.readability(pixels, slot)
                with self.subTest(asset=asset, dir=d):
                    self.assertGreaterEqual(glyph, GLYPH_MIN_PX)
                    self.assertGreaterEqual(field, FIELD_MIN_PX)
                    self.assertGreaterEqual(contrast, CONTRAST_MIN)
                    self.assertGreaterEqual(zoom1, GLYPH_MIN_PX_ZOOM1)


class StallDistinctness(unittest.TestCase):
    def test_every_pair_differs_in_colour_and_shape_in_every_view(self):
        all_views = {asset: views(asset) for asset in STALL_IDS}
        for a, b in itertools.combinations(STALL_IDS, 2):
            for d in range(4):
                pa, ea, _ = all_views[a][d]
                pb, eb, _ = all_views[b][d]
                ra, rb = sg.identity_ramp(pa), sg.identity_ramp(pb)
                with self.subTest(pair=(a, b), dir=d):
                    self.assertNotEqual(ra, rb)
                    self.assertGreaterEqual(sg.hue_gap(ra, rb), HUE_GAP_MIN)
                    self.assertGreaterEqual(sg.ramp_distance(pa, pb), RAMP_DISTANCE_MIN)
                    self.assertLessEqual(sg.iou(sg.placed(pa, ea), sg.placed(pb, eb)), IOU_MAX)

    def test_first_aid_is_never_a_red_cross(self):
        object_dir, obj, _ = committed("stall_first_aid")
        for entry in obj["images"]:
            pixels = sg.load_image(object_dir, entry)
            red = sum(1 for rgb in pixels.values() if sg.ramp_of(rgb) in RED_RAMPS)
            self.assertEqual(red, 0, entry["path"])


if __name__ == "__main__":
    unittest.main()
