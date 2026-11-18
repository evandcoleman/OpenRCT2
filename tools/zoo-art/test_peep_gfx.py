"""Guards for the open staff frames (M15 step 6b, D-2514).

The core staff tabs stay in zoo parks (D-2115), so the mechanic and security guard animation images load and can be
drawn. Ground truth is each object's image list (rct2.peep_animations.<staff>, from the OpenRCT2 objects package):
one block per animation, image = block start + direction + 4 * frame, except the hanging block, which the paint
code draws without a direction (Paint.Peep.cpp).
"""
import json
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
from test_base_gfx import ROOT  # noqa: E402

# staff -> [(animation, first, last)], copied from the object image lists
STAFF = {
    "mechanic": [("walking", 11441, 11464), ("watchRide", 11465, 11468), ("hanging", 11469, 11480),
                 ("drowning", 11481, 11512), ("staffAnswerCall", 11513, 11596), ("staffCheckBoard", 11597, 11668),
                 ("staffFix2", 11669, 11800), ("staffFixGround", 11801, 11880)],
    "security": [("walking", 11881, 11904), ("watchRide", 11905, 11908), ("hanging", 11909, 11920),
                 ("drowning", 11921, 11948), ("walking", 11949, 11972)],
}
OBJECTS = os.path.join(ROOT, "build-app", "object", "rct2", "peep_animations")


class StaffTests(unittest.TestCase):
    def test_table_matches_the_object_image_lists_when_the_objects_are_present(self):
        for staff, blocks in STAFF.items():
            path = os.path.join(OBJECTS, "rct2.peep_animations.%s.json" % staff)
            if not os.path.exists(path):
                self.skipTest("objects package not extracted")
            with open(path, encoding="utf-8") as handle:
                images = json.load(handle)["images"][1:]
            want = ["$G1[%d..%d]" % (first, last) for _, first, last in blocks]
            self.assertEqual([entry.split()[0] for entry in images], want, staff)

    def test_every_staff_image_is_a_staff_frame_facing_its_direction(self):
        gfx = g1_open.default_set()
        for staff, blocks in STAFF.items():
            for animation, first, last in blocks:
                for index in range(first, last + 1):
                    label = "%s %s %d" % (staff, animation, index)
                    self.assertTrue(gfx.has_g1(index), label + " not covered")
                    name = gfx.g1_name(index)
                    self.assertIsNotNone(name, label + " blank")
                    self.assertTrue(name.startswith("staff."), label + " is " + name)
                    self.assertTrue(gfx.g1_pixels(index), label + " has no pixels")
                    if animation == "hanging":
                        continue
                    self.assertEqual(int(name.rsplit(".", 1)[1]), (index - first) % 4, label + " faces the wrong way")
                    if animation == "walking":
                        self.assertIn(".walk.", name, label + " does not walk")


if __name__ == "__main__":
    unittest.main()
