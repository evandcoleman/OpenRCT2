"""Guards for the open small UI icons (M15 step 9, D-2516): staff orders, patrol path, guest faces, sunglasses.

Ground truth is where the UI draws them: StaffList.cpp draws order icons every 9 px along a 10 px row from the row
top (and the patrol icon at the row top); GuestList.cpp draws a face at (118, y + 1) in a 10 px row and, in the
summary, every 8 px; the peep animation objects' inline sprites (handyman 5111, mechanic 5116, security 5096) are
drawn in the staff list like an order icon and in text, where Drawing.String.cpp skips any image over 32 x 32.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402

ROW = 10
ORDERS = range(5111, 5117)          # SPR_STAFF_ORDERS_SWEEPING .. FIX_RIDES
ORDER_STEP = 9
PATROL = 5117                        # SPR_STAFF_PATROL_PATH, drawn 15 px left of the first order icon
FACES = range(5486, 5499)            # SPR_PEEP_SMALL_FACE_VERY_VERY_UNHAPPY .. ANGRY
FACE_STEP = 8
SUNGLASSES = 5096                    # SPR_SHOP_ITEM_SUNGLASSES, the security guard's inline sprite
INLINE_MAX = 32


def box(index):
    """(x0, y0, x1, y1) the sprite covers relative to its draw position, and its pixel set."""
    gfx = g1_open.default_set()
    rec = gfx.record(gfx.g1_name(index))
    return (rec["x"], rec["y"], rec["x"] + rec["srcWidth"], rec["y"] + rec["srcHeight"]), gfx.g1_pixels(index)


class IconTests(unittest.TestCase):
    def check_fits(self, index, width, height):
        (x0, y0, x1, y1), px = box(index)
        self.assertTrue(px, index)
        self.assertTrue(x0 >= 0 and y0 >= 0 and x1 <= width and y1 <= height,
                        "%d covers %r, the UI gives it %d x %d" % (index, (x0, y0, x1, y1), width, height))
        colours = {rgba[:3] for rgba in px.values()}
        self.assertGreaterEqual(len(colours), 2, "%d is a flat blob" % index)

    def test_staff_order_icons_fit_their_slot_in_the_row(self):
        for index in list(ORDERS) + [PATROL, SUNGLASSES]:
            self.check_fits(index, ORDER_STEP - 1 if index != SUNGLASSES else INLINE_MAX, ROW - 1)

    def test_faces_fit_the_summary_spacing_and_the_list_row(self):
        for index in FACES:
            self.check_fits(index, FACE_STEP - 1, ROW - 1)

    def test_every_face_reads_differently(self):
        drawings = [tuple(sorted(box(index)[1].items())) for index in FACES]
        self.assertEqual(len(set(drawings)), len(FACES))

    def test_order_icons_read_differently(self):
        drawings = [tuple(sorted(box(index)[1].items())) for index in list(ORDERS) + [PATROL]]
        self.assertEqual(len(set(drawings)), len(drawings))


if __name__ == "__main__":
    unittest.main()
