"""Guards for the open sprite font (M15 step 11, D-2518).

Ground truth is the engine: the glyph slot layout (`SPR_FONTS_*` in src/openrct2/SpriteIds.h, the RCT2 code page
overrides in src/openrct2/rct12/CSChar.h), the style order and line heights (src/openrct2/drawing/Font.h, Font.cpp),
the advance (`FontSpriteInitialiseCharacters`: width + 2 * xOffset - 1), the text palette roles
(Drawing.String.cpp: index 1 fill, 2 outline, 3 shadow) and the scrolling-text capture (ScrollingText.cpp: the tiny
glyph drawn at (-1, 0) into an 8 x 8 bitmap, fill pixels only). Which languages the font serves is checked against
the engine's own codepoint mapping in test/tests/zoo/ZooFontTests.cpp.
"""
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from base_gfx import font  # noqa: E402
import g1_open  # noqa: E402
from test_base_gfx import ROOT  # noqa: E402

SPRITE_IDS = os.path.join(ROOT, "src", "openrct2", "SpriteIds.h")
CSCHAR_H = os.path.join(ROOT, "src", "openrct2", "rct12", "CSChar.h")
FONT_H = os.path.join(ROOT, "src", "openrct2", "drawing", "Font.h")
FONT_CPP = os.path.join(ROOT, "src", "openrct2", "drawing", "Font.cpp")
FILL, OUTLINE, SHADOW = 1, 2, 3
SCROLL_BITMAP = 8


def read(path):
    with open(path, encoding="utf-8") as handle:
        return handle.read()


def engine_extra_slots():
    """SPR_FONTS_* names after SPR_FONTS_BEGIN, in enum order, with the offset of the first."""
    body = read(SPRITE_IDS)
    block = body[body.index("SPR_FONTS_BEGIN = SPR_PALETTE_END"):body.index("SPR_FONTS_GLYPH_COUNT")]
    first = int(re.search(r"SPR_FONTS_AE_UPPER = SPR_FONTS_BEGIN \+ (\d+)", block).group(1))
    names = re.findall(r"^\s*SPR_FONTS_([A-Z0-9_]+)", block, re.M)
    return first, [n for n in names if n != "BEGIN"]


def engine_cschar():
    body = re.search(r"enum class CSChar : uint8_t\s*\{(.*?)\};", read(CSCHAR_H), re.S).group(1)
    return {name: int(value, 16) for name, value in re.findall(r"(\w+)\s*=\s*0x([0-9A-Fa-f]+)", body)}


def engine_styles():
    body = re.search(r"enum class FontStyle : uint8_t\s*\{(.*?)\};", read(FONT_H), re.S).group(1)
    order = dict((name, int(value)) for name, value in re.findall(r"(\w+)\s*=\s*(\d+)", body))
    heights = re.search(r"kSpriteFontLineHeight\[kFontStyleCount\]\s*=\s*\{(.*?)\};", read(FONT_CPP), re.S).group(1)
    return [name for name, _ in sorted(order.items(), key=lambda kv: kv[1])], [int(h) for h in re.findall(r"\d+", heights)]


def glyph(style, char):
    return font.render(style, char)


class LayoutTests(unittest.TestCase):
    def test_slot_table_matches_the_engine(self):
        first, names = engine_extra_slots()
        self.assertEqual(font.EXTRAS_FIRST, first)
        self.assertEqual([name for name, _ in font.EXTRAS], names)
        self.assertEqual(font.GLYPH_COUNT, first + len(names))

    def test_code_page_overrides_match_cschar(self):
        self.assertEqual({name: code for code, (name, _) in font.CSCHAR.items()}, engine_cschar())

    def test_styles_in_engine_order_with_its_line_heights(self):
        order, heights = engine_styles()
        self.assertEqual(list(font.STYLES), order)
        self.assertEqual([font.LINE_HEIGHT[s] for s in font.STYLES], heights)


