"""python3 -I -m unittest discover -s tools/zoo-art -p 'test_base_gfx.py'

Guards for the open base graphics (data/zoo/g1-open, M15). Art comes only from local procedural generation: the
generator may read the repo's own sources and nothing from RCT1/RCT2 (D-2506).
"""
import builtins
import glob
import importlib
import io
import os
import re
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)

# Where the generator may read from: its own code, the engine headers it takes indices and the palette from, and
# OpenRCT2's own resources. Everything else (an RCT2 install, g1.dat, csg, OBJDATA, the cursor bitmaps) is refused.
ALLOWED_READ_ROOTS = tuple(os.path.join(ROOT, p) for p in (
    "tools/zoo-art", "src/openrct2/SpriteIds.h", "src/openrct2/drawing/ImageImporter.h", "resources/palettes"))
FORBIDDEN_TEXT = re.compile(r"(?i)g1\.dat|g2\.dat|csg1|cursordata|game_path|rct2_path|\bopen\([^)]*objdata")
GENERATOR_SOURCES = [os.path.join(HERE, "make_base_gfx.py")] + sorted(glob.glob(os.path.join(HERE, "base_gfx", "*.py")))


def run_generator(out):
    """Imports make_base_gfx afresh and runs its main() into `out`; returns every path it opened for reading.

    Fresh imports: the palette and sprite tables are read at import time."""
    for name in [n for n in sys.modules if n in ("make_base_gfx", "zoo_palette", "zoo_common") or n.startswith("base_gfx")]:
        del sys.modules[name]
    reads = []
    real_open = builtins.open

    def recording_open(path, mode="r", *args, **kwargs):
        if not any(flag in mode for flag in "wax+"):
            reads.append(os.path.realpath(os.fspath(path)))
        return real_open(path, mode, *args, **kwargs)

    with mock.patch.object(builtins, "open", recording_open), mock.patch.object(io, "open", recording_open), \
            mock.patch.object(sys, "argv", ["make_base_gfx.py", "--out", out]), \
            mock.patch("sys.stdout", new_callable=io.StringIO):
        importlib.import_module("make_base_gfx").main()
    return reads


class ProvenanceTests(unittest.TestCase):
    def test_no_rct2_inputs(self):
        with tempfile.TemporaryDirectory() as out:
            reads = run_generator(out)
        allowed = tuple(os.path.realpath(root) for root in ALLOWED_READ_ROOTS)
        outside = sorted({path for path in reads if not path.startswith(allowed)
                          and not path.startswith(os.path.realpath(out))})
        self.assertEqual(outside, [], "the generator read files outside its own sources")
        self.assertTrue(reads, "the recorder saw no reads: the check is not wired")

    def test_generator_sources_name_no_rct2_file(self):
        for path in GENERATOR_SOURCES:
            with open(path, encoding="utf-8") as handle:
                self.assertIsNone(FORBIDDEN_TEXT.search(handle.read()), path)


if __name__ == "__main__":
    unittest.main()


# --- Terrain ground truth (M15 step 3). Tables are parsed from the engine, not taken from the generator. ----------
import g1_open  # noqa: E402
import art_guards  # noqa: E402
import zoo_palette  # noqa: E402

SURFACE_CPP = os.path.join(ROOT, "src", "openrct2", "paint", "tile_element", "Paint.Surface.cpp")
SLOPE_CPP = os.path.join(ROOT, "src", "openrct2", "world", "tile_element", "Slope.cpp")
IMAGES_PER_ENTRY = 19
Z_STEP = 16


def cpp_table(path, name):
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    body = re.search(re.escape(name) + r"[^=]*=\s*\{+(.*?)\}+;", text, re.S).group(1)
    return [int(n) for n in re.findall(r"\d+", body)]


def offset_to_corners():
    """Surface image offset (0..18) -> corner heights (top, right, bottom, left) in z steps, from the engine."""
    image_offset = cpp_table(SURFACE_CPP, "Byte97B444")
    heights = cpp_table(SLOPE_CPP, "kSlopeRelativeCornerHeights")
    out = {}
    for slope in range(32):
        out.setdefault(image_offset[slope], tuple(heights[slope * 4:slope * 4 + 4]))
    return out


def project(x, y, z):
    return (y - x, (x + y) / 2.0 - z)


def tile_outline(corners, z0=0):
    """The tile's surface outline on screen: top (0,0), right (0,32), bottom (32,32), left (32,0) at their heights."""
    xy = ((0, 0), (0, 32), (32, 32), (32, 0))
    return [project(x, y, z0 + h * Z_STEP) for (x, y), h in zip(xy, corners)]


def inside(polygon, px, py):
    """Even-odd test of the point (px, py)."""
    hit = False
    for (ax, ay), (bx, by) in zip(polygon, polygon[1:] + polygon[:1]):
        if (ay > py) != (by > py) and px < ax + (py - ay) * (bx - ax) / (by - ay):
            hit = not hit
    return hit


# A centre exactly on an edge belongs to the polygon holding the point a hair right of and below it: one rule for
# every polygon, so tiles that share an edge partition its pixels (D-2509).
NUDGE = (1.0e-6, 2.3e-6)


