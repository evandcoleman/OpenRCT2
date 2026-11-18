"""sprite_sheet: the M14 isolation sheet (python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py')."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sprite_sheet as ss  # noqa: E402


class SpriteSheetTests(unittest.TestCase):
    def test_rows_are_each_animal_adult_and_juvenile_then_the_staff(self):
        labels = [row[0] for row in ss.rows_of_sets()]
        self.assertLess(labels.index("meerkat"), labels.index("meerkat juv"))
        self.assertIn("giant_tortoise juv", labels)
        self.assertEqual(labels[-2:], ["zookeeper", "vet"])

    def test_every_label_character_has_a_glyph(self):
        for label, *_ in ss.rows_of_sets():
            for char in f"{label} d0123":
                self.assertIn(char, ss.FONT, label)

    def test_every_sheet_row_is_the_same_width_and_labels_fit_their_cells(self):
        rows = ss.rows_of_sets()
        width, height, canvas = ss.build_sheet(rows, ss.load_cells(rows))
        self.assertEqual(len(canvas), height)
        self.assertEqual({len(row) for row in canvas}, {width * 4})
        self.assertLessEqual(max(ss.text_width(f"{r[0]} d0") for r in rows) + 2, ss.cell_size(ss.load_cells(rows), rows)[0])

    def test_each_sprite_is_alone_on_grass_with_its_anchor_at_the_same_point(self):
        rows = [r for r in ss.rows_of_sets() if r[0] in ("meerkat juv", "giant_tortoise juv")]
        cells = ss.load_cells(rows)
        width, height, canvas = ss.build_sheet(rows, cells)
        cw, ch, ax, ay = ss.cell_geometry(cells)
        cell_w, cell_h = ss.cell_size(cells, rows)
        for r, views in enumerate(cells):
            for d, sprite in enumerate(views):
                ox, oy = ss.GAP + d * (cell_w + ss.GAP), ss.GAP + r * (cell_h + ss.GAP)
                left = ox + (cell_w - cw * ss.SCALE) // 2
                drawn = {(x, y) for y in range(ch) for x in range(cw)
                         if bytes(canvas[oy + y * ss.SCALE][(left + x * ss.SCALE) * 4:(left + x * ss.SCALE) * 4 + 3])
                         != bytes(ss.GRASS)}
                self.assertEqual(drawn, {(ax + x, ay + y) for x, y in sprite.pixels})


if __name__ == "__main__":
    unittest.main()
