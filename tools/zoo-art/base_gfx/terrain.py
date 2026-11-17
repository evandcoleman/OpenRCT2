"""Terrain surface sprites: one 64-wide tile per slope image offset (0..18), in several tones.

Geometry is verified against src/openrct2/paint/tile_element/Paint.Surface.cpp:
 * the surface image is `EntryBaseImageId + entry * 19 + Byte97B444[slope]`, painted at tile origin
   (world 0,0) and the tile's base z;
 * corner heights come from SlopeRelativeCornerHeights {top, right, bottom, left}, 16 z per step, where
   top = world (0,0), right = (0,32), bottom = (32,32), left = (32,0) at rotation 0.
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

LIGHT = (0.5, -0.3, 0.8)
_LEN = math.sqrt(sum(c * c for c in LIGHT))
LIGHT = tuple(c / _LEN for c in LIGHT)

GREEN = palette.ramp((40, 84, 38), (52, 100, 42), (66, 118, 48), (80, 134, 54), (94, 150, 60), (110, 166, 70))
DIRT = palette.ramp((56, 40, 24), (76, 54, 30), (96, 68, 38), (116, 84, 46), (136, 100, 56))
GRID_GREEN = palette.nearest((28, 58, 28))
GRID_DIRT = palette.nearest((40, 28, 16))


def _step(vertices):
    """Brightness step (-3..3) of a triangle from its 3D normal and the light."""
    (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = vertices
    ux, uy, uz = x1 - x0, y1 - y0, z1 - z0
    vx, vy, vz = x2 - x0, y2 - y0, z2 - z0
    nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
    length = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
    nx, ny, nz = nx / length, ny / length, nz / length
    if nz < 0:
        nx, ny, nz = -nx, -ny, -nz
    lam = nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2]
    return max(-3, min(3, round((lam - LIGHT[2]) * 7)))


def _tone_colour(tone, wx, wy, step, px, py):
    ramp = DIRT if tone["dirt"] else GREEN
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
    diag = ("right", "left") if heights["top"] + heights["bottom"] >= heights["right"] + heights["left"] else ("top", "bottom")
    others = [n for n in ORDER if n not in diag]
    for tri in ((diag[0], diag[1], others[0]), (diag[0], diag[1], others[1])):
        v3 = [vert[n] for n in tri]
        step = _step(v3)
        screen = [raster.project(*v) for v in v3]

        def colour(sx, sy, bary, v3=v3, step=step):
            wx = sum(b * v[0] for b, v in zip(bary, v3))
            wy = sum(b * v[1] for b, v in zip(bary, v3))
            return _tone_colour(tone, wx, wy, step, sx, sy)

        sprite.fill_tri(screen, colour)
    if tone.get("grid"):
        _grid_lines(sprite, vert, GRID_DIRT if tone["dirt"] else GRID_GREEN)
    return raster.align_x(sprite.crop(), 0)  # painted at the tile origin, a multiple of 32 on screen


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


def tones():
    """Entry index (0..22) -> tone dict for rct2.terrain_surface.grass's 23 entries (see its `special` list)."""
    def tone(base, seed, fleck, stripe=None, dirt=False, grid=False):
        return {"base": base, "seed": seed, "fleck": fleck, "stripe": stripe, "dirt": dirt, "grid": grid}

    out = {0: tone(2, 1, 0.10), 1: tone(2, 1, 0.10, grid=True), 2: tone(1, 2, 0.14, dirt=True)}
    out[3], out[4] = tone(2, 3, 0.08, stripe="y"), tone(2, 3, 0.08, stripe="y", grid=True)
    out[5], out[6] = tone(2, 4, 0.08, stripe="x"), tone(2, 4, 0.08, stripe="x", grid=True)
    for length_block, (base, fleck) in enumerate(((2, 0.22), (1, 0.30))):  # grown, then long grass
        for variation in range(4):
            entry = 7 + length_block * 8 + variation * 2
            seed = 10 + length_block * 8 + variation
            out[entry] = tone(base, seed, fleck)
            out[entry + 1] = tone(base, seed, fleck, grid=True)
    return out