def footprint(corners):
    """Every screen pixel (anchor-relative) whose centre lies inside the tile's projected outline."""
    poly = tile_outline(corners)
    xs, ys = [p[0] for p in poly], [p[1] for p in poly]
    return {(x, y) for y in range(int(min(ys)) - 1, int(max(ys)) + 1) for x in range(int(min(xs)) - 1, int(max(xs)) + 1)
            if inside(poly, x + 0.5 + NUDGE[0], y + 0.5 + NUDGE[1])}


# Surface objects the zoo reaches (m15-baseline.json): icon, 6 smoothing patterns, then entries of 19 slope images.
SURFACES = {
    "grass": {"icon": 5579, "patterns": 28959, "entries": [(1915, 3), (2663, 20)]},
    "sand": {"icon": 5580, "patterns": 28983, "entries": [(2086, 3)]},
}


def surface_slots(surface):
    for start, count in SURFACES[surface]["entries"]:
        for entry in range(count):
            for offset in range(IMAGES_PER_ENTRY):
                yield start + entry * IMAGES_PER_ENTRY + offset, offset


def lab_mean(pixels):
    labs = [art_guards.srgb_to_lab(rgba[:3]) for rgba in pixels.values()]
    return tuple(sum(c[i] for c in labs) / len(labs) for i in range(3))


def delta_e(a, b):
    return sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


class TerrainTests(unittest.TestCase):
    SURFACES_DISTINCT_MIN = 12.0   # mean-colour ΔE between two surfaces a player paints side by side
    SEAM_MAX = 6.0                 # ΔE between the two 2 px bands either side of a shared tile edge

    @classmethod
    def setUpClass(cls):
        cls.gfx = g1_open.default_set()
        cls.corners = offset_to_corners()

    def test_every_surface_slot_is_covered(self):
        for surface, spec in SURFACES.items():
            for index in [spec["icon"], *range(spec["patterns"], spec["patterns"] + 6)] + [i for i, _ in surface_slots(surface)]:
                self.assertTrue(self.gfx.has_g1(index), "%s g1[%d] has no open sprite" % (surface, index))

    def test_terrain_tiles_cover_exactly_their_footprint(self):
        """Absolute: each slope image fills the tile's projected outline at its corner heights, 0 px off."""
        for surface in SURFACES:
            for index, offset in surface_slots(surface):
                if not self.gfx.has_g1(index):
                    self.fail("%s g1[%d] not covered" % (surface, index))
                got = set(self.gfx.g1_pixels(index))
                want = footprint(self.corners[offset])
                self.assertEqual((len(got - want), len(want - got)), (0, 0),
                                 "%s g1[%d] (offset %d): extra %s missing %s" % (
                                     surface, index, offset, sorted(got - want)[:4], sorted(want - got)[:4]))

    def test_flat_tiles_tile_a_3x3_grid_without_holes_or_overlap(self):
        for surface in SURFACES:
            index = SURFACES[surface]["entries"][0][0]
            tile = set(self.gfx.g1_pixels(index))
            counts = {}
            for i in range(3):
                for j in range(3):
                    ax, ay = project(32 * i, 32 * j, 0)
                    for x, y in tile:
                        key = (int(x + ax), int(y + ay))
                        counts[key] = counts.get(key, 0) + 1
            overlap = [k for k, n in counts.items() if n > 1]
            grid = set()
            for i in range(3):
                for j in range(3):
                    ax, ay = project(32 * i, 32 * j, 0)
                    grid |= {(int(x + ax), int(y + ay)) for x, y in footprint((0, 0, 0, 0))}
            self.assertEqual(overlap, [], surface)
            self.assertEqual(set(counts), grid, surface)

    def test_flat_tile_seams_do_not_show(self):
        """The 2 px bands either side of a shared edge (the tile's own texture against its neighbour's)."""
        for surface in SURFACES:
            px = self.gfx.g1_pixels(SURFACES[surface]["entries"][0][0])
            # the tile's lower-left edge band vs the upper-right edge band of the same texture, as a neighbour sees it
            near = {k: v for k, v in px.items() if k[1] - (-k[0] / 2.0 + 16) > -2.5 and k[0] < 0}
            far = {k: v for k, v in px.items() if k[1] - (-k[0] / 2.0) < 2.5 and k[0] >= 0}
            self.assertLess(delta_e(lab_mean(near), lab_mean(far)), self.SEAM_MAX, surface)

    def test_surfaces_are_distinct(self):
        means = {s: lab_mean(self.gfx.g1_pixels(SURFACES[s]["entries"][0][0])) for s in SURFACES}
        names = sorted(means)
        for a in names:
            for b in names:
                if a < b:
                    self.assertGreater(delta_e(means[a], means[b]), self.SURFACES_DISTINCT_MIN, (a, b))

    def test_terrain_uses_only_normal_palette_entries(self):
        allowed = {rgb for _, rgb in zoo_palette.allowed_entries()}
        for surface in SURFACES:
            for index, _ in surface_slots(surface):
                bad = {v[:3] for v in self.gfx.g1_pixels(index).values()} - allowed
                self.assertEqual(bad, set(), "%s g1[%d]" % (surface, index))
