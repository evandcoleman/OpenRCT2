"""Wooden path railings: rct2.footpath_railings.wood railingsImage + 0..13 (TARMAC.DAT[73..86]), M15 step 6.

Paint.Path.cpp PathPaintFencesAndQueueBannersNonQueue paints a rail image twice, on both sides of the path: y-runs
at (4,0) and (28,0), x-runs at (0,4) and (0,28), at the path's height. Relative to that offset a rail runs along its
line (x = 0 or y = 0):
  0 / 1 the whole tile along y / x; 2 / 3 from 0 to 28 (the path continues at the 0 end only); 4 / 5 from 4 to 32.
A rail that stops short ends on the line of the rail across it, so the two rails of a corner meet at a point.
Sloped rails (PathPaintSlopedFences) 6..9 run the whole tile with the path's slope: 6 along y high at y = 0,
7 along y high at y = 32, 8 along x high at x = 0, 9 along x high at x = 32. Corner posts 10..13 are painted at
the tile origin and stand where the two rail lines of a corner cross: (4,4), (4,28), (28,28), (28,4).
Images 14..35 are the queue variants and banners, out of scope (D-2505).
"""
from . import raster, solid

POST_TOP = 9.0
RAIL_BANDS = ((3.0, 4.5), (7.0, 8.5))
HALF = 0.5
Z_STEP = 16

STRAIGHT = {0: ("y", 0, 32), 1: ("x", 0, 32), 2: ("y", 0, 28), 3: ("x", 0, 28), 4: ("y", 4, 32), 5: ("x", 4, 32)}
SLOPED = {6: ("y", 0), 7: ("y", 32), 8: ("x", 0), 9: ("x", 32)}
CORNER_POSTS = {10: (4, 4), 11: (4, 28), 12: (28, 28), 13: (28, 4)}


def _along(axis, u0, u1, v0, v1):
    """World box bounds for a span u0..u1 along `axis` and v0..v1 across it."""
    return (v0, v1, u0, u1) if axis == "y" else (u0, u1, v0, v1)


def render_rail(axis, a, b, base):
    """Posts at both ends and the middle, two rails between them; base(u) is the path height along the line."""
    sprite = raster.Sprite()

    def on_line(dz):
        return lambda x, y: base(y if axis == "y" else x) + dz

    for lo, hi in RAIL_BANDS:
        solid.box(sprite, *_along(axis, a, b, -HALF, HALF), on_line(lo), on_line(hi), seed=11)
    for u in (a, (a + b) / 2.0, b):
        u0, u1 = max(a - HALF, u - HALF), min(b + HALF, u + HALF)
        z0 = base(u)
        solid.box(sprite, *_along(axis, u0, u1, -HALF, HALF), solid.flat(z0), solid.flat(z0 + POST_TOP), seed=13)
    return sprite.crop()


def render_post(x, y):
    sprite = raster.Sprite()
    solid.box(sprite, x - 0.75, x + 0.75, y - 0.75, y + 0.75, solid.flat(0), solid.flat(POST_TOP + 1), seed=17)
    return sprite.crop()


def slope_base(high):
    return lambda u: Z_STEP * (1 - abs(u - high) / 32.0)


def images():
    """{image offset 0..13: sprite}."""
    out = {i: render_rail(axis, a, b, lambda u: 0.0) for i, (axis, a, b) in STRAIGHT.items()}
    out.update({i: render_rail(axis, 0, 32, slope_base(high)) for i, (axis, high) in SLOPED.items()})
    out.update({i: render_post(x, y) for i, (x, y) in CORNER_POSTS.items()})
    return out
