"""M13 step 6: the pen gate's door swing needs real swing frames (python3 -I -m unittest discover -s tools/zoo-art -p 'test_gate_art.py').

Paint.Wall.cpp's door table picks image offsets 0/2 (shut) and 4k / 4k+2 for k = 1..8 (the four swing steps to either
side) for x-edge / y-edge doors. If the art pipeline ever emitted the shut pose for every offset, the door would
"open" without moving: this checks every pose of each edge is a different picture.
"""
import hashlib
import json
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from zoo_common import ALPHA_OPAQUE_MIN, read_png  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OBJECT = os.path.join(ROOT, "data", "zoo", "objects", "zoo.wall.fence_gate")
DOOR_IMAGES = 36
POSES_PER_EDGE = 9  # shut + four swing steps to side A + four to side B
# M14 (D-2418): every swing step shows a real leaf, at least this share of the shut image's pixels. At 45 degrees the
# leaf of one side was seen edge-on in two camera rotations: 141 px against 363 shut (0.39).
MIN_SWING_SHARE = 0.6
# The poses staged by the m14 capture, as door table steps k: shut, half (level 2) and open (level 4); per side.
POSE_STEPS = {"A": (0, 2, 4), "B": (0, 6, 8)}
MIN_SILHOUETTE_CHANGE = 0.35  # as gate_check.py
MIN_CHANGED_PIXELS = 150


def leaf_mask(offset):
    """Opaque pixels of the posts + leaf image at `offset`, placed by its x/y offsets (one shared origin)."""
    with open(os.path.join(OBJECT, "object.json"), encoding="utf-8") as handle:
        image = json.load(handle)["images"][offset]
    width, height, rows = read_png(os.path.join(OBJECT, image["path"]))
    return {(image["x"] + x, image["y"] + y) for y, row in enumerate(rows) for x in range(width)
            if row[x * 4 + 3] >= ALPHA_OPAQUE_MIN}


def leaf_hashes():
    with open(os.path.join(OBJECT, "object.json"), encoding="utf-8") as handle:
        images = json.load(handle)["images"]
    assert len(images) == DOOR_IMAGES, len(images)
    digests = []
    for image in images:
        with open(os.path.join(OBJECT, image["path"]), "rb") as handle:
            digests.append(hashlib.sha256(handle.read()).hexdigest())
    return digests


class GateArtTests(unittest.TestCase):
    def test_every_swing_pose_of_an_edge_is_a_different_leaf(self):
        digests = leaf_hashes()
        for first in (0, 2):  # x-edge doors start at offset 0, y-edge doors at 2
            leaves = [digests[first + 4 * k] for k in range(POSES_PER_EDGE)]
            self.assertEqual(len(set(leaves)), POSES_PER_EDGE, "edge starting at offset %d repeats a pose" % first)

    def test_swing_to_side_a_and_side_b_mirror_not_repeat(self):
        digests = leaf_hashes()
        for first in (0, 2):
            side_a = {digests[first + 4 * k] for k in range(1, 5)}
            side_b = {digests[first + 4 * k] for k in range(5, 9)}
            self.assertFalse(side_a & side_b)


class GatePoseTests(unittest.TestCase):
    def test_every_swing_step_shows_the_leaf(self):
        for first in (0, 2):
            shut = len(leaf_mask(first))
            for k in range(1, POSES_PER_EDGE):
                with self.subTest(offset=first + 4 * k):
                    self.assertGreaterEqual(len(leaf_mask(first + 4 * k)), MIN_SWING_SHARE * shut)

    def test_shut_half_and_open_are_different_shapes(self):
        for first in (0, 2):
            for side, steps in POSE_STEPS.items():
                masks = [leaf_mask(first + 4 * k) for k in steps]
                for i in range(3):
                    for j in range(i + 1, 3):
                        a, b = masks[i], masks[j]
                        change = 1 - len(a & b) / len(a | b)
                        with self.subTest(edge=first, side=side, poses=(steps[i], steps[j]), change=change):
                            self.assertGreaterEqual(change, MIN_SILHOUETTE_CHANGE)
                            self.assertGreaterEqual(len(a ^ b), MIN_CHANGED_PIXELS)


if __name__ == "__main__":
    unittest.main()
