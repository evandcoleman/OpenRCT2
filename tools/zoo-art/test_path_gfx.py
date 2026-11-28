"""Guards for the open footpath railings and box supports (M15 step 6, D-2513).

rct2.footpath_railings.wood takes images [LGX preview] + TARMAC.DAT[73..167]: railingsImage is TARMAC.DAT[73] and
bridgeImage TARMAC.DAT[109] (FootpathRailingsObject: railingsImage = base + 1, bridgeImage = base + 37). Every
check compares a sprite against ground truth from the paint calls: the line or point it is painted on, the tile
footprint and the terrain height under it. Never one sprite against another.
"""
import math
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import g1_open  # noqa: E402
from test_base_gfx import (ROOT, SLOPE_CPP, SURFACE_CPP, Z_STEP, cpp_table, edge_levels, footprint,  # noqa: E402
                           polygon_pixels, project)

TARMAC = "TARMAC.DAT"
RAILINGS, BRIDGE = 73, 109
QUEUE = range(87, 109)                 # railingsImage + 14..35: queue rails and banners, out of scope (D-2505)
WOODEN_CPP = os.path.join(ROOT, "src", "openrct2", "paint", "support", "WoodenSupports.cpp")

RAIL_TOP = 12        # z: the railing stays this low above the path (bbox z + 2 .. + 9 in the paint calls)
THICK = 1.0          # world units a rail or post may stand off its line
TOL = 1              # px: exact meets

# PathPaintFencesAndQueueBannersNonQueue: image -> (axis the rail runs along, start, end), relative to the paint
# offset. Rails on y-runs paint at (4,0) / (28,0), x-runs at (0,4) / (0,28); a rail that stops short ends on the
# line of the rail across it (x or y = 4 / 28), so an L of two rails meets at a point.
RAILS = {0: ("y", 0, 32), 1: ("x", 0, 32), 2: ("y", 0, 28), 3: ("x", 0, 28), 4: ("y", 4, 32), 5: ("x", 4, 32)}
# PathPaintSlopedFences: image -> (axis, the end that is one step up). Slope direction 0..3 raises x = 0, y = 32,
# x = 32, y = 0 (kPathSlopeToLandSlope); direction 0 paints image 8, 1 -> 7, 2 -> 9, 3 -> 6.
SLOPED = {6: ("y", 0), 7: ("y", 32), 8: ("x", 0), 9: ("x", 32)}
# Corner posts, painted at the tile origin: the point where the two rail lines of that corner cross.
POSTS = {10: (4, 4), 11: (4, 28), 12: (28, 28), 13: (28, 4)}

# PathBoxSupportsPaintSetup: bridgeImage + offset. Slope pieces at + word_97B3C4[slope] (+ 24 for nwSe), the steep
# upper half at + 4 more; Full + 22, Half + 23 (+ 24 for nwSe); Flat + 48. PathPaintBoxSupport: flat decks + 49 / + 50
# (neSw / nwSe), sloped decks + 51 + direction; slope transitions + 55 + direction.
ORIENTATION = {"neSw": 0, "nwSe": 24}
STEEP = {14, 15, 16, 17}
DECK_FASCIA = 4      # z: a deck may hang this far below the path surface
SLOPE_CORNERS = {0: (1, 1, 0, 0), 1: (0, 1, 1, 0), 2: (0, 0, 1, 1), 3: (1, 0, 0, 1)}   # (top, right, bottom, left)
CORNER_XY = ((0, 0), (0, 32), (32, 32), (32, 0))


def pixels(index):
    return g1_open.default_set().objdata_pixels(TARMAC, index)


def hull(points):
    """Convex hull (monotone chain) of screen points, counter-clockwise."""
    pts = sorted(set(points))

    def half(seq):
        out = []
        for p in seq:
            while len(out) >= 2 and ((out[-1][0] - out[-2][0]) * (p[1] - out[-2][1])
                                     - (out[-1][1] - out[-2][1]) * (p[0] - out[-2][0])) <= 0:
                out.pop()
            out.append(p)
        return out
    lower, upper = half(pts), half(reversed(pts))
    return lower[:-1] + upper[:-1]


