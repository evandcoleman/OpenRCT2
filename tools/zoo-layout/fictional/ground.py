"""Levelled ground for a fictional zoo (M31 S5): fixed heights for the pieces, the land between eased to one-step slopes.

A fixed tile holds its height. A *flat* fixed tile (a pad, a flat path tile, a landing) also keeps every tile beside it
(8 ways) at or below it, since a higher neighbour tilts a tile's corners up. A path ramp rising toward direction d keeps
the five tiles off its high side (d and the two diagonals beside it) at or below it, so it settles as a straight ramp. Between fixed tiles every tile keeps its own
height where it can, clamped into [lower, upper]: the bounds one land step per tile of Chebyshev distance allows.

The bounds are kept as three arrays: `upper`, `lower`, and `flat_lower` (the lowest height a new flat pad may take there
without standing a fixed tile above its neighbours). A rect pad is feasible exactly when its height lies in every one of
its tiles' bounds, and adding it tightens the arrays with its own cone, so pads are placed without re-levelling the map.
A bridge landing needs a cliff (a deck tile two steps under it); `cliffs` names the pairs of tiles the slope rule skips.
"""
import heapq

from . import site as sitelib
from . import terrain as ft

STEP = ft.STEP
BIG = 10 ** 6


def caps(cap, offset):
    """Whether a fixed tile with `cap` holds its neighbour at `offset` at or below it."""
    if cap is True:
        return True
    if not cap:
        return False
    dx, dy = cap  # a ramp rising toward cap: its high side is free
    return not (offset[0] * dx + offset[1] * dy == 1)


