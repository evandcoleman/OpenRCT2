"""Shaded wooden boxes for the path railings and box supports (M15 step 6, D-2513).

A box is axis-aligned in world x and y; its bottom and top may slope (z given as functions of x, y that are linear
over the box), which covers sloped rails, braces and posts on uneven ground. Only the three faces the view can see
are drawn: +x (turned to the screen's left, darkest), +y (turned right) and the top (lit). Wood uses palette ramp 17
(214..225), the ramp the M10 pen fences are drawn in, so path wood and fences read as one material.
"""
from . import raster

WOOD = {"x": (215, 216), "y": (217, 218), "top": (219, 220)}


def _grain(pair, seed):
    def colour(sx, sy, _bary):
        return pair[0] if raster.hash2(sx, sy // 2, seed) < 0.25 else pair[1]
    return colour


def box(sprite, x0, x1, y0, y1, z_bottom, z_top, shades=WOOD, seed=0):
    """Draw the visible faces of the box [x0, x1] x [y0, y1] between z_bottom(x, y) and z_top(x, y)."""
    def at(x, y, z_of):
        return raster.project(x, y, z_of(x, y))

    sprite.fill_quad([at(x1, y0, z_bottom), at(x1, y1, z_bottom), at(x1, y1, z_top), at(x1, y0, z_top)],
                     _grain(shades["x"], seed))
    sprite.fill_quad([at(x0, y1, z_bottom), at(x1, y1, z_bottom), at(x1, y1, z_top), at(x0, y1, z_top)],
                     _grain(shades["y"], seed + 1))
    sprite.fill_quad([at(x0, y0, z_top), at(x1, y0, z_top), at(x1, y1, z_top), at(x0, y1, z_top)],
                     _grain(shades["top"], seed + 2))


def flat(z):
    return lambda x, y: z