def solid_pixels(corners3d):
    """Pixels inside the projection of a convex solid given by its corners (world x, y, z)."""
    return polygon_pixels(hull([project(*c) for c in corners3d]))


def rail_line(axis, u, z=0.0, across=0.0):
    """The point `u` along a run on `axis`, `across` off the paint offset's line (a zoo wall stands 1 unit in)."""
    return (across, u, z) if axis == "y" else (u, across, z)


def slope_z(axis, high, u):
    return Z_STEP * (1 - abs(u - high) / 32.0)


def rail_envelope(axis, a, b, base, top=RAIL_TOP, across=0.0, thick=THICK):
    """The sheared box around the line a..b (`thick` either side, `top` high): its base continues the run's slope."""
    def line_z(u):
        return base(a) + (base(b) - base(a)) * (u - a) / (b - a)
    pts = []
    for u in (a - thick, b + thick):
        for v in (-thick, thick):
            for dz in (0, top):
                x, y, _ = rail_line(axis, u, 0.0, across)
                x, y = (x + v, y) if axis == "y" else (x, y + v)
                pts.append((x, y, line_z(u) + dz))
    return solid_pixels(pts)


def columns(px):
    out = {}
    for x, y in px:
        lo, hi = out.get(x, (y, y))
        out[x] = (min(lo, y), max(hi, y))
    return out


def ground_z(slope, x, y):
    """Terrain height (z) at world (x, y) of a tile of `slope`, through the triangle the engine folds it into."""
    heights = cpp_table(SLOPE_CPP, "kSlopeRelativeCornerHeights")[slope * 4:slope * 4 + 4]
    levels = edge_levels()[cpp_table(SURFACE_CPP, "Byte97B444")[slope]]
    h = dict(zip(("top", "right", "bottom", "left"), heights))
    xy = dict(zip(("top", "right", "bottom", "left"), CORNER_XY))
    if levels["TL"] == levels["TR"] and levels["BL"] == levels["BR"]:
        tris = (("right", "left", "top"), ("right", "left", "bottom"))
    else:
        tris = (("top", "bottom", "left"), ("top", "bottom", "right"))
    for tri in tris:
        (ax, ay), (bx, by), (cx, cy) = [xy[n] for n in tri]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        l1 = ((by - cy) * (x - cx) + (cx - bx) * (y - cy)) / det
        l2 = ((cy - ay) * (x - cx) + (ax - cx) * (y - cy)) / det
        l3 = 1 - l1 - l2
        if min(l1, l2, l3) >= -1e-9:
            return Z_STEP * (l1 * h[tri[0]] + l2 * h[tri[1]] + l3 * h[tri[2]])
    raise ValueError((slope, x, y))


def slope_pieces():
    """bridge offset -> (orientation, slope, z band low, z band high) for every support slope piece."""
    table = cpp_table(WOODEN_CPP, "word_97B3C4")
    out = {}
    for slope in list(range(1, 15)) + [23, 27, 29, 30]:
        idx = table[slope]
        for name, base in ORIENTATION.items():
            if idx in STEEP:
                out[base + idx] = (name, slope, 0, 16)
                out[base + idx + 4] = (name, slope, 16, 32)
            else:
                out[base + idx] = (name, slope, 0, 16)
    return out


def check_line(test, px, label, axis, a, b, base, top=RAIL_TOP, across=0.0, thick=THICK, foot_across=None):
    """A fence-like sprite on a line: inside its envelope, reaching both ends, no gaps, standing on `base`. Its feet
    are measured `foot_across` off the paint offset's line (default: on its own line)."""
    foot_across = across if foot_across is None else foot_across
    test.assertTrue(px, label)
    outside = px - rail_envelope(axis, a, b, base, top, across, thick)
    test.assertEqual(sorted(outside)[:4], [], label + " leaves its line")
    cols = columns(px)
    lo, hi = sorted(project(*rail_line(axis, u, 0.0, across))[0] for u in (a, b))
    # it reaches each end of its line to 1 px; a part's own thickness may overhang the end by `thick` px more
    test.assertTrue(lo - TOL - thick <= min(cols) <= lo + TOL, "%s start: column %d for %.1f" % (label, min(cols), lo))
    test.assertTrue(hi - TOL <= max(cols) + 1 <= hi + TOL + thick, "%s end: column %d for %.1f" % (label, max(cols), hi))
    test.assertEqual(set(range(min(cols), max(cols) + 1)) - set(cols), set(), label + " has a gap")
    # the feet: it stands on its base at both ends, a column in from its ends (a part overhanging the end by more than
    # a pixel, like an aviary net's canopy, is not a foot)
    for c in (max(min(cols), math.floor(lo) - 1) + 1, min(max(cols), math.ceil(hi)) - 1):
        u = c + 0.5 + foot_across if axis == "y" else foot_across - (c + 0.5)
        u = min(max(u, a), b)
        foot = project(*rail_line(axis, u, base(u), foot_across))[1]
        test.assertLessEqual(abs(cols[c][1] + 1 - foot), TOL + 0.5, "%s foot at column %d" % (label, c))


