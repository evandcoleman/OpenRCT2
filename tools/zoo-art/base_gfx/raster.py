"""Tiny palette-index rasteriser with the engine's projection (stdlib only).

Projection (Viewport.cpp Translate3DTo2DWithZ): screen = (y - x, (x + y) / 2 - z). A Sprite is drawn
around an anchor: pixel (px, py) covers the screen square [px - ox, px - ox + 1) x [py - oy, ...). Pixels
are filled by their centre (half-integer sample), so adjacent diamonds tile exactly. A centre that lies exactly on
an edge (tile edges of slope +-1 do pass through pixel centres) is decided by sampling a hair right of and below it
(SAMPLE_NUDGE): every polygon makes the same call, so two tiles sharing that edge never both draw the pixel (M15).
"""
import math

CANVAS = 192  # big enough for every sprite; cropped on export
SAMPLE_NUDGE = (1.0e-6, 2.3e-6)  # see the module docstring: a consistent tie rule for centres on an edge


def project(x, y, z=0.0):
    return (y - x, (x + y) / 2.0 - z)


class Sprite:
    def __init__(self, size=CANVAS):
        self.w = self.h = size
        self.ox = self.oy = size // 2
        self.px = [[None] * size for _ in range(size)]

    # -- drawing ---------------------------------------------------------------------------------
    def _to_px(self, sx, sy):
        return (sx + self.ox, sy + self.oy)

    def fill_tri(self, pts, colour):
        """pts: three (sx, sy) screen points (anchor-relative). colour: int or f(sx, sy, bary)->int|None.

        bary is the barycentric weights of the sample point, so callers can interpolate 3D data.
        """
        (ax, ay), (bx, by), (cx, cy) = [self._to_px(*p) for p in pts]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(det) < 1e-9:
            return
        x0, x1 = int(math.floor(min(ax, bx, cx))), int(math.ceil(max(ax, bx, cx)))
        y0, y1 = int(math.floor(min(ay, by, cy))), int(math.ceil(max(ay, by, cy)))
        for py in range(max(y0, 0), min(y1, self.h - 1) + 1):
            for px in range(max(x0, 0), min(x1, self.w - 1) + 1):
                sx, sy = px + 0.5 + SAMPLE_NUDGE[0], py + 0.5 + SAMPLE_NUDGE[1]
                l1 = ((by - cy) * (sx - cx) + (cx - bx) * (sy - cy)) / det
                l2 = ((cy - ay) * (sx - cx) + (ax - cx) * (sy - cy)) / det
                l3 = 1.0 - l1 - l2
                if l1 < 0 or l2 < 0 or l3 < 0:
                    continue
                value = colour(px - self.ox, py - self.oy, (l1, l2, l3)) if callable(colour) else colour
                if value is not None:
                    self.px[py][px] = value

    def fill_quad(self, pts, colour):
        self.fill_tri((pts[0], pts[1], pts[2]), colour)
        self.fill_tri((pts[0], pts[2], pts[3]), colour)

    def rect(self, x0, y0, x1, y1, colour):
        """Axis-aligned screen rectangle [x0, x1) x [y0, y1), anchor-relative integers."""
        for y in range(y0, y1):
            for x in range(x0, x1):
                px, py = x + self.ox, y + self.oy
                if 0 <= px < self.w and 0 <= py < self.h:
                    self.px[py][px] = colour

    def get(self, sx, sy):
        px, py = sx + self.ox, sy + self.oy
        return self.px[py][px] if 0 <= px < self.w and 0 <= py < self.h else None

    # -- export ----------------------------------------------------------------------------------
    def crop(self):
        """Returns (rows, width, height, x_offset, y_offset): rows of palette index / None; offsets are
        the top-left of the crop relative to the anchor, exactly the g1 x_offset / y_offset."""
        ys = [y for y in range(self.h) if any(v is not None for v in self.px[y])]
        if not ys:
            return [], 0, 0, 0, 0
        xs = [x for x in range(self.w) if any(self.px[y][x] is not None for y in ys)]
        x0, x1, y0, y1 = min(xs), max(xs), ys[0], ys[-1]
        rows = [self.px[y][x0:x1 + 1] for y in range(y0, y1 + 1)]
        return rows, x1 - x0 + 1, y1 - y0 + 1, x0 - self.ox, y0 - self.oy


ZOOM_ALIGN = 8  # world pixels per screen pixel at the furthest zoom (zoom 3)


def align_x(cropped, anchor_x, step=ZOOM_ALIGN):
    """Pads a cropped sprite on the left so its first column lands on a multiple of `step` world pixels when it is
    painted with its anchor at screen x `anchor_x`.

    Zoomed out, the engine samples an RLE sprite every 2^zoom pixels starting from its first column
    (Drawing.Sprite.cpp GfxDrawSpritePaletteSetSoftware). Two abutting sprites that start on different residues
    sample different columns and open a one-pixel seam where they meet. RCT2's ground sprites all start on a
    multiple of 8 (flat terrain at x -32, edge faces at -2 / -30 from their (30,0) / (0,30) anchors).
    """
    rows, w, h, xo, yo = cropped
    pad = (anchor_x + xo) % step
    if w == 0 or pad == 0:
        return cropped
    return [[None] * pad + list(row) for row in rows], w + pad, h, xo - pad, yo


def hash2(x, y, seed=0):
    """Deterministic 0..1 noise from integer coordinates."""
    n = (x * 374761393 + y * 668265263 + seed * 2246822519) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0
