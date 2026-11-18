"""Terrain surface sprites: one 64-wide tile per slope image offset (0..18), in several tones, per surface.

Geometry is verified against src/openrct2/paint/tile_element/Paint.Surface.cpp:
 * the surface image is `EntryBaseImageId + entry * 19 + Byte97B444[slope]`, painted at tile origin
   (world 0,0) and the tile's base z;
 * corner heights come from SlopeRelativeCornerHeights {top, right, bottom, left}, 16 z per step, where
   top = world (0,0), right = (0,32), bottom = (32,32), left = (32,0) at rotation 0;
 * each tile is two triangles, and the engine's edge-smoothing tables (EDGE_LEVELS) give the brightness level of
   the triangle along each tile edge (0 brightest, 2 flat, 5 darkest). The fold and the shading follow them, so a
   smoothing pattern of level k (PATTERN_COUNT images per surface) matches a tile face of level k (M15, D-2510).
"""
import math

from . import palette, raster

TILE = 32
Z_STEP = 16
CORNERS = {"top": (0, 0), "right": (0, TILE), "bottom": (TILE, TILE), "left": (TILE, 0)}
ORDER = ("top", "right", "bottom", "left")

# kSlopeRelativeCornerHeights (Slope.cpp), only the entries the paint code can select.
SLOPE_HEIGHTS = {
    0: (0, 0, 0, 0), 1: (0, 0, 1, 0), 2: (0, 0, 0, 1), 3: (0, 0, 1, 1), 4: (1, 0, 0, 0), 5: (1, 0, 1, 0),
    6: (1, 0, 0, 1), 7: (1, 0, 1, 1), 8: (0, 1, 0, 0), 9: (0, 1, 1, 0), 10: (0, 1, 0, 1), 11: (0, 1, 1, 1),
    12: (1, 1, 0, 0), 13: (1, 1, 1, 0), 14: (1, 1, 0, 1), 15: (1, 1, 1, 1),
    23: (1, 0, 1, 2), 27: (0, 1, 2, 1), 29: (1, 2, 1, 0),
}
# Inverse of Byte97B444 (Paint.Surface.cpp:47): image offset -> a slope value that selects it.
OFFSET_TO_SLOPE = {0: 0, 1: 2, 2: 1, 3: 3, 4: 8, 5: 10, 6: 9, 7: 11, 8: 4, 9: 6, 10: 5, 11: 7, 12: 12,
                   13: 14, 14: 13, 15: 15, 16: 27, 17: 23, 18: 29}
IMAGES_PER_ENTRY = 19

# Brightness level per image offset and tile edge (BL x = 32, BR y = 32, TL y = 0, TR x = 0), copied from
# Paint.Surface.cpp Byte97B524 (BL), Byte97B55D (BR), Byte97B537 (TL), Byte97B54A (TR).
_BL = (2, 5, 1, 4, 2, 5, 1, 2, 2, 4, 1, 2, 1, 3, 0, 3, 1, 5, 0)
_BR = (2, 2, 1, 4, 0, 0, 1, 2, 2, 4, 1, 5, 1, 3, 2, 3, 1, 5, 0)
_TL = (2, 5, 2, 4, 2, 5, 1, 1, 3, 4, 3, 2, 1, 2, 0, 3, 1, 5, 0)
_TR = (2, 2, 2, 4, 0, 0, 1, 1, 3, 4, 3, 5, 1, 2, 2, 3, 1, 5, 0)
EDGE_LEVELS = {offset: {"BL": _BL[offset], "BR": _BR[offset], "TL": _TL[offset], "TR": _TR[offset]}
               for offset in range(IMAGES_PER_ENTRY)}
FLAT_LEVEL = 2
PATTERN_COUNT = 6  # kNumSmoothingPatternImages: one flat texture per level 0..5

GREEN = palette.ramp((40, 84, 38), (52, 100, 42), (66, 118, 48), (80, 134, 54), (94, 150, 60), (110, 166, 70))
DIRT = palette.ramp((56, 40, 24), (76, 54, 30), (96, 68, 38), (116, 84, 46), (136, 100, 56))
SAND = (36, 37, 38, 39, 40, 41, 42, 43)   # palette ramp 2 (34..45), warm sand: dark to light
SAND_DAMP = (34, 35, 36, 37, 38, 39)      # the same ramp, darker: underground faces
GRID_GREEN = palette.nearest((28, 58, 28))
GRID_DIRT = palette.nearest((40, 28, 16))
GRID_SAND = 36

RAMPS = {"grass": GREEN, "dirt": DIRT, "sand": SAND, "sand_damp": SAND_DAMP}
GRIDS = {"grass": GRID_GREEN, "dirt": GRID_DIRT, "sand": GRID_SAND, "sand_damp": GRID_DIRT}


def triangles(offset):
    """The tile's two triangles as ((corner, corner, corner), level) for one image offset, folded along the
    diagonal the smoothing tables imply: equal top-left/top-right levels -> fold right-left; equal top-left/bottom-left
    levels -> fold top-bottom (a planar tile has all four equal; either fold is the same plane)."""
    lv = EDGE_LEVELS[offset]
    if lv["TL"] == lv["TR"] and lv["BL"] == lv["BR"]:
        return ((("right", "left", "top"), lv["TL"]), (("right", "left", "bottom"), lv["BL"]))
    if lv["TL"] == lv["BL"] and lv["TR"] == lv["BR"]:
        return ((("top", "bottom", "left"), lv["TL"]), (("top", "bottom", "right"), lv["TR"]))
    raise ValueError("offset %d: smoothing levels %r name no fold" % (offset, lv))


