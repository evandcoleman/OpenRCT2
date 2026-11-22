"""python3 -I -m unittest discover -s tools/zoo-art -p 'test_base_gfx.py'

Guards for the open base graphics (data/zoo/g1-open, M15). Art comes only from local procedural generation: the
generator may read the repo's own sources and nothing from RCT1/RCT2 (D-2506).
"""
import builtins
import glob
import importlib
import io
import math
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
    "tools/zoo-art", "src/openrct2/SpriteIds.h", "src/openrct2/drawing/ImageImporter.h", "resources/palettes",
    # the monorail paint truth (M22b, D-3224): engine geometry the coverage harness writes, no RCT2 pixels
    "docs/zoo/audit/m22b-monorail-paint-truth.json"))
# CursorData.cpp holds the RCT2 cursor bitmaps; CursorData.h (the 32 x 32 layout the open cursors are written in) is
# fine to name (D-2517).
FORBIDDEN_TEXT = re.compile(r"(?i)g1\.dat|g2\.dat|csg1|\bcursordata\.cpp|game_path|rct2_path|\bopen\([^)]*objdata")
GENERATOR_SOURCES = [os.path.join(HERE, n) for n in ("make_base_gfx.py", "make_cursors.py")] + sorted(
    glob.glob(os.path.join(HERE, "base_gfx", "*.py")))


def run_generator(out):
    """Imports make_base_gfx afresh and runs its main() into `out`; returns every path it opened for reading.

    Fresh imports: the palette and sprite tables are read at import time."""
    return record_reads(lambda: importlib.import_module("make_base_gfx").main(), ["make_base_gfx.py", "--out", out])


def record_reads(run, argv):
    """Runs `run()` with the generator modules imported afresh; returns every path opened for reading."""
    for name in [n for n in sys.modules
                 if n in ("make_base_gfx", "make_cursors", "zoo_palette", "zoo_common") or n.startswith("base_gfx")]:
        del sys.modules[name]
    reads = []
    real_open = builtins.open

    def recording_open(path, mode="r", *args, **kwargs):
        if not any(flag in mode for flag in "wax+"):
            reads.append(os.path.realpath(os.fspath(path)))
        return real_open(path, mode, *args, **kwargs)

    with mock.patch.object(builtins, "open", recording_open), mock.patch.object(io, "open", recording_open), \
            mock.patch.object(sys, "argv", argv), mock.patch("sys.stdout", new_callable=io.StringIO):
        run()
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



# --- Terrain ground truth (M15 step 3). Tables are parsed from the engine, not taken from the generator. ----------
import g1_open  # noqa: E402
import art_guards  # noqa: E402
import zoo_common  # noqa: E402
import zoo_palette  # noqa: E402
from base_gfx import palette  # noqa: E402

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


# --- Terrain edges, tunnels and smoothing masks (M15 step 4). Ground truth from Paint.Surface.cpp's paint calls. -----
EDGE_ROCK_ICON = 5593


def rock_edge_g1(offset):
    """g1 index of rct2.terrain_edge.rock image offset `offset`, or None where the object takes an LGX image."""
    for first, last, g1 in ((0, 43, 1579), (48, 75, 1627), (77, 77, 1656), (79, 83, 1658)):
        if first <= offset <= last:
            return g1 + offset - first
    return None


def polygon_pixels(points):
    """Pixels whose nudged centre is inside the screen polygon `points`."""
    xs, ys = [p[0] for p in points], [p[1] for p in points]
    return {(x, y) for y in range(int(min(ys)) - 1, int(max(ys)) + 2) for x in range(int(min(xs)) - 1, int(max(xs)) + 2)
            if inside(points, x + 0.5 + NUDGE[0], y + 0.5 + NUDGE[1])}


# A side face lies on a tile edge from corner 1 to corner 2, relative to its paint origin (Paint.Surface.cpp):
# bottom sides paint at (30,0) / (0,30) on x = 32 / y = 32, underground top sides at (-2,0) / (0,-2) on x = 0 / y = 0,
# water top sides at (0,0) on x = 0 / y = 0. Relative to the origin the face runs (2,0)->(2,32), (0,2)->(32,2) or
# (0,0)->(0,32), (0,0)->(32,0).
FACE_LINES = {"x2": ((2, 0), (2, 32)), "y2": ((0, 2), (32, 2)), "x0": ((0, 0), (0, 32)), "y0": ((0, 0), (32, 0))}
# kind -> (bottom z at corner 1, at corner 2, top z at corner 1, at corner 2). 1/2: top filler when corner 1/2 is the
# higher; 3: bottom filler when the neighbour is higher at corner 1 (image_offset 3 unless nCH2 >= nCH1), 4: at corner 2.
FACE_KINDS = {0: (0, 0, 16, 16), 1: (0, 0, 16, 0), 2: (0, 0, 0, 16), 3: (16, 0, 16, 16), 4: (0, 16, 16, 16)}
# image offset base -> face line per +0..4 / +5..9: type 0 bottom (BL x=32, BR y=32), type 1 underground (as type 0),
# type 2 water tops (+0 TR on x=0, +5 TL on y=0).
FACE_TYPES = {0: ("x2", "y2"), 20: ("x2", "y2"), 10: ("x0", "y0")}


