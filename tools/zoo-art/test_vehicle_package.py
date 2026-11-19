"""M22b step 13: the `vehicle` pipeline kind (python3 -I -m unittest discover -s tools/zoo-art -p 'test_vehicle_package.py').

The paint code decides the order (RideObject.cpp:295-329, CarEntry.cpp getSpriteOffset):
  0..2          preview slots;
  per car, in car order, the sprite groups slopeFlat, slopes12, slopes25, each rank-major then yaw-minor:
    slopeFlat   32 images, yaw 0..31
    slopes12    rank 0 (up) x 4 rotations (yaw 0, 8, 16, 24), then rank 1 (down) x 4
    slopes25    rank 0 (up) x 32 yaws, then rank 1 (down) x 32
  = 104 images a car. The rear cab reuses the front cab's renders: its frame at (group, rank, yaw) is the front's at
  (group, 1 - rank, yaw + 16) (D-3209), so no extra renders.
A stub render directory stands in for Blender: each render is one pixel whose position names its slot.
"""
import json
import math
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402
from test_stall_package import block, palette_colours  # noqa: E402

RENDER = 64
ANCHOR = RENDER // 2
CAR_ROW_STRIDE = 20  # a car's renders sit this many rows below the previous car's


def pitch_path(rise_per_run, pitch, count=4):
    """A straight path along +x climbing `rise_per_run` per unit, every point at engine pitch value `pitch`."""
    return [[8 * i, 0, int(round(8 * i * rise_per_run)), 0, pitch] for i in range(count)]


class SlotOrder(unittest.TestCase):
    def test_a_car_has_104_images(self):
        self.assertEqual(len(vk.car_slots()), 32 + 8 + 64)

    def test_groups_run_flat_then_slopes12_then_slopes25_rank_major(self):
        slots = vk.car_slots()
        self.assertEqual(slots[:32], [vk.Slot("slopeFlat", 0, y) for y in range(32)])
        self.assertEqual(slots[32:40], [vk.Slot("slopes12", r, y) for r in (0, 1) for y in (0, 8, 16, 24)])
        self.assertEqual(slots[40:], [vk.Slot("slopes25", r, y) for r in (0, 1) for y in range(32)])

    def test_sprite_groups_json_matches_the_slot_table(self):
        self.assertEqual(vk.SPRITE_GROUPS, {"slopeFlat": 32, "slopes12": 4, "slopes25": 32})

    def test_the_engine_index_of_a_slot_is_its_position(self):
        # CarEntry::getSpriteOffset: (yaw >> offset) + rotations * rank, groups in SpriteGroupType order
        base = {"slopeFlat": 0, "slopes12": 32, "slopes25": 40}
        shift = {"slopeFlat": 0, "slopes12": 3, "slopes25": 0}
        rotations = {"slopeFlat": 32, "slopes12": 4, "slopes25": 32}
        for position, slot in enumerate(vk.car_slots()):
            index = base[slot.group] + (slot.yaw >> shift[slot.group]) + rotations[slot.group] * slot.rank
            self.assertEqual(index, position, slot)


class RearCab(unittest.TestCase):
    def test_flat_frames_turn_half_a_revolution(self):
        self.assertEqual(vk.rear_slot(vk.Slot("slopeFlat", 0, 3)), vk.Slot("slopeFlat", 0, 19))
        self.assertEqual(vk.rear_slot(vk.Slot("slopeFlat", 0, 20)), vk.Slot("slopeFlat", 0, 4))

    def test_up_and_down_swap_with_the_half_turn(self):
        self.assertEqual(vk.rear_slot(vk.Slot("slopes25", 0, 3)), vk.Slot("slopes25", 1, 19))
        self.assertEqual(vk.rear_slot(vk.Slot("slopes12", 1, 8)), vk.Slot("slopes12", 0, 24))

    def test_the_mapping_is_a_permutation_of_the_car_and_its_own_inverse(self):
        slots = vk.car_slots()
        mapped = [vk.rear_slot(s) for s in slots]
        self.assertEqual(sorted(mapped), sorted(slots))
        self.assertEqual([vk.rear_slot(s) for s in mapped], slots)


