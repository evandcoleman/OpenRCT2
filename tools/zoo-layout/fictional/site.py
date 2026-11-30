"""The ground a fictional zoo is laid on (M31 S5): the terrain's heights (levelled where a piece needs flat ground), settled
under the loader's rules, and the walk graph that paths are routed on.

A path tile is flat or a one-step ramp; a ramp only carries a straight run along its slope, so a route never turns on one
and no other path tile sits beside it across the slope (the loader reads every path tile with a path neighbour along x as
part of an x run). A step between two tiles needs their shared edge level and at the same height on both.
"""
import heapq
from dataclasses import dataclass
from typing import Optional

from replica import terrain as rt

from . import terrain as ft

N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
N8 = tuple((dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy)
# the corners on each side of a tile, paired with the neighbour's corners across that side (replica terrain CORNERS)
EDGE = {(1, 0): (("N", "W"), ("E", "S")), (-1, 0): (("W", "N"), ("S", "E")),
        (0, 1): (("N", "E"), ("W", "S")), (0, -1): (("E", "N"), ("S", "W"))}
TURN, HUG = 2.5, 0.9
BIG = float("inf")


@dataclass(frozen=True)
class Site:
    size: int
    heights: dict  # raw heightmap {tile: height}, what the layout's PNG holds
    wet: frozenset
    water: tuple  # ((wet tiles, level),), as resolve_terrain takes it
    grid: tuple  # settled heights, grid[y][x]
    slopes: dict  # settled raised corners per interior tile

    def height(self, t):
        return self.grid[t[1]][t[0]]

    def flat(self, t):
        return rt.is_interior(t, self.size) and not self.slopes[t] and t not in self.wet

    def kind(self, t):
        """flat, alongX, alongY or None (water, the border, or a slope no path takes)."""
        if not rt.is_interior(t, self.size) or t in self.wet:
            return None
        kind = rt.classify_path(self.slopes[t])
        return kind if kind in ("flat", "alongX", "alongY") else None

    def corners(self, t):
        return rt.corner_heights(self.grid, self.slopes, t)


def settle(size, heights, water):
    """The site under the loader's rules. Shores dig and cap from the interior wet tiles only (the loader clips a body to
    1..size-2); `wet` keeps the border's water too, so nothing is placed beside it."""
    inner = tuple((frozenset(t for t in tiles if rt.is_interior(t, size)), level) for tiles, level in water)
    _, _, grid, slopes = rt.resolve_terrain(heights, inner, size)
    wet = frozenset().union(*(tiles for tiles, _ in water)) if water else frozenset()
    return Site(size, heights, wet, water, tuple(tuple(row) for row in grid), slopes)


def site_of(terrain, size):
    return settle(size, dict(terrain.heights), terrain.water)


def levelled(site, fixed) -> Optional[Site]:
    """The site with each tile of `fixed` ({tile: height}) raised or cut to its height and the ground round them eased to
    one-step slopes, or None when the heights cannot all hold or a wet tile would move (water stays at its bed). A fixed
    tile stays flat: no tile beside it (8 ways) may stand above it, since a higher neighbour tilts a tile's corners up.
    Land between keeps its height wherever the slopes allow."""
    size = site.size
    bed = ft.WATER_LEVEL - ft.STEP
    if any(t in site.wet for t in fixed):
        return None
    wet = {t: bed for t in site.wet}
    upper = _bound({**fixed, **wet}, size, 1, flat=fixed)
    lower = _bound({**fixed, **wet}, size, -1)
    if any(upper[t] != h or lower[t] != h for t, h in {**fixed, **wet}.items()):
        return None
    heights = {t: fixed.get(t, wet.get(t, min(max(h, lower[t]), upper[t]))) for t, h in site.heights.items()}
    return settle(size, heights, site.water)


def _bound(fixed, size, sign, flat=()):
    """The tightest heights a one-step slope allows from the fixed tiles: lowest upper bounds (sign 1) or highest lower bounds
    (sign -1), each fixed height plus or minus a step per tile of Chebyshev distance. Round a `flat` tile the first ring
    gets no step (its neighbours may not stand above it)."""
    best = {}
    heap = [(sign * h, t) for t, h in sorted(fixed.items())]
    for t in sorted(flat):
        heap += [(sign * fixed[t], (t[0] + dx, t[1] + dy)) for dx, dy in N8]
    heapq.heapify(heap)
    while heap:
        key, t = heapq.heappop(heap)
        if t in best or not (0 <= t[0] < size and 0 <= t[1] < size):
            continue
        best[t] = sign * key
        for dx, dy in N8:
            n = (t[0] + dx, t[1] + dy)
            if 0 <= n[0] < size and 0 <= n[1] < size and n not in best:
                heapq.heappush(heap, (key + ft.STEP, n))
    return best


def along(kind, d):
    return kind == "flat" or (kind == "alongX" and d[1] == 0) or (kind == "alongY" and d[0] == 0)


def edge_ok(site, a, b):
    """Whether a path can step from a to b: both path-able, the step along any ramp, the shared edge level and matched."""
    d = (b[0] - a[0], b[1] - a[1])
    ka, kb = site.kind(a), site.kind(b)
    if ka is None or kb is None or not along(ka, d) or not along(kb, d):
        return False
    (a1, b1), (a2, b2) = EDGE[d]
    ca, cb = site.corners(a), site.corners(b)
    return ca[a1] == ca[a2] == cb[b1] == cb[b2]


def joins_cleanly(site, t, paths, prev=None):
    """Whether a new path tile at t leaves every ramp a straight run: no path neighbour across t's slope (bar the tile the route
    came from) and t not across the slope of a ramp beside it."""
    kt = site.kind(t)
    for d in N4:
        m = (t[0] + d[0], t[1] + d[1])
        if m not in paths or m == prev:
            continue
        if not along(kt, d) or not along(site.kind(m), d):
            return False
    return True


def route(site, starts, goals, blocked, paths, margin=2):
    """The cheapest path from any of `starts` to a tile in `goals` (a list of tiles, start first, goal last), or None. New tiles
    stay `margin` in from the edge, off `blocked` and off the network (`paths`) but for the goal; turns cost extra and so does
    a new tile beside the network (two walks side by side read as one)."""
    size = site.size

    def inside(t):
        return margin <= t[0] < size - margin and margin <= t[1] < size - margin

    frontier, best, parents = [], {}, {}
    for s in sorted(starts):
        if s in goals:
            return [s]
        heapq.heappush(frontier, (0.0, s, -1, None))
        best[(s, -1)] = 0.0
    while frontier:
        g, t, d, parent = heapq.heappop(frontier)
        if g > best.get((t, d), BIG):
            continue
        parents[(t, d)] = parent
        if t in goals:
            out, state = [t], parent
            while state is not None:
                out.append(state[0])
                state = parents[state]
            return out[::-1]
        for nd, step in enumerate(N4):
            n = (t[0] + step[0], t[1] + step[1])
            is_goal = n in goals
            if not is_goal and (not inside(n) or n in blocked or n in paths or not joins_cleanly(site, n, paths, t)):
                continue
            if not edge_ok(site, t, n):
                continue
            cost = 1.0 + (TURN if d not in (-1, nd) else 0.0)
            if not is_goal and any((n[0] + dx, n[1] + dy) in paths for dx, dy in N8):
                cost += HUG
            ng = g + cost
            if ng < best.get((n, nd), BIG):
                best[(n, nd)] = ng
                heapq.heappush(frontier, (ng, n, nd, (t, d)))
    return None
