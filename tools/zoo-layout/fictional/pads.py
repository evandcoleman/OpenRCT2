"""Pens, exhibit-house slots and expansion plots along a fictional zoo's network (M31 S5 fix round).

Every piece is a level pad flush against a flat path tile, at that tile's height: a pen's gate opens straight onto the
path (no spur), a house slot keeps an apron round it for the queue line, and a plot (at least 6x6, D-3808) is left empty
for the player. Pads keep a tile apart. The ground's bounds (ground.Ground) decide whether a pad can be levelled without
tilting a path tile or another pad, so the network stays as it was routed.

Pieces are spread by walking the network in the order it was laid: at every STRIDE-th flat path tile the first of the
pending pieces (interleaved pens, houses and plots) that fits is placed, cheapest earthworks first; passes repeat at
other offsets until every piece is placed or no tile takes one.
"""
from dataclasses import dataclass
from typing import Optional, Tuple

from replica.park import fixture_tiles
from replica.tables import DIR_STEP

from . import site as sitelib
from . import species as fs

PLOT_SIDES = ((7, 7), (6, 6))
HOUSE_PAD = 9  # a 5x5 slot (a 3x3 house and its doors) and a 2-tile apron for the queue line and exit
HOUSE_APRON = 2
DIR_OF = {step: d for d, step in DIR_STEP.items()}


@dataclass(frozen=True)
class Item:
    kind: str  # "pen", "house" or "plot"
    sid: Optional[str] = None
    count: int = 0
    dims: Tuple = ()  # (width along the path, depth away from it) options
    spec: Optional[tuple] = None  # a house's (object, theme, displays)


@dataclass(frozen=True)
class Pad:
    item: Item
    rect: tuple
    height: int
    front: tuple  # the path tile the pad touches
    gate: Optional[tuple] = None  # (gate tile, outward direction) of a pen
    habitat: Optional[tuple] = None
    pool: Optional[tuple] = None

    @property
    def tiles(self):
        return rect_tiles(self.rect)


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


def grow(r, k):
    return (r[0] - k, r[1] - k, r[2] + k, r[3] + k)


def interleave(*groups):
    """The items of every group in one list, each group spread evenly through it."""
    keyed = [((i + 0.5) / len(g), gi, i, item) for gi, g in enumerate(groups) for i, item in enumerate(g)]
    return [item for *_, item in sorted(keyed, key=lambda k: k[:3])]


def rect_beside(p, d, width, depth, k):
    """The rect that starts at the tile beside path tile `p` in direction `d`, `depth` deep, `width` wide across, with that
    tile `k` along its width; and that tile."""
    n = (p[0] + d[0], p[1] + d[1])
    e = (abs(d[1]), abs(d[0]))
    far = (n[0] + (depth - 1) * d[0], n[1] + (depth - 1) * d[1])
    a = (n[0] - k * e[0], n[1] - k * e[1])
    b = (far[0] + (width - 1 - k) * e[0], far[1] + (width - 1 - k) * e[1])
    return (min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])), n


# -- pen habitat --
POND_COUNT = 2


