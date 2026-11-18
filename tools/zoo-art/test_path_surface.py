"""Guards for the open footpath surface (tarmac), checked by tiling sprites at the engine's paint positions.

Ground truth: Paint.Path.cpp paints the surface at the tile origin, so a neighbour one tile along +x or +y sits at
`raster.project(32, 0)` / `raster.project(0, 32)` from it; the surface offset for a set of connected edges is
`kPathEdgesAndCornersToSurfaceImageIndexOffset` (path.TABLE). A run of connected tiles must read as one strip: the
kerb belongs on the open sides only (M15 step 13 review: every joint showed a dark seam).
"""
import math
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from base_gfx import path, raster  # noqa: E402

STRAIGHT = {"x": (0b0101, (path.TILE, 0)), "y": (0b1010, (0, path.TILE))}   # edges -x,+x / +y,-y; next tile


def screen_pixels(offset, world_shift=(0, 0)):
    """{(sx, sy): index} of the flat surface sprite for `offset`, painted at the tile `world_shift` away."""
    rows, _, _, xo, yo = path.render(offset)
    dx, dy = raster.project(*world_shift)
    return {(xo + x + int(dx), yo + y + int(dy)): v for y, row in enumerate(rows) for x, v in enumerate(row)
            if v is not None}


def near(pixels, point):
    sx, sy = math.floor(point[0]), math.floor(point[1])
    return [pixels[(x, y)] for x in range(sx - 1, sx + 2) for y in range(sy - 1, sy + 2) if (x, y) in pixels]


class SurfaceTests(unittest.TestCase):
    def strip(self, axis):
        key, step = STRAIGHT[axis]
        offset = path.TABLE[key]
        return {**screen_pixels(offset), **screen_pixels(offset, step)}, step

    def test_connected_tiles_meet_without_a_seam(self):
        for axis in STRAIGHT:
            pixels, step = self.strip(axis)
            for u in range(path.PLATE_MIN + 3, path.PLATE_MAX - 4):  # clear of the side kerbs' corners
                joint = (path.TILE, u) if axis == "x" else (u, path.TILE)
                self.assertNotIn(path.EDGE, near(pixels, raster.project(*joint)), (axis, u))

    def test_open_sides_keep_their_kerb(self):
        for axis in STRAIGHT:
            pixels, _ = self.strip(axis)
            for u in range(4, 2 * path.TILE - 4):
                side = (u, path.PLATE_MIN) if axis == "x" else (path.PLATE_MIN, u)
                self.assertIn(path.EDGE, near(pixels, raster.project(*side)), (axis, u))


if __name__ == "__main__":
    unittest.main()