class GlyphTests(unittest.TestCase):
    def test_every_drawn_slot_has_ink_in_every_style(self):
        for slot, char in font.slot_chars().items():
            for style in font.STYLES:
                g = glyph(style, char)
                self.assertTrue(g.width > 0, (style, char))
                if char.strip():
                    self.assertTrue(g.body, "%s %r (slot %d) has no ink" % (style, char, slot))

    def test_advance_is_cell_width_plus_one(self):
        for char in font.slot_chars().values():
            for style in font.STYLES:
                sprite = font.sprite(style, char)
                _, w, _, xo, _ = sprite
                self.assertEqual(w + 2 * xo - 1, glyph(style, char).width + 1, (style, char))

    def test_palette_roles_fill_outline_shadow(self):
        for char in font.slot_chars().values():
            for style in font.STYLES:
                rows, w, h, xo, yo = font.sprite(style, char)
                px = {(xo + x, yo + y): v for y, row in enumerate(rows) for x, v in enumerate(row) if v is not None}
                body = {p for p, v in px.items() if v == FILL}
                self.assertEqual(set(px.values()) - {FILL, OUTLINE, SHADOW}, set(), (style, char))
                self.assertEqual(body, {(x + 1, y) for x, y in glyph(style, char).body}, (style, char))
                ring = {(x + dx, y + dy) for x, y in body for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - body
                shadow = {(x + 1, y + 1) for x, y in body} - body
                self.assertEqual({p for p, v in px.items() if v == SHADOW}, shadow, (style, char))
                self.assertEqual({p for p, v in px.items() if v == OUTLINE}, ring - shadow, (style, char))

    def test_cap_height_and_baseline_per_style(self):
        for style in font.STYLES:
            top, base = font.CAP_TOP[style], font.BASELINE[style]
            for char in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789bdhkl":
                ys = [y for _, y in glyph(style, char).body]
                self.assertEqual((min(ys), max(ys)), (top, base), (style, char))
            for char in "acemnorsuvwxz":
                ys = [y for _, y in glyph(style, char).body]
                self.assertEqual((min(ys), max(ys)), (font.X_TOP[style], base), (style, char))
            for char in "gpqy":
                ys = [y for _, y in glyph(style, char).body]
                self.assertEqual(min(ys), font.X_TOP[style], (style, char))
                self.assertGreater(max(ys), base, (style, char))

    def test_confusables_differ(self):
        for style in font.STYLES:
            for group in ("l1I|", "O0", "S5", "Z2", "B8", "'`", "“”"):
                drawings = [frozenset(glyph(style, c).body) for c in group]
                self.assertEqual(len(set(drawings)), len(group), (style, group))
            rn = font.run(style, "rn")
            self.assertNotEqual(rn, font.run(style, "m"), style)

    def test_bold_doubles_strokes_and_keeps_every_gap(self):
        def runs(body, y):
            xs = sorted(x for x, yy in body if yy == y)
            out = []
            for x in xs:
                if out and x == out[-1][1] + 1:
                    out[-1][1] = x
                else:
                    out.append([x, x])
            return out

        for char in font.slot_chars().values():
            small, bold = glyph("small", char), glyph("medium", char)
            if not small.body:
                self.assertEqual(bold.width, small.width, char)
                continue
            self.assertGreaterEqual(bold.width, small.width + 1, char)
            self.assertEqual({y for _, y in small.body}, {y for _, y in bold.body}, char)
            for y in {y for _, y in small.body}:
                self.assertEqual(len(runs(bold.body, y)), len(runs(small.body, y)), "%r row %d: a gap closed" % (char, y))
                self.assertTrue(all(b - a >= 1 for a, b in runs(bold.body, y)), "%r row %d: a 1 px stroke" % (char, y))

    def test_symmetric_glyphs_stay_symmetric_in_bold(self):
        """Window text is mostly medium: smearing a centred 1 px stroke right throws diagonals (v, w, M, W) off
        centre, which reads as u, a lopsided w and an rn-like M."""
        def mirrored(g):
            return {(g.width - 1 - x, y) for x, y in g.body} == set(g.body)

        for char in font.slot_chars().values():
            if mirrored(glyph("small", char)):
                self.assertTrue(mirrored(glyph("medium", char)), "medium %r lost its symmetry" % char)

    def test_m_has_a_closed_arch(self):
        """An open top (##.#.) reads as rn once it is bold."""
        for style in font.STYLES:
            body = glyph(style, "m").body
            top = min(y for _, y in body)
            xs = sorted(x for x, y in body if y == top)
            self.assertEqual(xs, list(range(xs[0], xs[0] + len(xs))), style)
            self.assertGreaterEqual(len(xs), glyph(style, "m").width - 1, style)

    def test_v_converges_unlike_u(self):
        for style in ("small", "medium"):
            for char in "vV":
                body = glyph(style, char).body
                ys = [y for _, y in body]
                left = [min(x for x, y in body if y == row) for row in (min(ys), max(ys))]
                self.assertGreaterEqual(left[1] - left[0], 2, (style, char))

    def test_tiny_glyphs_fit_the_scrolling_text_bitmap(self):
        for char in font.slot_chars().values():
            for x, y in glyph("tiny", char).body:
                if y >= 0:  # accents above a capital sit outside the bitmap, as they would on any 8 px sign
                    self.assertTrue(0 <= x < SCROLL_BITMAP and y < SCROLL_BITMAP, ("tiny", char, x, y))

    def test_accented_letters_keep_their_base(self):
        for style in font.STYLES:
            for char, base in (("é", "e"), ("É", "E"), ("ñ", "n"), ("ç", "c"), ("š", "s")):
                composed = set(glyph(style, char).body)
                # A mark wider than its letter moves the letter right by its overhang.
                shifted = [{(x + dx, y) for x, y in glyph(style, base).body} for dx in range(3)]
                self.assertTrue(any(b <= composed for b in shifted), (style, char))
                self.assertGreater(len(composed), len(glyph(style, base).body), (style, char))


class ManifestTests(unittest.TestCase):
    def test_manifest_fonts_cover_every_drawn_slot_in_engine_order(self):
        manifest = g1_open.default_set().manifest
        fonts = manifest["fonts"]
        self.assertEqual(fonts["glyphCount"], font.GLYPH_COUNT)
        slots = {}
        for block in fonts["ranges"]:
            for i, name in enumerate(block["sprites"]):
                slots[block["start"] + i] = name
        for s, style in enumerate(font.STYLES):
            for slot in range(font.GLYPH_COUNT):
                name = slots.get(s * font.GLYPH_COUNT + slot)
                drawn = slot in font.slot_chars()
                self.assertEqual(name is not None, drawn, (style, slot))
                if drawn:
                    self.assertIn(name, manifest["sprites"])
        self.assertIn("en-GB", fonts["languages"])


if __name__ == "__main__":
    unittest.main()
