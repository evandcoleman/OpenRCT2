"""A small palette-index canvas for the zoo award icons (D-3560). Stdlib only.

Shapes are filled by pixel centre on a cell-sized grid (y down), so every edge is a crisp pixel edge, as the M15 open
UI icons are drawn (base_gfx/icons.py). Unlike those flat glyphs, a fill takes a shader: a function of the pixel that
returns a shade on one of the palette's 12-shade ramps, so the icons are lit from the upper left as the M10 objects
and RCT2's own award badges are. `outlined` then puts the window icons' 1 px dark outline (palette 10, the M24b
aquarium icons' ICON_OUTLINE) round the whole picture, so it reads on any window colour.
"""
from __future__ import annotations

import math
from typing import Callable, Iterable, Optional

import zoo_palette as zp

Pixel = Optional[int]  # a palette index, or None for transparent
Shader = Callable[[float, float], int]
Inside = Callable[[float, float], bool]

OUTLINE = 10  # palette 10, the darkest grey: the outline round every window icon (package_parkobj.ICON_OUTLINE)
SHADES = zp.RAMP_SIZE


def shade(ramp: int, level: float) -> int:
    """Palette index of `level` (0 darkest .. 11 lightest, clamped) on `ramp`."""
    return zp.RAMP_FIRST + zp.RAMP_SIZE * ramp + max(0, min(SHADES - 1, int(round(level))))


def flat(ramp: int, level: float) -> Shader:
    index = shade(ramp, level)
    return lambda x, y: index


def dome(ramp: int, base: float, cx: float, cy: float, r: float, spread: float = 3.0, gloss: bool = True) -> Shader:
    """A rounded surface lit from the upper left: lighter towards (cx - r/2, cy - r/2), darker at the lower right."""
    def at(x: float, y: float) -> int:
        lit = -((x - cx) + (y - cy)) / (max(r, 1.0) * math.sqrt(2.0))
        level = base + spread * lit
        if gloss and math.hypot(x - (cx - r * 0.45), y - (cy - r * 0.45)) < max(1.0, r * 0.22):
            level += 2.5
        return shade(ramp, level)
    return at


def vertical(ramp: int, top: float, bottom: float, y0: float, y1: float) -> Shader:
    """A shade that runs from `top` at y0 to `bottom` at y1."""
    def at(x: float, y: float) -> int:
        t = 0.0 if y1 == y0 else max(0.0, min(1.0, (y - y0) / (y1 - y0)))
        return shade(ramp, top + (bottom - top) * t)
    return at


def horizontal(ramp: int, left: float, right: float, x0: float, x1: float) -> Shader:
    def at(x: float, y: float) -> int:
        t = 0.0 if x1 == x0 else max(0.0, min(1.0, (x - x0) / (x1 - x0)))
        return shade(ramp, left + (right - left) * t)
    return at


# ---- inside tests ---------------------------------------------------------------------------------------------------

def disc(cx: float, cy: float, r: float) -> Inside:
    return lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def ellipse(cx: float, cy: float, rx: float, ry: float, angle: float = 0.0) -> Inside:
    c, s = math.cos(angle), math.sin(angle)

    def inside(x: float, y: float) -> bool:
        dx, dy = x - cx, y - cy
        u, v = dx * c + dy * s, -dx * s + dy * c
        return (u / rx) ** 2 + (v / ry) ** 2 <= 1.0
    return inside


def ring(cx: float, cy: float, r: float, width: float) -> Inside:
    return lambda x, y: r - width < math.hypot(x - cx, y - cy) <= r


def rect(x0: float, y0: float, x1: float, y1: float) -> Inside:
    return lambda x, y: x0 <= x < x1 and y0 <= y < y1


def polygon(points: Iterable[tuple]) -> Inside:
    pts = tuple(points)

    def inside(x: float, y: float) -> bool:
        hit = False
        j = len(pts) - 1
        for i, (xi, yi) in enumerate(pts):
            xj, yj = pts[j]
            if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
                hit = not hit
            j = i
        return hit
    return inside


def segment(x0: float, y0: float, x1: float, y1: float, width: float) -> Inside:
    """A stroke of `width` from (x0, y0) to (x1, y1), round-capped."""
    dx, dy = x1 - x0, y1 - y0
    length2 = dx * dx + dy * dy or 1.0
    half = width / 2.0

    def inside(x: float, y: float) -> bool:
        t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / length2))
        return math.hypot(x - (x0 + t * dx), y - (y0 + t * dy)) <= half
    return inside


def union(*tests: Inside) -> Inside:
    return lambda x, y: any(t(x, y) for t in tests)


def minus(a: Inside, b: Inside) -> Inside:
    return lambda x, y: a(x, y) and not b(x, y)


def rotated(test: Inside, cx: float, cy: float, angle: float) -> Inside:
    """`test` turned by `angle` radians (clockwise on screen) about (cx, cy)."""
    c, s = math.cos(angle), math.sin(angle)

    def inside(x: float, y: float) -> bool:
        dx, dy = x - cx, y - cy
        return test(cx + dx * c + dy * s, cy - dx * s + dy * c)
    return inside


# ---- the canvas ------------------------------------------------------------------------------------------------------

class Canvas:
    """A w x h grid of palette indices. Drawing builds the picture in place; `outlined` returns a finished copy."""

    def __init__(self, w: int, h: int):
        self.w, self.h = w, h
        self.px: list[list[Pixel]] = [[None] * w for _ in range(h)]

    def fill(self, inside: Inside, colour: Shader | int) -> "Canvas":
        for y in range(self.h):
            for x in range(self.w):
                cx, cy = x + 0.5, y + 0.5
                if inside(cx, cy):
                    self.px[y][x] = colour(cx, cy) if callable(colour) else colour
        return self

    def dot(self, x: int, y: int, colour: int) -> "Canvas":
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = colour
        return self

    def outlined(self) -> "Canvas":
        """A copy with OUTLINE on every transparent pixel that touches the picture (4-way)."""
        out = Canvas(self.w, self.h)
        for y in range(self.h):
            for x in range(self.w):
                if self.px[y][x] is not None:
                    out.px[y][x] = self.px[y][x]
                elif any(0 <= x + dx < self.w and 0 <= y + dy < self.h and self.px[y + dy][x + dx] is not None
                         for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    out.px[y][x] = OUTLINE
        return out

    def bbox(self) -> tuple:
        """(x0, y0, x1, y1) of the opaque pixels; raises on a blank canvas."""
        cells = [(x, y) for y in range(self.h) for x in range(self.w) if self.px[y][x] is not None]
        if not cells:
            raise ValueError("blank icon")
        xs, ys = [x for x, _ in cells], [y for _, y in cells]
        return min(xs), min(ys), max(xs) + 1, max(ys) + 1

    def rgba_rows(self, box: tuple) -> list:
        """RGBA rows of the region `box` = (x0, y0, x1, y1), in the game palette's exact colours."""
        palette = zp.standard_palette()
        x0, y0, x1, y1 = box
        rows = []
        for y in range(y0, y1):
            row = bytearray()
            for x in range(x0, x1):
                index = self.px[y][x]
                row += b"\x00\x00\x00\x00" if index is None else bytes(palette[index][:3]) + b"\xff"
            rows.append(row)
        return rows
