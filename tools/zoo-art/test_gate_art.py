"""M13 step 6: the pen gate's door swing needs real swing frames (python3 -I -m unittest discover -s tools/zoo-art -p 'test_gate_art.py').

Paint.Wall.cpp's door table picks image offsets 0/2 (shut) and 4k / 4k+2 for k = 1..8 (the four swing steps to either
side) for x-edge / y-edge doors. If the art pipeline ever emitted the shut pose for every offset, the door would
"open" without moving: this checks every pose of each edge is a different picture.
"""
import hashlib
import json
import os
import unittest

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OBJECT = os.path.join(ROOT, "data", "zoo", "objects", "zoo.wall.fence_gate")
DOOR_IMAGES = 36
POSES_PER_EDGE = 9  # shut + four swing steps to side A + four to side B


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


if __name__ == "__main__":
    unittest.main()