def _tone_colour(tone, wx, wy, step, px, py):
    ramp = RAMPS[tone["ramp"]]
    base = tone["base"]
    shift = 0
    stripe = tone.get("stripe")
    if stripe == "x" and int(math.floor(wx / 8)) % 2:
        shift += 1
    if stripe == "y" and int(math.floor(wy / 8)) % 2:
        shift += 1
    noise = raster.hash2(px, py, tone["seed"])
    if noise < tone["fleck"]:
        shift += 1 if noise < tone["fleck"] / 2 else -1
    index = max(0, min(len(ramp) - 1, base + shift + step))
    return ramp[index]


def render(slope_offset, tone):
    """Returns the cropped sprite tuple for one slope offset and tone."""
    slope = OFFSET_TO_SLOPE[slope_offset]
    heights = dict(zip(ORDER, SLOPE_HEIGHTS[slope]))
    vert = {name: (CORNERS[name][0], CORNERS[name][1], heights[name] * Z_STEP) for name in ORDER}
    sprite = raster.Sprite()
    for tri, level in triangles(slope_offset):
        v3 = [vert[n] for n in tri]
        step = FLAT_LEVEL - level
        screen = [raster.project(*v) for v in v3]

        def colour(sx, sy, bary, v3=v3, step=step):
            wx = sum(b * v[0] for b, v in zip(bary, v3))
            wy = sum(b * v[1] for b, v in zip(bary, v3))
            return _tone_colour(tone, wx, wy, step, sx, sy)

        sprite.fill_tri(screen, colour)
    if tone.get("grid"):
        _grid_lines(sprite, vert, GRIDS[tone["ramp"]])
    return raster.align_x(sprite.crop(), 0)  # painted at the tile origin, a multiple of 32 on screen


PATTERN_SIZE = (64, 64)  # masked draws align the pattern's top-left with the mask's: cover the largest mask


def render_pattern(level, tone):
    """A smoothing pattern: a flat texture at brightness `level`, drawn only through an edge mask (raw format)."""
    w, h = PATTERN_SIZE
    rows = []
    for y in range(h):
        # texture coordinates as if the rectangle lay on flat ground (inverse projection), so stripes run true
        rows.append([_tone_colour(tone, (2 * y - x) / 2.0, (2 * y + x) / 2.0, FLAT_LEVEL - level, x, y)
                     for x in range(w)])
    return rows, w, h, 0, 0


def _grid_lines(sprite, vert, colour):
    """One pixel line along the four tile edges (drawn at the surface, so slopes follow them)."""
    for a, b in zip(ORDER, ORDER[1:] + ORDER[:1]):
        (ax, ay), (bx, by) = raster.project(*vert[a]), raster.project(*vert[b])
        steps = int(max(abs(bx - ax), abs(by - ay))) * 2
        for i in range(steps + 1):
            t = i / steps
            sx, sy = ax + (bx - ax) * t, ay + (by - ay) * t
            px, py = int(math.floor(sx)), int(math.floor(sy))
            if sprite.get(px, py) is not None:
                sprite.rect(px, py, px + 1, py + 1, colour)


def tone(base, seed, fleck, stripe=None, ramp="grass", grid=False):
    return {"base": base, "seed": seed, "fleck": fleck, "stripe": stripe, "ramp": ramp, "grid": grid}


def sand_tones():
    """rct2.terrain_surface.sand's three entries: normal, grid, underground (TerrainSurfaceObject defaults)."""
    return {0: tone(4, 41, 0.16, ramp="sand"), 1: tone(4, 41, 0.16, ramp="sand", grid=True),
            2: tone(3, 42, 0.18, ramp="sand_damp")}


def tones():
    """Entry index (0..22) -> tone dict for rct2.terrain_surface.grass's 23 entries (see its `special` list)."""
    def grass(base, seed, fleck, stripe=None, dirt=False, grid=False):
        return tone(base, seed, fleck, stripe, "dirt" if dirt else "grass", grid)

    out = {0: grass(2, 1, 0.10), 1: grass(2, 1, 0.10, grid=True), 2: grass(1, 2, 0.14, dirt=True)}
    out[3], out[4] = grass(2, 3, 0.08, stripe="y"), grass(2, 3, 0.08, stripe="y", grid=True)
    out[5], out[6] = grass(2, 4, 0.08, stripe="x"), grass(2, 4, 0.08, stripe="x", grid=True)
    for length_block, (base, fleck) in enumerate(((2, 0.22), (1, 0.30))):  # grown, then long grass
        for variation in range(4):
            entry = 7 + length_block * 8 + variation * 2
            seed = 10 + length_block * 8 + variation
            out[entry] = grass(base, seed, fleck)
            out[entry + 1] = grass(base, seed, fleck, grid=True)
    return out


def render_icon(tone):
    """A surface object's dropdown icon (Land window, 47x36 flat button, drawn at the button's top-left)."""
    w, h = 45, 34
    rows, _, _, _, _ = render_pattern(FLAT_LEVEL, tone)
    border = RAMPS[tone["ramp"]][0]
    out = [[border if x in (0, w - 1) or y in (0, h - 1) else rows[y][x] for x in range(w)] for y in range(h)]
    return out, w, h, 1, 1
