"""Guards for the open cursors (M15 step 10, D-2517).

Ground truth is the CursorID enum (src/openrct2/interface/Cursors.h) and the CursorData layout
(src/openrct2-ui/CursorData.h: 32 x 32, one bit per pixel, rows MSB first; SDL_CreateCursor reads data 1 / mask 1 as
black, data 0 / mask 1 as white, mask 0 as transparent). The generated C++ must match the generator exactly.
"""
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from base_gfx import cursors  # noqa: E402
import importlib  # noqa: E402
from test_base_gfx import ALLOWED_READ_ROOTS, ROOT, record_reads  # noqa: E402

CURSORS_H = os.path.join(ROOT, "src", "openrct2", "interface", "Cursors.h")
GENERATED = os.path.join(ROOT, "src", "openrct2-ui", "ZooCursorData.cpp")
SIZE = 32


def cursor_ids():
    with open(CURSORS_H, encoding="utf-8") as handle:
        body = re.search(r"enum class CursorID : uint8_t\s*\{(.*?)\};", handle.read(), re.S).group(1)
    names = [n.strip().rstrip(",") for n in body.split("\n")]
    names = [n for n in names if n and not n.startswith("//") and "=" not in n]
    return names[:names.index("count")]


class CursorTests(unittest.TestCase):
    def test_every_cursor_id_has_a_cursor_in_enum_order(self):
        self.assertEqual([c.name for c in cursors.CURSORS], cursor_ids())

    def test_cursors_are_32_square_with_the_hotspot_on_an_opaque_pixel(self):
        for c in cursors.CURSORS:
            ink, mask = cursors.render(c)
            self.assertEqual((len(ink), len(ink[0]), len(mask), len(mask[0])), (SIZE,) * 4, c.name)
            self.assertTrue(all(m or not i for ir, mr in zip(ink, mask) for i, m in zip(ir, mr)),
                            c.name + ": ink outside the mask would draw inverted")
            if c.name == "blank":
                self.assertFalse(any(any(r) for r in mask), "blank shows nothing")
                continue
            x, y = c.hotspot
            self.assertTrue(0 <= x < SIZE and 0 <= y < SIZE and mask[y][x], c.name + ": hotspot off the cursor")
            self.assertTrue(any(any(r) for r in ink), c.name + ": no black")

    def test_black_stays_inside_the_white_outline(self):
        """Ink on the 32 x 32 border would lose its outline and vanish on dark ground."""
        for c in cursors.CURSORS:
            ink, _ = cursors.render(c)
            border = [ink[0], ink[-1], [r[0] for r in ink], [r[-1] for r in ink]]
            self.assertFalse(any(any(edge) for edge in border), c.name + ": ink on the cursor border")

    def test_cursors_read_differently(self):
        drawings = {}
        for c in cursors.CURSORS:
            if c.name == "blank":
                continue
            key = tuple(map(tuple, cursors.render(c)[0]))
            self.assertNotIn(key, drawings, "%s looks like %s" % (c.name, drawings.get(key)))
            drawings[key] = c.name

    def test_cursor_generator_reads_only_its_own_sources(self):
        reads = record_reads(lambda: importlib.import_module("base_gfx.cursors").cpp_source(), ["make_cursors.py"])
        allowed = tuple(os.path.realpath(root) for root in ALLOWED_READ_ROOTS)
        self.assertEqual(sorted({p for p in reads if not p.startswith(allowed)}), [])
        self.assertTrue(reads, "the recorder saw no reads: the check is not wired")

    def test_generated_cpp_is_current(self):
        with open(GENERATED, encoding="utf-8") as handle:
            self.assertEqual(handle.read(), cursors.cpp_source(), "rerun tools/zoo-art/make_cursors.py")


if __name__ == "__main__":
    unittest.main()
