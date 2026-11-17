"""Terrain edge ('cliff') faces for rct2.terrain_edge.rock, image offsets 0..9.

Paint.Surface.cpp ViewportSurfaceDrawTileSideBottom: base image offset 0 for EDGE_BOTTOMLEFT, +5 for
EDGE_BOTTOMRIGHT. Each image is painted at (30,0) resp. (0,30) tile-local and z = curHeight * 16 and is one
16-z face segment on the tile boundary line x = 32 (bottom-left, corners left -> bottom) resp. y = 32
(bottom-right, corners right -> bottom):
  +0 straight; +1 / +2 top-edge wedge (corner 1 / corner 2 higher); +3 / +4 bottom-edge wedge (the
  neighbour's top edge slopes; zero height at corner 1 / corner 2).
The engine paints relative to the paint origin world (30,0,z) resp. (0,30,z); the exported x/y offsets are
therefore relative to that point's projection.
"""
from . import palette, raster

Z_STEP = 16
ROCK_LEFT = palette.ramp((70, 62, 54), (88, 78, 66), (104, 92, 78))
ROCK_RIGHT = palette.ramp((96, 86, 74), (118, 106, 92), (138, 124, 108))

# (corner 1 xy, corner 2 xy, paint origin xy) per edge
EDGES = {
    "bottomleft": ((32, 0), (32, 32), (30, 0), ROCK_LEFT),
    "bottomright": ((0, 32), (32, 32), (0, 30), ROCK_RIGHT),
}
# kind -> (bottom z at corner1, at corner2, top z at corner1, at corner2)
KINDS = {0: (0, 0, 16, 16), 1: (0, 0, 16, 0), 2: (0, 0, 0, 16), 3: (0, 16, 16, 16), 4: (16, 0, 16, 16)}


def render(edge, kind):
    c1, c2, origin, ramp = EDGES[edge]
    b1, b2, t1, t2 = KINDS[kind]
    sprite = raster.Sprite()
    ox, oy = raster.project(origin[0], origin[1], 0)
    # sprite anchor is the paint origin: shift the face by it
    def pt(corner, z):
        sx, sy = raster.project(corner[0], corner[1], z)
        return (sx - ox, sy - oy)

    quad = [pt(c1, b1), pt(c2, b2), pt(c2, t2), pt(c1, t1)]

    def colour(sx, sy, _bary):
        noise = raster.hash2(sx, sy + 7 * kind, 31)
        band = (sy // 3) % 2
        index = 1 + band if noise > 0.15 else (0 if noise > 0.05 else len(ramp) - 1)
        return ramp[min(index, len(ramp) - 1)]

    sprite.fill_quad(quad, colour)
    return raster.align_x(sprite.crop(), ox)