class RailTests(unittest.TestCase):
    def check_rail(self, index, axis, a, b, base):
        check_line(self, set(pixels(RAILINGS + index)), "rail image %d" % index, axis, a, b, base)

    def test_flat_rails_run_their_line_and_stand_on_the_path(self):
        for index, (axis, a, b) in RAILS.items():
            self.check_rail(index, axis, a, b, lambda u: 0.0)

    def test_sloped_rails_follow_the_path_slope(self):
        for index, (axis, high) in SLOPED.items():
            self.check_rail(index, axis, 0, 32, lambda u, axis=axis, high=high: slope_z(axis, high, u))

    def test_corner_posts_stand_on_their_corner(self):
        for index, (x, y) in POSTS.items():
            px = set(pixels(RAILINGS + index))
            label = "post image %d" % index
            box = [(x + dx, y + dy, z) for dx in (-THICK, THICK) for dy in (-THICK, THICK) for z in (0, RAIL_TOP)]
            self.assertTrue(px, label)
            self.assertEqual(sorted(px - solid_pixels(box))[:4], [], label + " off its corner")
            sx, sy = project(x, y, 0)
            self.assertLessEqual(abs(max(p[1] for p in px) + 1 - sy), TOL + 0.5, label + " foot")
            self.assertIn(int(sx // 1), {p[0] for p in px}, label + " misses its corner column")


LEGS = {"neSw": ((16, 6), (16, 26)), "nwSe": ((6, 16), (26, 16))}   # a bent across the path at the tile centre
LEG_HALF = 1.0       # world units: a leg is 2 x 2


def check_support(test, px, label, ground, hi, orientations):
    """A support piece fills its tile column from the ground (never below its anchor plane where the ground is lower:
    the piece under it fills that) up to `hi`; each leg of its bent meets both planes. `px`: its screen pixels."""
    px = set(px)
    test.assertTrue(px, label)
    floor = min(0.0, min(ground(x, y) for x, y in CORNER_XY))
    box = [(x, y, z) for x, y in CORNER_XY for z in (max(floor, min(ground(x, y), hi)), hi)]
    test.assertEqual(sorted(px - solid_pixels(box))[:4], [], label + " leaves its tile column")
    cols = columns(px)
    flat = all(ground(x, y) == 0 for x, y in CORNER_XY)
    for name in orientations:
        for x, y in LEGS[name]:
            foot_z = max(0.0, ground(x, y))
            if foot_z >= hi - 2:
                continue
            column = int(project(x, y, 0)[0] // 1)
            test.assertIn(column, cols, "%s: no leg at %r" % (label, (x, y)))
            # the leg's own rows in its centre column: its top edge is the back corner of a leg LEG_HALF wide at
            # `hi`, its foot the front corner on the ground
            want_top = project(x, y, hi)[1] - LEG_HALF
            want_foot = project(x, y, foot_z)[1] + LEG_HALF
            rows = sorted(r for c, r in px if c == column and want_top - 3 <= r <= want_foot + 3)
            test.assertTrue(rows, "%s: no leg at %r" % (label, (x, y)))
            test.assertLessEqual(abs(rows[0] - want_top), TOL, "%s: leg %r top" % (label, (x, y)))
            test.assertLessEqual(abs(rows[-1] + 1 - want_foot), TOL if flat else TOL + 1,
                                 "%s: leg %r foot" % (label, (x, y)))
            test.assertEqual(len(rows), rows[-1] - rows[0] + 1, "%s: leg %r has a gap" % (label, (x, y)))


class SupportTests(unittest.TestCase):
    def check_support(self, offset, label, ground, hi, orientations):
        check_support(self, pixels(BRIDGE + offset), label, ground, hi, orientations)

    def test_full_and_half_supports_stack_from_their_base_to_their_top(self):
        for name, base in ORIENTATION.items():
            for offset, height in ((22, 32), (23, 16)):
                self.check_support(base + offset, "%s %d" % (name, offset), lambda x, y: 0.0, height, (name,))

    def test_slope_pieces_stand_on_the_ground_and_reach_the_flat_top(self):
        for offset, (name, slope, lo, hi) in sorted(slope_pieces().items()):
            def ground(x, y, slope=slope, lo=lo):
                return ground_z(slope, x, y) - lo
            self.check_support(offset, "%s slope %d (%d..%d)" % (name, slope, lo, hi), ground, hi - lo, (name,))

    def test_flat_base_is_a_sill_under_both_bents(self):
        self.check_support(48, "flat base", lambda x, y: 0.0, 2, tuple(LEGS))


class DeckTests(unittest.TestCase):
    def check_deck(self, offset, corners, label):
        px = set(pixels(BRIDGE + offset))
        plate = footprint(corners)
        self.assertEqual(sorted(plate - px)[:4], [], label + " leaves part of the path plate open")
        heights = [h * Z_STEP for h in corners]
        box = [(x, y, z + dz) for (x, y), z in zip(CORNER_XY, heights) for dz in (0, -DECK_FASCIA)]
        self.assertEqual(sorted(px - solid_pixels(box))[:4], [], label + " leaves the deck slab")
        above = {x: min(y for (cx, y) in plate if cx == x) for x, _ in plate}
        self.assertEqual([p for p in px if p[0] in above and p[1] < above[p[0]]][:4], [], label + " rises above")

    def test_flat_decks_cover_the_tile_plate(self):
        for offset in (49, 50):
            self.check_deck(offset, (0, 0, 0, 0), "deck %d" % offset)

    def test_sloped_decks_cover_the_sloped_plate(self):
        for direction, corners in SLOPE_CORNERS.items():
            self.check_deck(51 + direction, corners, "sloped deck %d" % direction)

    def test_slope_transitions_fill_under_the_sloped_deck(self):
        for direction, corners in SLOPE_CORNERS.items():
            px = set(pixels(BRIDGE + 55 + direction))
            label = "transition %d" % direction
            self.assertTrue(px, label)
            wedge = [(x, y, z) for (x, y), h in zip(CORNER_XY, corners) for z in {0, h * Z_STEP}]
            self.assertEqual(sorted(px - solid_pixels(wedge))[:4], [], label + " leaves the wedge")
            # the wedge's front faces (x = 32 and y = 32) are on screen in full
            front = set()
            for (x0, y0), (x1, y1), h0, h1 in (((0, 32), (32, 32), corners[1], corners[2]),
                                               ((32, 0), (32, 32), corners[3], corners[2])):
                if h0 or h1:
                    front |= solid_pixels([(x0, y0, 0), (x1, y1, 0), (x0, y0, h0 * Z_STEP), (x1, y1, h1 * Z_STEP)])
            inner = {p for p in front if all((p[0] + dx, p[1] + dy) in front for dx in (-1, 1) for dy in (-1, 1))}
            self.assertEqual(sorted(inner - px)[:4], [], label + " leaves its front face open")


class CoverageTests(unittest.TestCase):
    def test_every_railing_and_bridge_slot_is_filled_and_queues_stay_out(self):
        gfx = g1_open.default_set()
        for index in list(range(73, 87)) + list(range(109, 168)):
            self.assertIsNotNone(gfx.objdata_name(TARMAC, index), index)
            self.assertTrue(pixels(index), index)
        for index in QUEUE:
            with self.assertRaises(KeyError):
                gfx.objdata_name(TARMAC, index)


if __name__ == "__main__":
    unittest.main()
