"""Cut-and-fill path routing for a fictional zoo (M31 S5 fix round): a route that grades the ground it crosses.

site.route walks the terrain as it lies, so irregular slope (a highland's broken ground) stops it. Here a route chooses each
new tile's height as it goes: level with the last tile, or one step up or down as a standard path ramp. The ground then
moves to match, cut or filled, within MAX_EARTH of where it stood and inside the ground's bounds (ground.Ground: pads,
landings and water beds already fixed stay as they are), and never above the build ceiling.

A tile's kind follows from its neighbours along the route: a tile with a higher next tile is a ramp rising forward, one with a
higher previous tile a ramp rising back, any other tile flat. A tile cannot have both higher (that settles as a dip), and
a route turns only on a flat tile. Tiles off a ramp's high side, and every tile round a flat one, must be cut to its
height or lower, so their bounds are checked too and their cuts cost a little.

Ends are flat: a route leaves a flat start (an existing flat path tile, or a tile it fixes flat there) level or one step
down, and arrives at a goal level with it or rising into it. A new tile beside the network (other than where the route
leaves or joins it) must sit level and flat with that path, as a junction.
"""
import heapq
from collections import deque

from . import site as sitelib
from . import terrain as ft

STEP = ft.STEP
MAX_EARTH = 3 * STEP  # how far a path tile may be cut or filled from where the ground stood
EARTH_COST = 0.6  # per step of cut or fill under a path tile
SIDE_COST = 0.15  # per step cut off a tile beside it
RAMP_COST = 0.3
MAX_EXPANSIONS = 60_000  # a search this long has no route worth finding (the longest real one takes ~50k)
OPTIONAL_EXPANSIONS = 8_000  # for a route the network can do without (a cross path, a spur's loop)
GREED = 2.5  # the distance heuristic's weight: routes a little off the cheapest, found far sooner
SELF_GAP = 12  # ancestors checked so a route never runs beside itself
FREE, BACK, LOCKED = 0, 1, 2  # a tile flat so far, a ramp rising back, a flat junction beside the network


def _front_row(d):
    e = (abs(d[1]), abs(d[0]))
    return tuple((d[0] + k * e[0], d[1] + k * e[1]) for k in (-1, 0, 1))


FRONT = {d: _front_row(d) for d in sitelib.N4}  # the row of offsets toward d
OTHERS = {d: tuple(o for o in sitelib.N8 if o not in FRONT[d]) for d in sitelib.N4}  # the five offsets off that row


