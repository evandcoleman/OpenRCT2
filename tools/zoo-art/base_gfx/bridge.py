"""Box supports and decks of elevated paths: rct2.footpath_railings.wood bridgeImage + 0..58 (TARMAC.DAT[109..167]).

WoodenSupports.cpp PathBoxSupportsPaintSetup stacks pieces under an elevated path from the ground (rounded up to a
16 z step) to the path, each painted at the tile origin and the height it starts at:
  + word_97B3C4[slope] (+ 24 for nwSe)  the base piece shaped to a sloped ground, up to 16 above its anchor;
                                        steep slopes (14..17) take a second piece at + 4, anchored 16 higher;
  + 22 / + 23 (+ 24 for nwSe)           a full (32 z) / half (16 z) piece; + 48 a flat sill (2 z) on scenery.
The support is a timber bent across the path at the tile centre (neSw: the path runs along x, so the bent stands
on x = 16; nwSe on y = 16): two legs, a cap beam and, where there is room, an X brace.
Paint.Path.cpp PathPaintBoxSupport draws a deck instead of the path surface over supports: + 49 / + 50 flat (neSw /
nwSe), + 51 + direction sloped, and + 55 + direction the wedge between the flat support top and the sloped deck.
A deck is the whole tile plate in the path's tarmac with a wooden stringer under the sides along the path.
"""
from . import path, raster, solid, terrain

Z_STEP = 16
LEGS = {"neSw": ((16, 6), (16, 26)), "nwSe": ((6, 16), (26, 16))}
ORIENTATION = {"neSw": 0, "nwSe": 24}
LEG_HALF = 1.0
CAP_Z = 3.0
CAP_SPAN = (4.0, 28.0)
BRACE_MIN = 8.0          # z of open leg needed for an X brace
STRINGER_Z = 3.0
# word_97B3C4 (WoodenSupports.cpp): support slope image by tile slope; 14..17 are the steep (diagonal) slopes.
WORD_97B3C4 = [0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0, 0, 0, 0, 0, 0, 0, 0, 14, 0, 0, 0, 17, 0, 16, 15, 0]
STEEP = (14, 15, 16, 17)
BYTE97B444 = [0, 2, 1, 3, 8, 10, 9, 11, 4, 6, 5, 7, 12, 14, 13, 15, 0, 0, 0, 0, 0, 0, 0, 17, 0, 0, 0, 16, 0, 18, 15, 0]
SLOPE_HEIGHTS = {**terrain.SLOPE_HEIGHTS, 30: (2, 1, 0, 1)}
# path slope direction -> corner heights (top, right, bottom, left): x = 0, y = 32, x = 32, y = 0 edge up
DECK_SLOPES = {0: (1, 1, 0, 0), 1: (0, 1, 1, 0), 2: (0, 0, 1, 1), 3: (1, 0, 0, 1)}
SLOPE_AXIS = {0: "x", 1: "y", 2: "x", 3: "y"}


def ground(slope):
    """z of the ground at world (x, y) of a tile of `slope`, through the engine's fold of that tile."""
    h = dict(zip(terrain.ORDER, SLOPE_HEIGHTS[slope]))

    def z(x, y):
        for tri, _level in terrain.triangles(BYTE97B444[slope]):
            (ax, ay), (bx, by), (cx, cy) = [terrain.CORNERS[n] for n in tri]
            det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            l1 = ((by - cy) * (x - cx) + (cx - bx) * (y - cy)) / det
            l2 = ((cy - ay) * (x - cx) + (ax - cx) * (y - cy)) / det
            l3 = 1 - l1 - l2
            if min(l1, l2, l3) >= -1e-9:
                return Z_STEP * (l1 * h[tri[0]] + l2 * h[tri[1]] + l3 * h[tri[2]])
        raise ValueError((slope, x, y))
    return z


def _across(name, u0, u1, v0, v1):
    """Box bounds for u0..u1 along the bent (across the path) and v0..v1 through it."""
    return (v0, v1, u0, u1) if name == "neSw" else (u0, u1, v0, v1)