def face_pixels(line, kind, top=None):
    (x1, y1), (x2, y2) = FACE_LINES[line]
    b1, b2, t1, t2 = FACE_KINDS[kind] if top is None else (0, 0, top, top)
    return polygon_pixels([project(x1, y1, b1), project(x2, y2, b2), project(x2, y2, t2), project(x1, y1, t1)])


def tunnel_table():
    """imageOffset -> tunnel height in z (the largest height that image is painted at), from kTunnels."""
    with open(SURFACE_CPP, encoding="utf-8") as handle:
        text = handle.read()
    body = re.search(r"kTunnels\[\]\s*=\s*\{(.*?)\n\};", text, re.S).group(1)
    out = {}
    for height, _, _, _, offset in re.findall(r"\{\s*(\d+),\s*(\d+),\s*(-?\d+),\s*(\d+),\s*TunnelType::\w+,\s*(\d+)\s*\}", body):
        out[int(offset)] = max(out.get(int(offset), 0), int(height) * Z_STEP)
    return out


MASK_BASES = {"TR": 28883, "BR": 28902, "BL": 28921, "TL": 28940}  # Paint.Surface.h SPR_TERRAIN_EDGE_MASK_*
MASK_EDGES = {"TR": ((0, 0), (0, 32)), "BR": ((0, 32), (32, 32)), "BL": ((32, 0), (32, 32)), "TL": ((0, 0), (32, 0))}
MASK_BAND = 8          # world units: how far into the tile a neighbour's texture may reach
MASK_WHITE = (255, 255, 255)  # palette 255: the masked draw ANDs the mask index with the colour index


def surface_world_xy(corners, levels, sx, sy):
    """World (x, y) under screen point (sx, sy) of a tile, through the triangle that holds it (fold from `levels`)."""
    names = ("top", "right", "bottom", "left")
    xy = {"top": (0, 0), "right": (0, 32), "bottom": (32, 32), "left": (32, 0)}
    h = dict(zip(names, corners))
    if levels["TL"] == levels["TR"] and levels["BL"] == levels["BR"]:
        tris = (("right", "left", "top"), ("right", "left", "bottom"))
    else:
        tris = (("top", "bottom", "left"), ("top", "bottom", "right"))
    for tri in tris:
        (ax, ay), (bx, by), (cx, cy) = [project(*xy[n], h[n] * Z_STEP) for n in tri]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(det) < 1e-9:
            continue
        l1 = ((by - cy) * (sx - cx) + (cx - bx) * (sy - cy)) / det
        l2 = ((cy - ay) * (sx - cx) + (ax - cx) * (sy - cy)) / det
        l3 = 1 - l1 - l2
        if min(l1, l2, l3) >= -1e-6:
            return tuple(sum(l * xy[n][i] for l, n in zip((l1, l2, l3), tri)) for i in range(2))
    return None


def edge_levels():
    tables = {"BL": "Byte97B524", "BR": "Byte97B55D", "TL": "Byte97B537", "TR": "Byte97B54A"}
    parsed = {edge: cpp_table(SURFACE_CPP, name) for edge, name in tables.items()}
    return {offset: {edge: parsed[edge][offset] for edge in tables} for offset in range(IMAGES_PER_ENTRY)}


class EdgeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gfx = g1_open.default_set()

    def assert_exact(self, got, want, label):
        self.assertEqual((sorted(got - want)[:4], sorted(want - got)[:4]), ([], []), label)

    def test_every_rock_edge_slot_is_covered(self):
        missing = [i for i in [EDGE_ROCK_ICON] + [rock_edge_g1(o) for o in range(84) if rock_edge_g1(o)]
                   if not self.gfx.has_g1(i) or self.gfx.g1_name(i) is None]
        self.assertEqual(missing, [])

    def test_side_faces_cover_exactly_their_face(self):
        """Types 0, 1, 2: each image is one 16-z face segment (or a filler wedge) on its tile edge, 0 px off."""
        for base, lines in FACE_TYPES.items():
            for half, line in enumerate(lines):
                for kind in range(5):
                    offset = base + half * 5 + kind
                    self.assert_exact(set(self.gfx.g1_pixels(rock_edge_g1(offset))), face_pixels(line, kind),
                                      "rock edge offset %d (%s kind %d)" % (offset, line, kind))

    def test_top_edge_lines_lie_along_the_far_edges(self):
        """Type 3 (30..35): a 1 px line just inside the tile's far edge, from corner 1 at the anchor to corner 2 at
        the incline's height (Paint.Surface.cpp attaches it to the surface, shifted to corner 1)."""
        for half, (dx, dy) in enumerate(((0, 32), (32, 0))):          # +0 TR (top -> right), +3 TL (top -> left)
            for incline in range(3):
                dz = (incline - 1) * Z_STEP
                (x0, y0), (x1, y1) = project(0, 0, 0), project(dx, dy, dz)
                want = set()
                for x in range(int(min(x0, x1)), int(max(x0, x1))):
                    line_y = y0 + (y1 - y0) * (x + 0.5 + NUDGE[0] - x0) / (x1 - x0)
                    want.add((x, math.floor(line_y - 0.5 - NUDGE[1]) + 1))  # first centre below the line
                got = set(self.gfx.g1_pixels(rock_edge_g1(30 + half * 3 + incline)))
                self.assert_exact(got, want, "edge line offset %d" % (30 + half * 3 + incline))

    def test_tunnels_fill_their_face_without_overlap(self):
        """Back (+0/+2) and front (+1/+3) of each tunnel partition the face up to the tunnel's height."""
        for image_offset, height in sorted(tunnel_table().items()):
            for side, line in ((0, "x2"), (2, "y2")):
                back_index, front_index = rock_edge_g1(image_offset + side), rock_edge_g1(image_offset + side + 1)
                if back_index is None or front_index is None:
                    continue  # an LGX image (OpenRCT2's own art)
                back, front = set(self.gfx.g1_pixels(back_index)), set(self.gfx.g1_pixels(front_index))
                label = "tunnel %d side %d" % (image_offset, side)
                self.assertTrue(back and front, label)
                self.assertEqual(back & front, set(), label)
                self.assert_exact(back | front, face_pixels(line, 0, top=height), label)

    def test_smoothing_masks_lie_in_their_band_of_the_tile(self):
        corners, levels = offset_to_corners(), edge_levels()
        for edge, base in MASK_BASES.items():
            (ex1, ey1), (ex2, ey2) = MASK_EDGES[edge]
            for offset in range(IMAGES_PER_ENTRY):
                index = base + offset
                self.assertTrue(self.gfx.has_g1(index), "mask g1[%d] not covered" % index)
                pixels = self.gfx.g1_pixels(index)
                tile = footprint(corners[offset])
                label = "mask %s offset %d" % (edge, offset)
                self.assertEqual(set(pixels) - tile, set(), label)
                self.assertEqual({rgba[:3] for rgba in pixels.values()} - {MASK_WHITE}, set(), label)
                if len(tile) > 64:
                    self.assertTrue(pixels, label)
                for sx, sy in pixels:
                    wx, wy = surface_world_xy(corners[offset], levels[offset], sx + 0.5, sy + 0.5)
                    distance = abs(wx - ex1) if ex1 == ex2 else abs(wy - ey1)
                    self.assertLessEqual(distance, MASK_BAND + 1.0, label)


# --- Water (M15 step 5) -------------------------------------------------------------------------------------------
WATER_MASK, WATER_OVERLAY = 5048, 5053          # Paint.Surface.h
WATER_BLEND_TABLE = os.path.join(ROOT, "resources", "palettes", "map_base", "palette_map_water.png")
WATER_ANIMATED = set(range(230, 240))           # PaletteIndex waterWaves0.. / waterSparkles0.. (rotated per frame)


def water_shape(offset):
    """The water's footprint per image offset (Paint.Surface.cpp Byte97B740): the tile, or the low-corner half of
    a three-corners-up tile."""
    tri = {1: ((0, 0), (32, 32), (32, 0)), 2: ((0, 0), (32, 32), (0, 32)), 3: ((0, 32), (32, 0), (0, 0)),
           4: ((0, 32), (32, 0), (32, 32))}
    if offset == 0:
        return footprint((0, 0, 0, 0))
    return polygon_pixels([project(x, y, 0) for x, y in tri[offset]])


class WaterTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.gfx = g1_open.default_set()
        palette = zoo_palette.standard_palette()
        cls.index_of = {rgb: i for i, rgb in enumerate(palette)}

    def test_water_masks_cover_their_shape_exactly(self):
        for offset in range(5):
            got = set(self.gfx.g1_pixels(WATER_MASK + offset))
            want = water_shape(offset)
            self.assertEqual((sorted(got - want)[:4], sorted(want - got)[:4]), ([], []), "mask %d" % offset)

    def test_water_masks_index_rows_of_the_engine_water_blend_table(self):
        # The mask is drawn blended through paletteWater: the result is table[(src - 1) * 256 + dst], so every
        # mask index must name one of the table's rows (resources/palettes/map_base/palette_map_water.png).
        _, table_rows, _, _ = zoo_common.read_png_indexed(WATER_BLEND_TABLE)
        valid = set(range(1, table_rows + 1))
        for offset in range(5):
            indices = {self.index_of[rgba[:3]] for rgba in self.gfx.g1_pixels(WATER_MASK + offset).values()}
            self.assertEqual(indices - valid, set(), "mask %d" % offset)

    def test_water_overlays_animate_and_stay_inside_the_water(self):
        for offset in range(5):
            pixels = self.gfx.g1_pixels(WATER_OVERLAY + offset)
            shape = water_shape(offset)
            label = "overlay %d" % offset
            self.assertEqual(set(pixels) - shape, set(), label)
            indices = [self.index_of[rgba[:3]] for rgba in pixels.values()]
            self.assertEqual(set(indices) - WATER_ANIMATED, set(), label)
            share = len(pixels) / len(shape)
            self.assertTrue(0.08 <= share <= 0.35, "%s covers %.2f of the water" % (label, share))
            self.assertTrue(set(indices) & set(range(230, 235)) and set(indices) & set(range(235, 240)), label)


# --- Coherence with the M10 art (M15 step 12, D-2519). -----------------------------------------------------------
WORLD_SHEETS = ("sheets/terrain.png", "sheets/edges.png", "sheets/path.png", "sheets/scenery.png", "sheets/peeps.png",
                "sheets/rides.png",
                "sheets/smoothing.png")
GROUND_SHEETS = ("sheets/terrain.png", "sheets/edges.png", "sheets/path.png")
REMAP_KINDS = {"primaryRemap", "secondaryRemap"}
# A species' signature colour (the macaw's scarlet, the kookaburra's sky-blue patch, M21c, D-3124; the red panda's rust
# coat and the tiger's orange, both on the orange ramp 14) is a species accent, not a ramp the ground should be drawn
# from, so those animals stay out of the world-ramp set the ground is held to.
SPECIES_ACCENT_ASSETS = ("scarlet_macaw", "kookaburra", "red_panda", "tiger")
ENGINE_INDEX_SPRITES = ("mask.", "water.")   # masks and water carry indices the engine defines (D-2511, D-2512)


class CoherenceTests(unittest.TestCase):
    """The open world art is drawn from the M10 objects' palette ramps and sits in their brightness band, so a park
    reads as one style. The UI sheet is chrome, not world art, and keeps its accent ramps."""

    @classmethod
    def setUpClass(cls):
        cls.m10_ramps, lumas = set(), []
        for sprite_set in art_guards.all_sprite_sets():
            if sprite_set.asset in SPECIES_ACCENT_ASSETS:
                continue
            for view in sprite_set.views:
                for index in view.pixels.values():
                    cls.m10_ramps.add(art_guards.ramp_of(index))
                    if sprite_set.kind == "scenery" and zoo_palette.index_type(index) == "normal":
                        lumas.append(art_guards.luma_of(index))
        lumas.sort()
        cls.m10_band = (lumas[len(lumas) // 10], lumas[len(lumas) * 9 // 10])
        cls.gfx = g1_open.default_set()
        cls.index_of = {rgb: i for i, rgb in enumerate(zoo_palette.standard_palette())}

    def sprite_indices(self, sheets):
        for name, rec in self.gfx.manifest["sprites"].items():
            if rec["sheet"] in sheets:
                yield name, [self.index_of[rgba[:3]] for rgba in self.gfx.pixels(name).values()]

    def test_world_sprites_use_only_m10_ramps(self):
        allowed = (self.m10_ramps - {"special"}) | REMAP_KINDS
        offenders = {}
        for name, indices in self.sprite_indices(WORLD_SHEETS):
            extra = {art_guards.ramp_of(i) for i in indices} - allowed
            if name.startswith(ENGINE_INDEX_SPRITES):
                extra -= {"special"} | {art_guards.ramp_of(i) for i in WATER_ANIMATED}
            if extra:
                offenders[name] = sorted(map(str, extra))
        self.assertEqual(offenders, {}, "ramps outside the M10 set %s" % sorted(map(str, allowed)))

    def test_generator_world_ramps_are_the_m10_ramps(self):
        self.assertEqual(set(palette.WORLD_RAMPS), {r for r in self.m10_ramps if isinstance(r, int)})

    def test_ground_sits_in_the_m10_brightness_band(self):
        low, high = self.m10_band
        for sheet in GROUND_SHEETS:
            lumas = sorted(art_guards.luma_of(i) for _, indices in self.sprite_indices((sheet,)) for i in indices
                           if zoo_palette.index_type(i) == "normal")
            median = lumas[len(lumas) // 2]
            self.assertTrue(low <= median <= high, "%s median luma %.1f outside %.1f..%.1f" % (sheet, median, low, high))


if __name__ == "__main__":
    unittest.main()