class Router:
    """Routes on `ground` round the network `paths` (each fixed in the ground with its height and cap)."""

    def __init__(self, ground, paths, margin=2):
        self.ground, self.paths, self.margin = ground, paths, margin
        self.cur = ground.heights()
        self.size = ground.size

    def inside(self, t):
        return self.margin <= t[0] < self.size - self.margin and self.margin <= t[1] < self.size - self.margin

    def flat_path(self, t):
        f = self.ground.fixed.get(t)
        return f is not None and f[1] is True

    def cut_cost(self, t, h, offsets):
        """The cost of cutting the tiles at `offsets` round t down to h; None when one cannot go that low."""
        cost = 0.0
        for dx, dy in offsets:
            m = (t[0] + dx, t[1] + dy)
            if m not in self.ground.lower:
                continue
            if frozenset((t, m)) in self.ground.cliffs:
                continue
            if self.ground.lower[m] > h:
                return None
            cost += max(0, self.cur[m] - h) / STEP * SIDE_COST
        return cost

    def height_ok(self, t, h):
        g = self.ground
        return (g.lower[t] <= h <= g.upper[t] and abs(h - self.cur[t]) <= MAX_EARTH
                and ft.WATER_LEVEL <= h <= ft.BUILD_CEILING)

    def passable(self, t, blocked):
        f = self.ground.fixed.get(t)
        return self.inside(t) and t not in blocked and t not in self.paths and (f is None or f[1] is True)

    def reachable(self, starts, goals, blocked):
        """Steps from each tile to the goals over tiles a route could take (heights aside), or None when no start is
        among them: a cheap test before the search, and its heuristic."""
        dist = {g: 0 for g in goals}
        todo = deque(sorted(goals))
        starts = set(starts)
        while todo:
            t = todo.popleft()
            for dx, dy in sitelib.N4:
                m = (t[0] + dx, t[1] + dy)
                if m in dist:
                    continue
                if m in starts:
                    dist[m] = dist[t] + 1
                    continue
                if self.passable(m, blocked):
                    dist[m] = dist[t] + 1
                    todo.append(m)
        return dist if any(s in dist for s in starts) else None

    def route(self, starts, goals, blocked, budget=MAX_EXPANSIONS):
        """[(tile, height)] from a start to a goal, or None (also when the search runs past `budget` expansions)."""
        goals = set(goals)
        dist = self.reachable(starts, goals, blocked)
        if dist is None:
            return None
        frontier, best, parents = [], {}, {}
        for s in sorted(starts):
            if s in self.ground.fixed and not self.flat_path(s) and s in self.paths:
                continue  # a route leaves the network only from a flat tile
            h = self.ground.fixed[s][0] if s in self.ground.fixed else self.cur[s]
            state = (s, h, None, FREE)
            if s in goals:
                self.expansions = 0
                return [(s, h)]
            best[state] = 0.0
            parents[state] = None
            heapq.heappush(frontier, (dist.get(s, 0), 0.0, state))
        expansions = 0
        while frontier:
            _, g, state = heapq.heappop(frontier)
            if g > best.get(state, float("inf")):
                continue
            t, h, d, mode = state
            if t in goals and parents[state] is not None:
                self.expansions = expansions
                return self.unwind(state, parents)
            expansions += 1
            if expansions > budget:
                return None
            for nd in sitelib.N4:
                for nxt, cost in self.moves(state, nd, goals, blocked, parents):
                    ng = g + cost
                    if ng < best.get(nxt, float("inf")):
                        best[nxt] = ng
                        parents[nxt] = state
                        heapq.heappush(frontier, (ng + GREED * dist.get(nxt[0], 0), ng, nxt))
        return None

    def moves(self, state, nd, goals, blocked, parents):
        t, h, d, mode = state
        n = (t[0] + nd[0], t[1] + nd[1])
        is_start = parents[state] is None
        turning = d is not None and nd != d
        if mode == BACK and turning:
            return
        if parents[state] is not None and n == parents[state][0]:
            return
        if n in goals:  # a goal is reached whatever else holds it (a waypoint others route round)
            if n in self.ground.fixed:
                options = [self.ground.fixed[n][0]] if self.ground.fixed[n][1] is True else []
            elif not self.inside(n):
                return
            else:
                options = [h - STEP, h, h + STEP]
        elif n in self.paths or n in blocked or not self.inside(n):
            return
        elif n in self.ground.fixed:  # a flat pad already levelled (the entrance block): walked at its height
            if self.ground.fixed[n][1] is not True:
                return
            options = [self.ground.fixed[n][0]]
        else:
            options = [h - STEP, h, h + STEP]
        if self.near_self(n, state, parents):
            return
        beside = [m for m in ((n[0] + a, n[1] + b) for a, b in sitelib.N4) if m in self.paths and m != t]
        for hn in options:
            rising = hn > h
            if rising and (mode != FREE or is_start or turning):
                continue  # t would be a ramp rising forward: only a free tile going straight
            if hn < h - STEP or hn > h + STEP:
                continue
            if n not in self.ground.fixed and not self.height_ok(n, hn):
                continue
            n_mode = BACK if hn < h else FREE
            if n in goals and n_mode == BACK:
                continue  # a goal is flat
            if beside and n not in goals:
                if n_mode == BACK or any(not self.flat_path(m) or self.ground.fixed[m][0] != hn for m in beside):
                    continue
                n_mode = LOCKED
            cost = 1.0 + (sitelib.TURN if turning else 0.0) + (RAMP_COST if hn != h else 0.0)
            # t is settled now: unless it rises forward, the row ahead of it is capped too
            if not rising and not is_start and d is not None:
                extra = self.cut_cost(t, h, FRONT[d])
                if extra is None:
                    continue
                cost += extra
            if n not in self.ground.fixed:
                side = self.cut_cost(n, hn, OTHERS[nd] if n_mode != BACK else OTHERS[(-nd[0], -nd[1])])
                if side is None:
                    continue
                if n in goals:  # a goal ends flat: its front row too
                    more = self.cut_cost(n, hn, FRONT[nd])
                    if more is None:
                        continue
                    side += more
                cost += side + abs(hn - self.cur[n]) / STEP * EARTH_COST
                if any((n[0] + a, n[1] + b) in self.paths for a, b in sitelib.N8) and n not in goals:
                    cost += sitelib.HUG
            yield (n, hn, nd, n_mode), cost

    def near_self(self, n, state, parents):
        """Whether n would sit beside the route's own tiles (other than the last one)."""
        s, k = parents[state], 0
        while s is not None and k < SELF_GAP:
            if abs(s[0][0] - n[0]) + abs(s[0][1] - n[1]) <= 1:
                return True
            s, k = parents[s], k + 1
        return False

    @staticmethod
    def unwind(state, parents):
        out = []
        while state is not None:
            out.append((state[0], state[1]))
            state = parents[state]
        return out[::-1]


def profile(steps, fixed):
    """{tile: (height, cap)} for the route's new tiles: a ramp's cap is the way it rises, a flat tile's True."""
    out = {}
    for i, (t, h) in enumerate(steps):
        if t in fixed:
            continue
        cap = True
        for j in (i + 1, i - 1):
            if 0 <= j < len(steps) and steps[j][1] > h:
                m = steps[j][0]
                cap = (m[0] - t[0], m[1] - t[1])
        out[t] = (h, cap)
    return out
