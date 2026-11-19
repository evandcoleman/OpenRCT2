"""M22b step 14: the monorail car guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_vehicle_guards.py').

Each guard fails on the fault it exists for, on images painted from the car's own parts: a car drawn 2 px low or
pitched the wrong way (bogies off the rail plane), a frame drawn at its neighbour's heading or 3 degrees off, and a rear
cab mapped without the half turn or without swapping up and down. The committed monorail passes every guard.
"""
import json
import math
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_guards as vg  # noqa: E402
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402
from models import monorail_car_parts as mcp  # noqa: E402


def ramp_colour(ramp, shade=6):
    return zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * ramp + shade]


def paint(parts, heading_deg, pitch_deg, dy=0):
    """{(sx, sy): rgb} anchor-relative: every part rasterised and painted in order, the bogies last (so all of each
    bogie shows), bogies in the bogie ramp and everything else in ramp 2."""
    out = {}
    ordered = sorted(parts, key=lambda part: part[1] == "bogie")
    for part in ordered:
        colour = ramp_colour(mcp.BOGIE_RAMP if part[1] == "bogie" else 2)
        for y, bits in vg.raster([part], heading_deg, pitch_deg).items():
            for x in vg.columns(bits):
                out[(x, y + dy)] = colour
    return out


class Poses:
    @classmethod
    def setUpClass(cls):
        with open(vg.TRUTH) as fh:
            cls.paths = json.load(fh)["paths"]
        cls.poses = {p.slot: p for p in vk.render_poses(cls.paths, *vk.measure_yaw_frame(cls.paths))}
        cls.front = mcp.car_parts("front")

    def pose(self, group, rank, yaw):
        return self.poses[vk.Slot(group, rank, yaw)]


class ContactGuard(Poses, unittest.TestCase):
    def test_the_running_faces_are_the_rail_plane_and_nothing_hangs_below_it(self):
        for car in mcp.CARS:
            parts = mcp.car_parts(car)
            bogie_floor = {min(v[2] for v in verts) for _n, colour, verts in parts if colour == "bogie"}
            self.assertEqual(bogie_floor, {-zc.RAIL_TOP_BELOW_PATH}, car)
            self.assertEqual(min(v[2] for _n, _c, verts in parts for v in verts), -zc.RAIL_TOP_BELOW_PATH, car)

    def test_a_car_painted_at_its_pose_passes(self):
        for group, rank, yaw in (("slopeFlat", 0, 0), ("slopeFlat", 0, 5), ("slopes25", 0, 13), ("slopes12", 1, 24)):
            pose = self.pose(group, rank, yaw)
            pixels = paint(self.front, pose.heading_deg, pose.pitch_deg)
            self.assertEqual(vg.contact_problems(pixels, self.front, pose.heading_deg, pose.pitch_deg, "ok"), [])

    def test_a_car_drawn_2_px_low_fails(self):
        pose = self.pose("slopeFlat", 0, 3)
        pixels = paint(self.front, pose.heading_deg, pose.pitch_deg, dy=2)
        self.assertTrue(vg.contact_problems(pixels, self.front, pose.heading_deg, pose.pitch_deg, "low"))

    def test_a_climbing_car_drawn_nose_down_fails(self):
        failures = 0
        for yaw in range(0, 32, 4):
            pose = self.pose("slopes25", 0, yaw)
            pixels = paint(self.front, pose.heading_deg, -pose.pitch_deg)
            failures += bool(vg.contact_problems(pixels, self.front, pose.heading_deg, pose.pitch_deg, "down"))
        self.assertEqual(failures, 8)


class HeadingGuard(Poses, unittest.TestCase):
    def test_the_heading_is_measured_from_the_pixels(self):
        pose = self.pose("slopeFlat", 0, 7)
        for off in (0.0, 1.0, -1.5):
            pixels = paint(self.front, pose.heading_deg + off, 0.0)
            measured, _mismatch = vg.measure_heading(pixels, self.front, pose.heading_deg, 0.0)
            self.assertAlmostEqual((measured - pose.heading_deg - off + 180) % 360 - 180, 0.0, delta=1.0)

    def test_a_frame_within_the_tolerance_passes(self):
        pose = self.pose("slopes25", 1, 20)
        pixels = paint(self.front, pose.heading_deg + 1.0, pose.pitch_deg)
        self.assertEqual(vg.heading_problems(pixels, self.front, pose.heading_deg, pose.pitch_deg, "ok"), [])

    def test_a_frame_3_degrees_off_fails(self):
        pose = self.pose("slopeFlat", 0, 11)
        pixels = paint(self.front, pose.heading_deg + 3.0, 0.0)
        self.assertTrue(vg.heading_problems(pixels, self.front, pose.heading_deg, 0.0, "off"))

    def test_a_neighbouring_frame_fails(self):
        here, next_ = self.pose("slopeFlat", 0, 9), self.pose("slopeFlat", 0, 10)
        pixels = paint(self.front, next_.heading_deg, 0.0)
        self.assertTrue(vg.heading_problems(pixels, self.front, here.heading_deg, 0.0, "neighbour"))

    def test_a_cab_turned_half_a_revolution_fails(self):
        pose = self.pose("slopeFlat", 0, 2)
        pixels = paint(self.front, pose.heading_deg + 180.0, 0.0)
        self.assertTrue(vg.heading_problems(pixels, self.front, pose.heading_deg, 0.0, "flipped"))


class RearCab(Poses, unittest.TestCase):
    """The rear cab's image at a slot is the front cab's at rear_slot (D-3209); checked against the reversed cab posed
    at the slot's own motion heading and pitch, so the mapping is verified on pixels."""

    def rear_problems(self, source):
        rear = vg.reversed_parts(self.front)
        out = []
        for slot in (vk.Slot("slopes25", 0, 6), vk.Slot("slopes12", 1, 8), vk.Slot("slopeFlat", 0, 27)):
            shown = self.poses[source(slot)]
            pixels = paint(self.front, shown.heading_deg, shown.pitch_deg)
            motion = self.poses[slot]
            out += vg.contact_problems(pixels, rear, motion.heading_deg, motion.pitch_deg, str(slot))
            out += vg.heading_problems(pixels, rear, motion.heading_deg, motion.pitch_deg, str(slot))
        return out

    def test_the_mapped_front_frames_pass(self):
        self.assertEqual(self.rear_problems(vk.rear_slot), [])

    def test_without_the_half_turn_it_fails(self):
        self.assertTrue(self.rear_problems(lambda s: s))

    def test_without_swapping_up_and_down_it_fails(self):
        def turn_only(slot):
            return vk.Slot(slot.group, slot.rank, (slot.yaw + 16) % 32)
        self.assertTrue(self.rear_problems(turn_only))


class Spec(unittest.TestCase):
    def test_the_sprite_spec_quantises_to_the_parts_ramps_and_lists_mono1s_cars(self):
        with open(vg.SPEC) as fh:
            spec = json.load(fh)
        self.assertEqual(tuple(spec["rampAllowlist"]), mcp.RAMP_ALLOWLIST)
        # rct2.ride.mono1's order: the default (middle) car, then the head car (index 1) and the tail car (index 2)
        self.assertEqual(spec["cars"], [{"render": "middle"}, {"render": "front"}, {"render": "front", "reversed": True}])


@unittest.skipUnless(os.path.exists(os.path.join(vg.OBJECT_DIR, "object.json")), "zoo.ride.monorail not packaged")
class CommittedMonorail(unittest.TestCase):
    def test_the_committed_monorail_passes(self):
        self.assertEqual(vg.problems(), [])


if __name__ == "__main__":
    unittest.main()