def render_piece(name, ground_z, top):
    """One support piece from the ground (never below 0, the piece below fills that) up to `top`."""
    sprite = raster.Sprite()
    feet = []
    for lx, ly in LEGS[name]:
        foot = max(0.0, ground_z(lx, ly))
        if foot < top - 2:
            # the leg's foot follows the ground under it, so it neither floats nor pokes through the slope
            solid.box(sprite, lx - LEG_HALF, lx + LEG_HALF, ly - LEG_HALF, ly + LEG_HALF,
                      lambda x, y: min(top - CAP_Z, max(0.0, ground_z(x, y))), solid.flat(top - CAP_Z), seed=21)
            feet.append(foot)
    if len(feet) == 2 and top - CAP_Z - max(feet) >= BRACE_MIN:
        lo, hi = max(feet) + 1.0, top - CAP_Z - 1.0
        u0, u1 = 7.0, 25.0
        for rising in (True, False):
            def z_of(x, y, dz, rising=rising):
                u = y if name == "neSw" else x
                t = (u - u0) / (u1 - u0)
                return lo + (hi - lo - 2.0) * (t if rising else 1 - t) + dz
            solid.box(sprite, *_across(name, u0, u1, 17.0, 17.6), lambda x, y: z_of(x, y, 0),
                      lambda x, y: z_of(x, y, 2.0), seed=23)
    solid.box(sprite, *_across(name, CAP_SPAN[0], CAP_SPAN[1], 16 - LEG_HALF, 16 + LEG_HALF),
              solid.flat(top - CAP_Z), solid.flat(top), seed=25)
    return raster.align_x(sprite.crop(), 0)


def render_sill():
    sprite = raster.Sprite()
    for name in ("nwSe", "neSw"):
        solid.box(sprite, *_across(name, CAP_SPAN[0], CAP_SPAN[1], 16 - LEG_HALF, 16 + LEG_HALF), solid.flat(0),
                  solid.flat(2), seed=27)
    return raster.align_x(sprite.crop(), 0)


def _plate_z(corners):
    h = dict(zip(terrain.ORDER, corners))
    # planar for every deck: z = top + x/32 (left - top) + y/32 (right - top)
    return lambda x, y: Z_STEP * (h["top"] + x / 32.0 * (h["left"] - h["top"]) + y / 32.0 * (h["right"] - h["top"]))


def render_deck(corners, along):
    """The tile plate in tarmac with a stringer under the visible side that runs along the path (`along`)."""
    sprite = raster.Sprite()
    z_of = _plate_z(corners)
    path._paint_rect(sprite, (0, 0, 32, 32), z_of)
    path._outline(sprite)
    under = raster.Sprite()
    lower = lambda x, y: z_of(x, y) - STRINGER_Z   # noqa: E731
    if along == "x":
        solid.box(under, 0, 32, 31, 32, lower, z_of, seed=29)
    else:
        solid.box(under, 31, 32, 0, 32, lower, z_of, seed=29)
    for py in range(sprite.h):
        for px in range(sprite.w):
            if sprite.px[py][px] is None and under.px[py][px] is not None:
                sprite.px[py][px] = under.px[py][px]
    return raster.align_x(sprite.crop(), 0)


def render_transition(direction):
    """The timber wedge between the flat top of the supports and the sloped deck: its two front faces."""
    sprite = raster.Sprite()
    z_of = _plate_z(DECK_SLOPES[direction])
    for (x0, y0), (x1, y1), shade in (((0, 32), (32, 32), "y"), ((32, 0), (32, 32), "x")):
        if z_of(x0, y0) or z_of(x1, y1):
            pts = [raster.project(x0, y0, 0), raster.project(x1, y1, 0), raster.project(x1, y1, z_of(x1, y1)),
                   raster.project(x0, y0, z_of(x0, y0))]
            sprite.fill_quad(pts, solid.WOOD[shade][1])
    return raster.align_x(sprite.crop(), 0)


def images():
    """{bridge image offset 0..58: sprite}."""
    out = {}
    for name, base in ORIENTATION.items():
        for slope in list(range(1, 15)) + [23, 27, 29, 30]:
            idx = WORD_97B3C4[slope]
            g = ground(slope)
            out[base + idx] = render_piece(name, g, 16.0)
            if idx in STEEP:
                out[base + idx + 4] = render_piece(name, lambda x, y, g=g: g(x, y) - 16.0, 16.0)
        out[base + 22] = render_piece(name, solid.flat(0), 32.0)
        out[base + 23] = render_piece(name, solid.flat(0), 16.0)
    out[48] = render_sill()
    out[49] = render_deck((0, 0, 0, 0), "x")
    out[50] = render_deck((0, 0, 0, 0), "y")
    for direction, corners in DECK_SLOPES.items():
        out[51 + direction] = render_deck(corners, SLOPE_AXIS[direction])
        out[55 + direction] = render_transition(direction)
    return out
