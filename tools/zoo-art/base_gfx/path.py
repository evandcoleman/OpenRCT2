"""Footpath surface sprites for rct2.footpath_surface.tarmac (`$RCT2:OBJDATA/TARMAC.DAT[0..50]`).

Paint.Path.cpp: the surface image is `surface.image + kPathEdgesAndCornersToSurfaceImageIndexOffset[edges |
corners << 4]` (flat; offsets 0..15 by connected edges, 20..50 with corner fills) or `+ 16 + slopeDirection`
(sloped). Edges bit 0..3 = -x, +y, +x, -y (kPathBoundingBoxes: the plate is [3,29]^2 and each connected edge
extends it to 0 / 32); corner bit 0..3 = (-x,+y), (+y,+x), (+x,-y), (-y,-x), a 3x3 square filling the gap
(corner fence posts at (0,27), (27,27), (27,0), (0,0), Paint.Path.cpp:239-343). Painted at the tile origin
and the path's base z.
"""
from . import palette, raster

PLATE_MIN, PLATE_MAX, TILE = 3, 29, 32
Z_STEP = 16

# kPathEdgesAndCornersToSurfaceImageIndexOffset, copied from Paint.Path.cpp:55.
TABLE = [
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 20, 4, 5, 6, 22, 8, 9, 10, 26, 12, 13, 14, 36,
    0, 1, 2, 3, 4, 5, 21, 23, 8, 9, 10, 11, 12, 13, 33, 37, 0, 1, 2, 3, 4, 5, 6, 24, 8, 9, 10, 11, 12, 13, 14, 38,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 29, 30, 34, 39, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 40,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 35, 41, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 42,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 25, 10, 27, 12, 31, 14, 43, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 28, 12, 13, 14, 44,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 45, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 46,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 32, 14, 47, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 48,
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 49, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 50,
]

SURFACE = palette.ramp((92, 92, 100), (108, 108, 116), (124, 124, 132))
EDGE = palette.nearest_world((62, 62, 70))

# Image offset -> first (edges | corners << 4) that selects it.
OFFSET_TO_KEY = {}
for _key, _offset in enumerate(TABLE):
    OFFSET_TO_KEY.setdefault(_offset, _key)

# edge bit -> rectangle (x0, y0, x1, y1) it adds beyond the plate
EDGE_RECTS = {
    0: (0, PLATE_MIN, PLATE_MIN, PLATE_MAX),        # -x
    1: (PLATE_MIN, PLATE_MAX, PLATE_MAX, TILE),     # +y
    2: (PLATE_MAX, PLATE_MIN, TILE, PLATE_MAX),     # +x
    3: (PLATE_MIN, 0, PLATE_MAX, PLATE_MIN),        # -y
}
CORNER_RECTS = {
    0: (0, PLATE_MAX, PLATE_MIN, TILE),
    1: (PLATE_MAX, PLATE_MAX, TILE, TILE),
    2: (PLATE_MAX, 0, TILE, PLATE_MIN),
    3: (0, 0, PLATE_MIN, PLATE_MIN),
}


def _rects(key):
    edges, corners = key & 0xF, key >> 4
    rects = [(PLATE_MIN, PLATE_MIN, PLATE_MAX, PLATE_MAX)]
    rects += [EDGE_RECTS[b] for b in range(4) if edges >> b & 1]
    rects += [CORNER_RECTS[b] for b in range(4) if corners >> b & 1]
    return rects


def _paint_rect(sprite, rect, z_of):
    x0, y0, x1, y1 = rect
    pts = [raster.project(x, y, z_of(x, y)) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]

    def colour(sx, sy, _bary):
        noise = raster.hash2(sx, sy, 77)
        return SURFACE[1 if noise > 0.12 else (0 if noise > 0.05 else 2)]

    sprite.fill_quad(pts, colour)


def _outline(sprite):
    """Darken pixels whose screen neighbours (left/right/up/down) are empty: a one pixel kerb."""
    marks = []
    for y in range(sprite.h):
        for x in range(sprite.w):
            if sprite.px[y][x] is None:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if not (0 <= nx < sprite.w and 0 <= ny < sprite.h) or sprite.px[ny][nx] is None:
                    marks.append((x, y))
                    break
    for x, y in marks:
        sprite.px[y][x] = EDGE


CONTINUE = 2  # world units painted past a side that meets the tile edge, so the kerb pass sees the path carry on


def _continued(rect):
    """rect stretched past every side on the tile boundary: that side joins the next tile's path."""
    x0, y0, x1, y1 = rect
    return (x0 - CONTINUE if x0 == 0 else x0, y0 - CONTINUE if y0 == 0 else y0,
            x1 + CONTINUE if x1 == TILE else x1, y1 + CONTINUE if y1 == TILE else y1)


def _surface(rects, z_of):
    """The tile's own pixels, kerbed only where the path ends: the kerb is traced on the path as it continues into
    connected tiles, then cut back to the tile."""
    wide, own = raster.Sprite(), raster.Sprite()
    for rect in rects:
        _paint_rect(wide, _continued(rect), z_of)
        _paint_rect(own, rect, z_of)
    _outline(wide)
    for y, row in enumerate(own.px):
        for x, value in enumerate(row):
            if value is not None:
                row[x] = wide.px[y][x]
    return own


# Slope direction -> (axis, side rising by one step): kPathSlopeToLandSlope = SW, NW, NE, SE side up =
# x = 0, y = 32, x = 32, y = 0 edge raised (SlopeRelativeCornerHeights).
SLOPE_RISE = {0: ("x", 0), 1: ("y", TILE), 2: ("x", TILE), 3: ("y", 0)}


def render(offset):
    if 16 <= offset <= 19:
        axis, high = SLOPE_RISE[offset - 16]

        def z_of(x, y):
            along = x if axis == "x" else y
            return Z_STEP * (1 - abs(along - high) / TILE)

        # the plate is long along the slope axis
        rects = [(0, PLATE_MIN, TILE, PLATE_MAX) if axis == "x" else (PLATE_MIN, 0, PLATE_MAX, TILE)]
    else:
        rects, z_of = _rects(OFFSET_TO_KEY[offset]), lambda x, y: 0
    return _surface(rects, z_of).crop()
