"""M23b encounter kiosk guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_kiosk_guards.py').

Measured on the committed object PNGs, in the four screen directions (every rotation, both faces; kiosk_guards.py
says why four is all of them), at zoom 0:
  readability   the sign's glyph is at least GLYPH_MIN_PX and stands out from its field by CONTRAST_MIN of luma
                (D-3010's stall thresholds), and enough glyph survives the zoom-1 point sampling;
  distinctness  the kiosk's identity ramp is HUE_GAP_MIN or more from every stall's identity and from the fence's and
                the gate's default colours, and its silhouette, placed on the tile as the engine places it, overlaps
                each fence, the gate and each stall by at most IOU_MAX;
  shape         the booth stands taller than the steel fence (parts and pixels), and nothing leaves the fence's plane:
                every part stays within the first 2 units of the edge, and no image is wider than the fence's image
                for the same direction (an overhang along or across the edge widens it).
The synthetic cases show each guard failing on the art it exists to stop. These ran red on the M23a placeholder (a
tinted steel fence): no sign truth, IoU 1.0 against the steel fence, no taller than it (D-3349).
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kiosk_guards as kg  # noqa: E402
import stall_guards as sg  # noqa: E402
import test_stall_guards as tsg  # noqa: E402
sys.path.insert(0, os.path.join(HERE, "models"))
import kiosk_parts as kp  # noqa: E402

# Thresholds (D-3349): the stall readability numbers (D-3010) and the spec's distinctness numbers (hue 18 degrees,
# IoU 0.90). Calibrated on the first committed kiosk art (2026-11-19); the measured values are in D-3350.
GLYPH_MIN_PX = tsg.GLYPH_MIN_PX
FIELD_MIN_PX = tsg.FIELD_MIN_PX
CONTRAST_MIN = tsg.CONTRAST_MIN
GLYPH_MIN_PX_ZOOM1 = tsg.GLYPH_MIN_PX_ZOOM1
HUE_GAP_MIN = 18.0
IOU_MAX = 0.90


def kiosk_views():
    return kg.wall_views(kg.KIOSK_ID)


def stall_views(asset):
    """{d: placed silhouette} of a stall's body views (drawn at the tile's corner)."""
    return {d: sg.placed(pixels, entry) for d, (pixels, entry, _) in tsg.views(asset).items()}


def fence_views(object_id):
    return {d: kg.on_tile(pixels, entry, d) for d, (pixels, entry, _) in kg.wall_views(object_id).items()}


def overhangs(parts):
    """Names of parts outside the edge's plane (c 0..2) or beyond the edge's length (u 0..32)."""
    out = []
    for p in parts:
        u0, u1, c0, c1, _, _ = kp.extent(p)
        if c0 < 0.0 or c1 > kp.PLANE_DEPTH or u0 < 0.0 or u1 > kp.EDGE:
            out.append(p["name"])
    return out


class GuardsCatchBadArt(unittest.TestCase):
    """Red cases: each guard on synthetic art it must refuse."""

    def square(self, colour, x0=0, y0=0, w=10, h=10):
        return {(x, y): colour for x in range(x0, x0 + w) for y in range(y0, y0 + h)}

    def test_a_kiosk_shaped_like_the_fence_overlaps_it(self):
        fence = self.square(tsg.ramp_colour(0), w=34, h=40)
        kiosk = self.square(tsg.ramp_colour(1), w=34, h=42)
        entry = {"x": -31, "y": -19}
        self.assertGreater(sg.iou(kg.on_tile(fence, entry, 0), kg.on_tile(kiosk, entry, 0)), IOU_MAX)

    def test_a_kiosk_in_a_stall_colour_is_not_distinct(self):
        self.assertLess(sg.hue_gap(sg.identity_ramp(self.square(tsg.ramp_colour(14))), 14), HUE_GAP_MIN)

    def test_a_kiosk_in_the_gate_brown_is_not_distinct(self):
        self.assertLess(sg.hue_gap(8, 2), HUE_GAP_MIN)  # salmon next to the gate's brown

    def test_a_kiosk_no_taller_than_the_fence_fails(self):
        parts = [kp.box("panel", (0, 32), (0, 2), (0, kp.FENCE_HEIGHT), "mustard")]
        self.assertLessEqual(max(kp.extent(p)[5] for p in parts), kp.FENCE_HEIGHT)

    def test_an_awning_off_the_plane_is_an_overhang(self):
        parts = [kp.box("awning", (2, 30), (0, 6), (30, 32), "mustard"),
                 kp.box("sign_wide", (-2, 34), (0, 1), (30, 32), "mustard")]
        self.assertEqual(overhangs(parts), ["awning", "sign_wide"])

    def test_a_wider_image_than_the_fence_is_an_overhang(self):
        fence = self.square(tsg.ramp_colour(0), w=34, h=40)
        awning = self.square(tsg.ramp_colour(1), w=40, h=40)
        self.assertGreater(kg.bounds(awning)[2] - kg.bounds(awning)[0], kg.bounds(fence)[2] - kg.bounds(fence)[0])

    def test_a_missing_glyph_is_unreadable(self):
        pixels = self.square(tsg.ramp_colour(7))
        truth = {"glyph": [], "field": sg.runs(list(pixels))}
        glyph, _, contrast, _ = sg.readability(pixels, truth)
        self.assertLess(glyph, GLYPH_MIN_PX)
        self.assertLess(contrast, CONTRAST_MIN)


class KioskReadability(unittest.TestCase):
    def test_every_direction_shows_a_readable_sign(self):
        truth = kg.load_truth()
        for d, (pixels, _, index) in kiosk_views().items():
            glyph, field, contrast, zoom1 = sg.readability(pixels, truth["slots"][str(index)])
            with self.subTest(dir=d, image=index):
                self.assertGreaterEqual(glyph, GLYPH_MIN_PX)
                self.assertGreaterEqual(field, FIELD_MIN_PX)
                self.assertGreaterEqual(contrast, CONTRAST_MIN)
                self.assertGreaterEqual(zoom1, GLYPH_MIN_PX_ZOOM1)


class KioskDistinctness(unittest.TestCase):
    def test_it_differs_from_every_stall_in_colour_and_shape(self):
        views = kiosk_views()
        for asset in tsg.STALL_IDS:
            stall_pixels = tsg.views(asset)
            placed = stall_views(asset)
            for d, (pixels, entry, _) in views.items():
                ours, theirs = sg.identity_ramp(pixels), sg.identity_ramp(stall_pixels[d][0])
                with self.subTest(stall=asset, dir=d):
                    self.assertIsNotNone(ours)
                    self.assertGreaterEqual(sg.hue_gap(ours, theirs), HUE_GAP_MIN)
                    self.assertLessEqual(sg.iou(kg.on_tile(pixels, entry, d), placed[d]), IOU_MAX)

    def test_it_differs_from_the_fence_and_the_gate(self):
        views = kiosk_views()
        others = {"zoo.wall.fence_steel": fence_views("zoo.wall.fence_steel"),
                  "zoo.wall.fence_gate": kg.door_views("zoo.wall.fence_gate")}
        for object_id, placed in others.items():
            ramp = kg.fence_ramp(object_id)
            for d, (pixels, entry, _) in views.items():
                ours = sg.identity_ramp(pixels)
                with self.subTest(other=object_id, dir=d):
                    self.assertIsNotNone(ours)
                    if ramp is not None:
                        self.assertGreaterEqual(sg.hue_gap(ours, ramp), HUE_GAP_MIN)
                    self.assertLessEqual(sg.iou(kg.on_tile(pixels, entry, d), placed[d]), IOU_MAX)


class KioskShape(unittest.TestCase):
    def test_the_parts_stand_above_the_fence_inside_its_plane(self):
        self.assertGreater(kp.height(), kp.FENCE_HEIGHT)
        self.assertEqual(overhangs(kp.kiosk()), [])

    def test_every_image_is_taller_than_the_fence_and_no_wider(self):
        fence = kg.wall_views("zoo.wall.fence_steel")
        for d, (pixels, _, _) in kiosk_views().items():
            x0, y0, x1, y1 = kg.bounds(pixels)
            fx0, fy0, fx1, fy1 = kg.bounds(fence[d][0])
            with self.subTest(dir=d):
                self.assertGreater(y1 - y0, fy1 - fy0)
                self.assertLessEqual(x1 - x0, fx1 - fx0)

    def test_it_is_single_sided_so_both_faces_are_the_checked_images(self):
        _, obj = sg.load_object(kg.KIOSK_ID)
        self.assertFalse(obj["properties"].get("isDoubleSided", False))


if __name__ == "__main__":
    unittest.main()