class PitchFromPaths(unittest.TestCase):
    def test_the_measured_slope_is_used_not_the_nominal_25_degrees(self):
        paths = {"up25/0": pitch_path(0.5, vk.PITCH_UP25), "flatToUp25/0": pitch_path(0.25, vk.PITCH_UP12)}
        self.assertAlmostEqual(vk.measure_pitch_deg(paths, vk.PITCH_UP25), math.degrees(math.atan(0.5)), places=3)
        self.assertAlmostEqual(vk.measure_pitch_deg(paths, vk.PITCH_UP12), math.degrees(math.atan(0.25)), places=3)
        self.assertNotAlmostEqual(vk.measure_pitch_deg(paths, vk.PITCH_UP25), 25.0, places=1)

    def test_points_of_other_pitches_do_not_count(self):
        paths = {"a": pitch_path(0.5, vk.PITCH_UP25), "b": [[0, 0, 0, 0, 0], [8, 0, 0, 0, 0]]}
        self.assertAlmostEqual(vk.measure_pitch_deg(paths, vk.PITCH_UP25), math.degrees(math.atan(0.5)), places=3)

    def test_a_pitch_with_no_points_is_refused(self):
        with self.assertRaises(ValueError):
            vk.measure_pitch_deg({"a": pitch_path(0.5, vk.PITCH_UP25)}, vk.PITCH_UP12)

    def test_poses_carry_the_measured_pitch_and_mirror_it_for_down(self):
        paths = {"a": pitch_path(0.5, vk.PITCH_UP25), "b": pitch_path(0.25, vk.PITCH_UP12)}
        up25, up12 = math.degrees(math.atan(0.5)), math.degrees(math.atan(0.25))
        poses = {(p.slot.group, p.slot.rank): p.pitch_deg for p in vk.render_poses(paths, yaw0_deg=0.0, yaw_sign=1)}
        self.assertEqual(poses[("slopeFlat", 0)], 0.0)
        self.assertAlmostEqual(poses[("slopes25", 0)], up25, places=3)
        self.assertAlmostEqual(poses[("slopes25", 1)], -up25, places=3)
        self.assertAlmostEqual(poses[("slopes12", 0)], up12, places=3)
        self.assertAlmostEqual(poses[("slopes12", 1)], -up12, places=3)


class YawFrame(unittest.TestCase):
    def straight_paths(self, yaw0, sign):
        """Flat straight runs whose motion heading follows heading = yaw0 + sign * 11.25 * yaw."""
        paths = {}
        for yaw in (0, 8, 16, 24):
            heading = math.radians(yaw0 + sign * 11.25 * yaw)
            paths[f"flat/{yaw}"] = [[round(100 * i * math.cos(heading)), round(100 * i * math.sin(heading)), 0, yaw, 0]
                                    for i in range(1, 5)]
        return paths

    def test_the_heading_of_yaw_zero_and_the_turning_sense_are_measured_from_the_paths(self):
        for yaw0, sign in ((0.0, 1), (90.0, -1), (180.0, 1)):
            got_yaw0, got_sign = vk.measure_yaw_frame(self.straight_paths(yaw0, sign))
            self.assertEqual(got_sign, sign)
            self.assertAlmostEqual((got_yaw0 - yaw0 + 180) % 360 - 180, 0.0, delta=1.0)

    def test_short_runs_inside_a_curve_do_not_count(self):
        # a quarter turn's per-yaw runs are a few units long, so their end-to-end heading is off by integer rounding
        paths = self.straight_paths(180.0, -1)
        paths["turn/0"] = [[27, 16, 0, 31, 0], [19, 14, 0, 31, 0], [13, 12, 0, 30, 0], [9, 10, 0, 30, 0]]  # 4 degrees off
        got_yaw0, got_sign = vk.measure_yaw_frame(paths)
        self.assertEqual(got_sign, -1)
        self.assertAlmostEqual((got_yaw0 - 180.0 + 180) % 360 - 180, 0.0, delta=1.0)

    def test_the_committed_monorail_truth_fixes_the_frame(self):
        truth = os.path.join(HERE, "..", "..", "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")
        with open(truth) as fh:
            paths = json.load(fh)["paths"]
        yaw0, sign = vk.measure_yaw_frame(paths)
        # flat/0 runs from x 31 to x 0 at yaw 0 (heading 180 degrees); flat/1 from y 0 to y 31 at yaw 8 (90 degrees)
        self.assertEqual(sign, -1)
        self.assertAlmostEqual((yaw0 - 180.0 + 180) % 360 - 180, 0.0, delta=0.5)

    def test_paths_that_do_not_fix_the_frame_are_refused(self):
        with self.assertRaises(ValueError):
            vk.measure_yaw_frame({"flat/0": self.straight_paths(0.0, 1)["flat/0"]})

    def test_each_pose_heading_is_its_yaw_times_11_25_degrees_from_the_frame(self):
        paths = {"a": pitch_path(0.5, vk.PITCH_UP25), "b": pitch_path(0.25, vk.PITCH_UP12)}
        for pose in vk.render_poses(paths, yaw0_deg=30.0, yaw_sign=-1):
            self.assertAlmostEqual(pose.heading_deg, 30.0 - 11.25 * pose.slot.yaw)