def habitat(sid, rect):
    """(troughs, enrichment, foliage, ponds) for a pen on `rect`: a water exhibit's pool stands in for the ponds, and the
    ponds stay within the loader's limit (one per tile of the rect's width less its two fence columns: LayoutValidate.cpp
    CheckPenHabitat)."""
    width, depth = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
    ponds = min(POND_COUNT, max(width - 2, 0)) if fs.needs_pond(sid) and not fs.water_exhibit(sid) else 0
    return (1, 1, max(1, width * depth // 8), ponds)


def pool_for(rect, direction, sid, hab):
    """The pool of a water exhibit: rows (or columns) a tile in from the gate's edge, behind the glass, deep enough that
    the land share comes nearest the animal's band; None when no depth clears the fixtures and holds its deep tiles."""
    x0, y0, x1, y1 = rect
    deep, (lo, hi) = fs.water_needs(sid)
    area = (x1 - x0 + 1) * (y1 - y0 + 1)
    fixtures = set(fixture_tiles(rect, hab))
    dx, dy = DIR_STEP[direction]
    ix0, iy0, ix1, iy1 = x0 + 1, y0 + 1, x1 - 1, y1 - 1
    best = None
    for d in range(1, (iy1 - iy0 if dy else ix1 - ix0) + 2):
        pool = ((ix0, iy1 - d + 1, ix1, iy1) if dy > 0 else (ix0, iy0, ix1, iy0 + d - 1) if dy < 0
                else (ix1 - d + 1, iy0, ix1, iy1) if dx > 0 else (ix0, iy0, ix0 + d - 1, iy1))
        tiles = rect_tiles(pool)
        if fixtures & set(tiles) or len(tiles) < deep:
            continue
        land = 100 * (area - len(tiles)) / area
        key = (max(lo - land, land - hi, 0), len(tiles))
        if best is None or key < best[0]:
            best = (key, pool)
    return best[1] if best else None


class Planner:
    """Places pads on `ground` beside the flat tiles of `paths`, never on `blocked` (paths, decks, the entrance)."""

    def __init__(self, ground, site, paths, blocked):
        self.ground, self.site, self.paths = ground, site, paths
        n = site.size
        self.free = {t for t in site.slopes if 3 <= t[0] < n - 3 and 3 <= t[1] < n - 3 and t not in site.wet
                     and t not in blocked and t not in paths
                     and not any((t[0] + dx, t[1] + dy) in site.wet for dx, dy in sitelib.N8)}
        self.spaced = set(self.free)  # free and a tile clear of every pad: pens and houses keep a gap, plots may touch
        self.pads = []

    def options(self, item, width, depth):
        if item.kind == "plot":
            return sorted({width // 2, 0, width - 1})
        return sorted({width // 2, 1, width - 2})

    def best(self, item, p):
        """The cheapest pad for `item` beside path tile p, or None."""
        h = self.site.height(p)
        best = None
        for d in sitelib.N4:
            if (p[0] + d[0], p[1] + d[1]) not in self.free:
                continue
            for width, depth in item.dims:
                for k in self.options(item, width, depth):
                    rect, n = rect_beside(p, d, width, depth, k)
                    tiles = rect_tiles(rect)
                    room = self.free if item.kind == "plot" else self.spaced
                    if not all(t in room for t in tiles) or not self.ground.fits(tiles, h):
                        continue
                    pad = self.shape(item, rect, h, p, n, d)
                    if pad is None:
                        continue
                    cost = sum(abs(self.site.height(t) - h) for t in tiles) + abs(k - width // 2) * 0.5
                    if best is None or cost < best[0]:
                        best = (cost, pad)
        return best[1] if best else None

    def shape(self, item, rect, h, p, n, d):
        """The pad, with a pen's gate (on `n`, facing the path), habitat and pool; None when the gate or pool cannot go."""
        if item.kind != "pen":
            return Pad(item, rect, h, p)
        direction = DIR_OF[(-d[0], -d[1])]
        hab = habitat(item.sid, rect)
        if n in fixture_tiles(rect, hab):
            return None
        pool = pool_for(rect, direction, item.sid, hab) if fs.water_exhibit(item.sid) else None
        if fs.water_exhibit(item.sid) and pool is None:
            return None
        return Pad(item, rect, h, p, (n, direction), hab, pool)

    def accept(self, pad):
        self.ground.add_rect(pad.rect, pad.height)
        self.free -= set(pad.tiles)
        self.spaced -= set(rect_tiles(grow(pad.rect, 1)))
        self.pads.append(pad)

    def place(self, items, anchors, stride):
        """Places what it can of `items` along `anchors` (flat path tiles in network order). Returns the unplaced items."""
        pending = list(items)
        for offset in range(stride):
            for i in range(offset, len(anchors), stride):
                while pending and self.place_one(pending, anchors[i]):
                    pass
        return pending

    def place_one(self, pending, anchor):
        """Places the first pending item that fits beside `anchor` (each kind of item tried once); False when none does."""
        tried = []  # items hold lists (a house's displays), so compare by equality
        for j, item in enumerate(pending):
            if item in tried:
                continue
            tried.append(item)
            pad = self.best(item, anchor)
            if pad is not None:
                self.accept(pad)
                pending.pop(j)
                return True
        return False
