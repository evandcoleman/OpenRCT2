"""Shaded wooden boxes for the path railings and box supports (M15 step 6, D-2513).

A box is axis-aligned in world x and y; its bottom and top may slope (z given as functions of x, y that are linear
over the box), which covers sloped rails, braces and posts on uneven ground. Only the three faces the view can see
are drawn: +x (turned to the screen's left, darkest), +y (turned right) and the top (lit). Wood uses palette ramp 17
(214..225), the ramp the M10 pen fences are drawn in, so path wood and fences read as one material.
"""
import math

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


def shades(ramp_first, dark, mid, light):
    """Face shades from one 12-shade ramp: +x face, +y face, top (each a pair for the grain)."""
    return {"x": (ramp_first + dark, ramp_first + dark + 1), "y": (ramp_first + mid, ramp_first + mid + 1),
            "top": (ramp_first + light, ramp_first + light + 1)}


def prism(sprite, cx, cy, radius, z0, z1, face_shades, sides=16, seed=0):
    """A vertical regular prism (a cylinder at sprite scale) around (cx, cy): the sides that face the view, then the
    top. Sides turned more to +x take the +x shade (screen left), the rest the +y shade."""
    ring = [(cx + radius * math.cos(2 * math.pi * (k + 0.5) / sides), cy + radius * math.sin(2 * math.pi * (k + 0.5) / sides))
            for k in range(sides)]
    for k in range(sides):
        (ax, ay), (bx, by) = ring[k], ring[(k + 1) % sides]
        nx, ny = (ax + bx) / 2 - cx, (ay + by) / 2 - cy   # outward normal: centre to the side's midpoint
        if nx + ny <= 0:
            continue                           # faces away from the viewer
        pair = face_shades["x"] if nx > ny else face_shades["y"]
        sprite.fill_quad([raster.project(ax, ay, z0), raster.project(bx, by, z0), raster.project(bx, by, z1),
                          raster.project(ax, ay, z1)], _grain(pair, seed))
    top = [raster.project(x, y, z1) for x, y in ring]
    for k in range(1, sides - 1):
        sprite.fill_tri([top[0], top[k], top[k + 1]], _grain(face_shades["top"], seed + 2))


def pyramid(sprite, x0, x1, y0, y1, z0, apex_z, face_shades, seed=0):
    """A four-sided roof over [x0, x1] x [y0, y1] from z0 up to an apex over the centre: its +x and +y faces."""
    apex = raster.project((x0 + x1) / 2.0, (y0 + y1) / 2.0, apex_z)
    sprite.fill_tri([raster.project(x1, y0, z0), raster.project(x1, y1, z0), apex], _grain(face_shades["x"], seed))
    sprite.fill_tri([raster.project(x0, y1, z0), raster.project(x1, y1, z0), apex], _grain(face_shades["y"], seed + 1))
