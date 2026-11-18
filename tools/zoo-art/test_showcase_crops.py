"""showcase_crops: which review cells show more than their own entity (python3 -I -m unittest discover -s tools/zoo-art
-p 'test_*.py')."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import showcase_crops as sc  # noqa: E402


def at(x, y):
    return {"x": x, "y": y}


class CrowdedCellTests(unittest.TestCase):
    def test_two_animals_a_pixel_apart_flag_both_cells(self):
        # the M14 art walk: tortoise juvenile at (641,391), meerkat juvenile at (640,392)
        anchors = [at(500, 300), at(641, 391), at(640, 392)]
        self.assertEqual(sc.crowded_cells(anchors, sc.SPRITE_BOX, 0), {1, 2})

    def test_animals_a_cell_apart_are_not_flagged(self):
        anchors = [at(500, 300), at(500 + sc.SPRITE_BOX[0], 300), at(500, 300 + sc.SPRITE_BOX[1] + sc.SPRITE_BOX[2])]
        self.assertEqual(sc.crowded_cells(anchors, sc.SPRITE_BOX, 0), set())

    def test_the_box_shrinks_with_zoom(self):
        # 12 px apart overlaps at zoom 0 (40-wide box) but not at zoom 2 (10-wide box)
        anchors = [at(100, 100), at(112, 100)]
        self.assertEqual(sc.crowded_cells(anchors, sc.SPRITE_BOX, 0), {0, 1})
        self.assertEqual(sc.crowded_cells(anchors, sc.SPRITE_BOX, 2), set())


if __name__ == "__main__":
    unittest.main()