class Ground:
    def __init__(self, site):
        self.size = site.size
        self.base = dict(site.heights)
        self.water = site.water
        self.wet = site.wet
        self.fixed = {}  # tile -> (height, cap): cap True (flat), a direction (a ramp rising that way) or False
        self.cliffs = set()  # frozenset({a, b}) pairs the slope rule skips
        bed = ft.WATER_LEVEL - STEP
        for t in sorted(site.wet):
            self.fixed[t] = (bed, False)
        self.rebuild()

    # -- bounds --
    def rebuild(self):
        """Recomputes the bounds from every fixed tile (a heap walk each way); False when the fixed heights clash."""
        n = self.size
        up, low, flow = [], [], []
        for t, (h, cap) in sorted(self.fixed.items(), key=lambda kv: kv[0]):
            up.append((h, t))
            low.append((-h, t))
            flow.append((-h, t))
            for dx, dy in sitelib.N8:
                m = (t[0] + dx, t[1] + dy)
                if 0 <= m[0] < n and 0 <= m[1] < n and frozenset((t, m)) not in self.cliffs:
                    flow.append((-h, m))  # a new flat pad beside t may not stand below it
                    if caps(cap, (dx, dy)):
                        up.append((h, m))
        tiles = [(x, y) for y in range(n) for x in range(n)]
        walked = self._walk(up, 1), self._walk(low, 1), self._walk(flow, 1)
        self.upper = {t: walked[0].get(t, BIG) for t in tiles}
        self.lower = {t: -walked[1].get(t, BIG) for t in tiles}
        self.flat_lower = {t: -walked[2].get(t, BIG) for t in tiles}
        return all(self.upper[t] >= h >= self.lower[t] for t, (h, _) in self.fixed.items()) and all(
            self.lower[t] <= self.upper[t] for t in self.upper)

    def _walk(self, seeds, sign):
        n, best = self.size, {}
        heap = list(seeds)
        heapq.heapify(heap)
        while heap:
            key, t = heapq.heappop(heap)
            if t in best:
                continue
            best[t] = key
            for dx, dy in sitelib.N8:
                m = (t[0] + dx, t[1] + dy)
                if 0 <= m[0] < n and 0 <= m[1] < n and m not in best and frozenset((t, m)) not in self.cliffs:
                    heapq.heappush(heap, (key + sign * STEP, m))
        return best

    def clashes(self):
        """Fixed tiles whose height another fixed tile rules out (for diagnosing a refused fix)."""
        return sorted(t for t, (h, _) in self.fixed.items() if not self.upper[t] >= h >= self.lower[t])

    def fits(self, tiles, height):
        """Whether a flat pad of `tiles` at `height` keeps every fixed tile's height and flatness."""
        return all(t not in self.fixed and self.flat_lower[t] <= height <= self.upper[t] and self.lower[t] <= height
                   for t in tiles)

    def add_rect(self, rect, height):
        """Fixes a flat rect pad (fits() must hold) and tightens the bounds with its cone."""
        x0, y0, x1, y1 = rect
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.fixed[(x, y)] = (height, True)
        for t in self.upper:
            d = max(x0 - t[0], t[0] - x1, y0 - t[1], t[1] - y1, 0)
            if d == 0:
                self.upper[t] = self.lower[t] = self.flat_lower[t] = height
                continue
            self.upper[t] = min(self.upper[t], height + STEP * (d - 1))
            self.lower[t] = max(self.lower[t], height - STEP * d)
            self.flat_lower[t] = max(self.flat_lower[t], height - STEP * (d - 1))

    def snapshot(self):
        return dict(self.fixed), set(self.cliffs), dict(self.upper), dict(self.lower), dict(self.flat_lower)

    def restore(self, saved):
        self.fixed, self.cliffs, self.upper, self.lower, self.flat_lower = saved

    def fix(self, entries, cliffs=()):
        """Fixes {tile: (height, cap)} (and cliff pairs); undoes it and returns False on a clash. New tiles only tighten
        the bounds, so they are relaxed in from the new tiles alone; new cliffs loosen them, which takes a full rebuild."""
        if cliffs or any(t in self.fixed for t in entries):
            return self._fix_rebuilding(entries, cliffs)
        saved = self.snapshot()
        self.fixed.update(entries)
        changed = self._relax(entries)
        if all(self.lower[t] <= self.upper[t] for t in changed) and all(
                self.lower[t] <= h <= self.upper[t] for t, (h, _) in self.fixed.items() if t in changed):
            return True
        self.last_clashes = self.clashes()
        self.restore(saved)
        return False

    def _fix_rebuilding(self, entries, cliffs):
        saved = (dict(self.fixed), set(self.cliffs))
        self.fixed.update(entries)
        self.cliffs |= set(cliffs)
        if self.rebuild():
            return True
        self.last_clashes = self.clashes()
        self.fixed, self.cliffs = saved
        self.rebuild()
        return False

    def _relax(self, entries):
        """Tightens the three bound arrays from the seeds of `entries` (the heap walk of rebuild, from new seeds only, over
        the arrays as they stand). Returns the tiles whose bounds moved."""
        n = self.size
        up, low, flow = [], [], []
        for t, (h, cap) in sorted(entries.items()):
            up.append((h, t))
            low.append((-h, t))
            flow.append((-h, t))
            for o in sitelib.N8:
                m = (t[0] + o[0], t[1] + o[1])
                if 0 <= m[0] < n and 0 <= m[1] < n and frozenset((t, m)) not in self.cliffs:
                    flow.append((-h, m))
                    if caps(cap, o):
                        up.append((h, m))
        changed = set()
        for seeds, arr, sign in ((up, self.upper, 1), (low, self.lower, -1), (flow, self.flat_lower, -1)):
            heap = list(seeds)
            heapq.heapify(heap)
            while heap:
                key, t = heapq.heappop(heap)
                value = key * sign
                if (value >= arr[t]) if sign > 0 else (value <= arr[t]):
                    continue
                arr[t] = value
                changed.add(t)
                for dx, dy in sitelib.N8:
                    m = (t[0] + dx, t[1] + dy)
                    if 0 <= m[0] < n and 0 <= m[1] < n and frozenset((t, m)) not in self.cliffs:
                        heapq.heappush(heap, (key + STEP, m))
        return changed

    # -- the result --
    def heights(self):
        out = {}
        for t, h in self.base.items():
            if t in self.fixed:
                out[t] = self.fixed[t][0]
            else:
                out[t] = min(max(h, self.lower[t]), self.upper[t])
        return out

    def site(self):
        return sitelib.settle(self.size, self.heights(), self.water)
