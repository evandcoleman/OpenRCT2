"""Tile selection sprites: SPR_TERRAIN_SELECTION_CORNER (3043), _EDGE (3062), _QUARTER (3081), 19 slope shapes each.

Paint.Surface.cpp:1100-1200 paints `SPR_TERRAIN_SELECTION_* + Byte97B444[surfaceShape]` at the tile origin (world 0,0 at
the tile's base z) with a filter palette. The palettes are OpenRCT2's own (resources/palettes/marker, served by
palettes.dat) and recolour 12-entry blocks of the standard palette's greys:
  block A = idx 10..21 outline (dimmed by the land markers, untouched by scenery/ride/water markers)
  block E = 58..69 -> marker 0 (screen top corner/edge), B = 22..33 -> marker 1, C = 34..45 -> 2, D = 46..57 -> 3
A marker maps its own block to the bright ramp, other blocks to the dim ramp (land) or to nothing (quarter).
Corner types use marker m = screen corner m (top, right, bottom, left); edge types use marker (m + 1) & 3 for screen
edge m (top-right, bottom-right, bottom-left, top-left); quarters use marker m for the quarter at corner m.
The sprites are the tile's surface outline projected with the slope's corner heights, so the bbox equals the grass
sprite's. Palette index within a block = 10 + brightness (ramp position), so BRIGHT picks the lightest entry.
"""
from . import raster, terrain

BLOCK_A = 10
BLOCK_OF_MARKER = (58, 22, 34, 46)  # marker 0..3 -> first index of its block
BRIGHT = 10                         # offset inside a block: ramp position 10 of 0..11
RING = 2                            # outline thickness in px
CAP = 9                             # corner marker length along the outline, px (euclidean to the vertex)
TILE = terrain.TILE
Z_STEP = terrain.Z_STEP
CORNER_XY = (terrain.CORNERS["top"], terrain.CORNERS["right"], terrain.CORNERS["bottom"], terrain.CORNERS["left"])
IMAGES = terrain.IMAGES_PER_ENTRY


def _heights(offset):
    return terrain.SLOPE_HEIGHTS[terrain.OFFSET_TO_SLOPE[offset]]


def _z_at(h, x, y):
    """Bilinear corner height at tile point (x, y); corners are top (0,0), right (0,32), bottom (32,32), left (32,0)."""
    u, v = x / TILE, y / TILE
    top, right, bottom, left = h
    return Z_STEP * (top * (1 - u) * (1 - v) + right * (1 - u) * v + bottom * u * v + left * u * (1 - v))


def _poly(h, pts):
    return [raster.project(x, y, _z_at(h, x, y)) for x, y in pts]


def _shape(h, pts):
    """Sprite with the polygon filled (marker value 1) and the pixels of its RING-wide inner outline."""
    sprite = raster.Sprite()
    sprite.fill_quad(_poly(h, pts), 1)
    filled = {(x, y) for y in range(sprite.h) for x in range(sprite.w) if sprite.px[y][x] is not None}
    if not filled:  # surface seen edge-on projects to a line: trace its outline instead
        return sprite, _trace(sprite, _poly(h, pts))
    ring = set()
    frontier = filled
    for _ in range(RING):
        edge = {(x, y) for (x, y) in frontier
                if any((x + dx, y + dy) not in frontier for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))}
        ring |= edge
        frontier = frontier - edge
    for x, y in filled - ring:  # the fill only located the outline: leave the interior transparent
        sprite.px[y][x] = None
    return sprite, ring


def _trace(sprite, pts):
    """Pixels along the closed screen polyline `pts`, anchor-relative to sprite pixel coordinates."""
    out = set()
    for (ax, ay), (bx, by) in zip(pts, pts[1:] + pts[:1]):
        steps = int(max(abs(bx - ax), abs(by - ay))) * 2 + 1
        for i in range(steps + 1):
            t = i / steps
            x, y = int((ax + (bx - ax) * t) // 1) + sprite.ox, int((ay + (by - ay) * t) // 1) + sprite.oy
            out.add((x, y))
    return out


def _paint(sprite, pixels, index):
    for x, y in pixels:
        sprite.px[y][x] = index


def _near(sprite, ring, sx, sy, radius):
    ax, ay = sx + sprite.ox, sy + sprite.oy
    return {(x, y) for (x, y) in ring if (x - ax) ** 2 + (y - ay) ** 2 <= radius * radius}


def corner(offset):
    h = _heights(offset)
    sprite, ring = _shape(h, [(0, 0), (0, TILE), (TILE, TILE), (TILE, 0)])
    _paint(sprite, ring, BLOCK_A + BRIGHT)
    for m, (x, y) in enumerate(CORNER_XY):
        sx, sy = raster.project(x, y, _z_at(h, x, y))
        _paint(sprite, _near(sprite, ring, sx, sy, CAP), BLOCK_OF_MARKER[m] + BRIGHT)
    return sprite.crop()


# screen edge m (top-right, bottom-right, bottom-left, top-left) as tile-local corner pairs
_EDGE_CORNERS = ((0, 1), (1, 2), (2, 3), (3, 0))


def edge(offset):
    h = _heights(offset)
    sprite, ring = _shape(h, [(0, 0), (0, TILE), (TILE, TILE), (TILE, 0)])
    pts = [raster.project(x, y, _z_at(h, x, y)) for x, y in CORNER_XY]
    for m, (a, b) in enumerate(_EDGE_CORNERS):
        (ax, ay), (bx, by) = pts[a], pts[b]
        mine = set()
        for px, py in ring:
            sx, sy = px - sprite.ox + 0.5, py - sprite.oy + 0.5
            dx, dy = bx - ax, by - ay
            t = max(0.0, min(1.0, ((sx - ax) * dx + (sy - ay) * dy) / (dx * dx + dy * dy)))
            dist = ((ax + t * dx - sx) ** 2 + (ay + t * dy - sy) ** 2) ** 0.5
            others = min(_dist_to(pts, c, d, sx, sy) for c, d in _EDGE_CORNERS if (c, d) != (a, b))
            if dist <= others:
                mine.add((px, py))
        _paint(sprite, mine, BLOCK_OF_MARKER[(m + 1) & 3] + BRIGHT)
    return sprite.crop()


def _dist_to(pts, a, b, sx, sy):
    (ax, ay), (bx, by) = pts[a], pts[b]
    dx, dy = bx - ax, by - ay
    t = max(0.0, min(1.0, ((sx - ax) * dx + (sy - ay) * dy) / (dx * dx + dy * dy)))
    return ((ax + t * dx - sx) ** 2 + (ay + t * dy - sy) ** 2) ** 0.5


_QUARTERS = (((0, 0), (0, 16), (16, 16), (16, 0)), ((0, 16), (0, 32), (16, 32), (16, 16)),
             ((16, 16), (16, 32), (32, 32), (32, 16)), ((16, 0), (16, 16), (32, 16), (32, 0)))


def quarter(offset):
    h = _heights(offset)
    sprite = raster.Sprite()
    for m, pts in enumerate(_QUARTERS):
        part, ring = _shape(h, list(pts))
        _paint(sprite, ring, BLOCK_OF_MARKER[m] + BRIGHT)
    return sprite.crop()


def render_all():
    """{name: sprite tuple} for the three selection families, 19 slope shapes each."""
    out = {}
    for name, fn in (("corner", corner), ("edge", edge), ("quarter", quarter)):
        for offset in range(IMAGES):
            out[f"sel.{name}.{offset}"] = fn(offset)
    return out