def stub_render(out):
    """A manifest and PNGs as render_sprites.py writes them for a vehicle with the cars front, middle and a rear cab
    that reuses the front's frames. Each render is one pixel at (8 + slot % 48, 8 + slot // 48 + car * 20)."""
    colour = palette_colours(1)[0]
    images = []
    for car, render in enumerate(("front", "middle")):
        for index, slot in enumerate(vk.car_slots()):
            name = f"{render}_{slot.group}_r{slot.rank}_y{slot.yaw:02d}.png"
            col, row = 8 + index % 48, 8 + index // 48 + car * CAR_ROW_STRIDE
            block(os.path.join(out, name), colour, RENDER, (col, row, col + 1, row + 1))
            images.append({"file": name, "anim": render, "group": slot.group, "rank": slot.rank, "yaw": slot.yaw,
                           "frame": index, "dir": 0})
    block(os.path.join(out, "preview_f00_d1.png"), colour, RENDER, (10, 10, 50, 50))
    images.append({"file": "preview_f00_d1.png", "anim": "preview", "frame": 0, "dir": 1, "preview": True})
    manifest = {"asset": "stub_car", "kind": "vehicle", "renderSize": [RENDER, RENDER], "anchorPx": [ANCHOR, ANCHOR],
                "footprintTiles": [1, 1], "images": images, "markers": [],
                "cars": [{"render": "front"}, {"render": "middle"}, {"render": "front", "reversed": True}]}
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh)
    return manifest



class VehiclePackage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.mkdtemp(prefix="zoo-vehicle-")
        render, cls.out = os.path.join(tmp, "render"), os.path.join(tmp, "out")
        os.makedirs(render)
        cls.manifest = stub_render(render)
        template = os.path.join(tmp, "stub.object.json")
        with open(template, "w") as fh:
            json.dump({"id": "zoo.ride.stub_car", "objectType": "ride",
                       "properties": {"type": "monorail",
                                      "cars": [{"frames": {"flat": True}}, {"frames": {"flat": True}},
                                               {"frames": {"flat": True}}]},
                       "images": []}, fh)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "package_parkobj.py"), render, "--object", template,
                        "--out", cls.out], check=True, capture_output=True)
        with open(os.path.join(cls.out, "object.json")) as fh:
            cls.obj = json.load(fh)

    def origin(self, image_index):
        """The render position (col, row) of the one pixel an image holds, from its packaged offsets."""
        entry = self.obj["images"][image_index]
        w, h, rows = zc.read_png(os.path.join(self.out, entry["path"]))
        self.assertEqual((w, h), (1, 1))
        return entry["x"] + ANCHOR, entry["y"] + ANCHOR

    def position(self, slot, car):
        index = vk.car_slots().index(slot)
        return 8 + index % 48, 8 + index // 48 + car * CAR_ROW_STRIDE

    def test_three_previews_then_104_images_a_car(self):
        self.assertEqual(len(self.obj["images"]), 3 + 3 * 104)
        for slot in range(3):
            entry = self.obj["images"][slot]
            self.assertEqual((entry["x"], entry["y"], entry.get("format")), (0, 0, "raw"))

    def test_front_and_middle_cars_hold_their_own_renders_in_slot_order(self):
        for car, first in ((0, 3), (1, 3 + 104)):
            for position, slot in enumerate(vk.car_slots()):
                self.assertEqual(self.origin(first + position), self.position(slot, car), f"car {car} {slot}")

    def test_the_rear_cab_reuses_the_front_frames_turned_half_a_revolution_with_up_and_down_swapped(self):
        first = 3 + 2 * 104
        for position, slot in enumerate(vk.car_slots()):
            self.assertEqual(self.origin(first + position), self.position(vk.rear_slot(slot), 0), str(slot))

    def test_the_rear_cab_adds_no_pngs(self):
        names = [f for f in os.listdir(os.path.join(self.out, "images"))]
        self.assertEqual(len([n for n in names if "front" in n]), 104)
        self.assertEqual(len([n for n in names if "rear" in n]), 0)

    def test_every_car_declares_sprite_groups_and_drops_the_legacy_frames(self):
        cars = self.obj["properties"]["cars"]
        self.assertEqual(len(cars), 3)
        for car in cars:
            self.assertEqual(car["spriteGroups"], {"slopeFlat": 32, "slopes12": 4, "slopes25": 32})
            self.assertNotIn("frames", car)

    def test_a_template_with_the_wrong_number_of_cars_is_refused(self):
        tmp = tempfile.mkdtemp(prefix="zoo-vehicle-bad-")
        render = os.path.join(tmp, "render")
        os.makedirs(render)
        stub_render(render)
        template = os.path.join(tmp, "bad.object.json")
        with open(template, "w") as fh:
            json.dump({"id": "x", "properties": {"cars": [{}]}, "images": []}, fh)
        result = subprocess.run([sys.executable, "-I", os.path.join(HERE, "package_parkobj.py"), render,
                                 "--object", template, "--out", os.path.join(tmp, "out")], capture_output=True)
        self.assertNotEqual(result.returncode, 0)


class DirectionCounts(unittest.TestCase):
    def test_existing_kinds_keep_four_directions_and_a_vehicle_has_32_yaws(self):
        for kind in ("animal", "peep", "scenery", "wall", "stall", "flatride"):
            self.assertEqual(zc.direction_count(kind), 4, kind)
        self.assertEqual(zc.direction_count("vehicle"), 32)


if __name__ == "__main__":
    unittest.main()
