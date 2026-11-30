"""House access, queue lines and kiosk sites over plain tile sets and callbacks (M31 S3).

Moved out of `park.Park` so a park that is not the Bronx Zoo can use them: nothing here reads the replica tables' pieces.
`Ground` carries what routing needs (the path network, which tiles are free, which path tiles a route may run along, a
distance field for the heuristic); `Park` builds one from its own state and delegates.
"""
import heapq
from dataclasses import dataclass, replace
from typing import Callable, NamedTuple, Optional

from . import paths as netpaths, queues
from .tables import DIR_STEP, N4, N8

QUEUE_CONNECTOR_TRIES = 12  # house placements tried with a plain path after the queue, when no queue joins by itself
EXIT_ALTERNATIVES = 4  # exit routes tried per house placement, each joining the network at a different tile
SHOP_REACH = 9  # a kiosk stands at most this many tiles (each way) from the tile it wants
TURN, REUSE, HUG = 2.5, 0.35, 0.9  # route costs: a turn, a step along an existing path, a new tile beside a path


def add(t, d):
    return (t[0] + d[0], t[1] + d[1])


def ring(tiles, radius=1):
    """Tiles within Chebyshev `radius` of `tiles`, the tiles themselves excluded."""
    tiles = set(tiles)
    out = set()
    for t in tiles:
        for dy in range(-radius, radius + 1):
            for dx in range(-radius, radius + 1):
                out.add((t[0] + dx, t[1] + dy))
    return out - tiles


def door_geometry(nw, facing):
    """The two door tiles of a house (3x3 from `nw`, front towards `facing`) and the path tile in front of each. The same
    arithmetic as the loader's LayoutExhibits DoorsOf."""
    out, along = DIR_STEP[facing], DIR_STEP[(facing + 1) % 4]
    front_centre = (nw[0] + 1 + 2 * out[0], nw[1] + 1 + 2 * out[1])
    entrance = add(front_centre, along)
    exit_ = (front_centre[0] - along[0], front_centre[1] - along[1])
    return [entrance, exit_], [add(entrance, out), add(exit_, out)]


@dataclass(frozen=True)
class Ground:
    """A path network and the ground round it. is_free(t, blocked): open ground a new path tile may take. walkable(t): a path
    tile a route may run along. field(): {tile: steps to the network}, the routes' heuristic (empty is plain Dijkstra)."""
    paths: object
    is_free: Callable
    walkable: Callable
    field: Callable = dict

    def on(self, paths):
        """The same ground with another network (the routes and goals of a loop that must not use its own walk)."""
        return replace(self, paths=paths)

    def astar(self, starts, goal_test, heuristic, blocked):
        """Straight-ish route over free tiles (and along the network) from any of `starts` to a tile passing goal_test."""
        paths = self.paths
        frontier = []
        best = {}
        for s in starts:
            heapq.heappush(frontier, (heuristic(s), 0.0, s, -1, None))
            best[(s, -1)] = 0.0
        parents = {}
        while frontier:
            _, g, t, d, parent = heapq.heappop(frontier)
            if g > best.get((t, d), 1e18):
                continue
            parents[(t, d)] = parent
            if goal_test(t):
                path = [t]
                state = parent
                while state is not None:
                    path.append(state[0])
                    state = parents[state]
                return path[::-1]
            for nd, step in enumerate(N4):
                n = add(t, step)
                if not self.is_free(n, blocked) and not (n in paths and self.walkable(n)):
                    continue
                cost = REUSE if n in paths else 1.0
                if n not in paths and any(add(n, o) in paths for o in N8):
                    cost += HUG
                if d != -1 and nd != d:
                    cost += TURN
                ng = g + cost
                if ng < best.get((n, nd), 1e18):
                    best[(n, nd)] = ng
                    heapq.heappush(frontier, (ng + heuristic(n), ng, n, nd, (t, d)))
        return None


class HousePlan(NamedTuple):
    """A house placement and its way in and out: cost first, so plans compare by it."""
    cost: float
    nw: tuple
    facing: int
    doors: list
    fronts: list
    exit_route: list
    queue: list
    connector: list


def exit_routes(ground, exit_front, trial, count=EXIT_ALTERNATIVES):
    """Routes from the exit front to the network: the shortest, then the best ones joining elsewhere (a join on a bend
    or at the end of a run can make a staircase with the route's own corners)."""
    if exit_front in ground.paths:
        return [[exit_front]]
    field, banned, routes = ground.field(), set(), []
    for _ in range(count):
        route = ground.astar([exit_front], lambda t: t in ground.paths and t not in banned, lambda t: field.get(t, 0),
                             trial - {exit_front})
        if route is None:
            break
        routes.append(route)
        banned.add(route[-1])
    return routes


def plan_queue_beside(ground, trial, entrance, exit_front, exit_route, with_connector, allow_stairs):
    """(cost, exit route, queue, connector) for a queue from `entrance` beside this exit route, or None."""
    paths = ground.paths
    new_exit = [t for t in exit_route if t not in paths]
    past_exit = [t for t in new_exit if t != exit_front][:1]
    foreign = paths | set(exit_route) | {exit_front}

    def connect(route):
        kept = trial | set(route) | ring(route[:-1], 1) | set(exit_route)
        ends = [n for n in (add(route[-1], d) for d in N4) if ground.is_free(n, kept)]
        return ground.astar(ends, lambda t: t in paths, lambda t: 0, kept - set(ends)) if ends else None

    planned = queues.plan(entrance, lambda t: ground.is_free(t, trial) and t not in foreign, paths, foreign,
                          {exit_front, *past_exit}, connect if with_connector else None)
    if planned is None:
        return None
    queue, connector = planned
    added = set(exit_route) | set(queue) | set(connector)
    everything = paths | added
    corners = {t for t in everything if netpaths._is_corner(t, everything)}
    if not allow_stairs and any(len(c) >= 3 and c & added for c in netpaths.components(corners)):
        return None
    short = queues.SHORT_PENALTY if len(queue) < queues.MIN_LEN + 1 else 0
    return len(new_exit) + len(queue) + len(connector) + short, exit_route, queue, connector


def plan_house_access(ground, blocked, doors, fronts, with_connector=False, allow_stairs=False):
    """(cost, exit route, queue, connector) for a house with these doors, or None. The exit front joins the network by the
    shortest route; the entrance front starts a queue line (queues.plan) that ends beside the network and keeps clear of
    the exit. A staircase of corner tiles (see Park.straighten_stairs) is refused unless allow_stairs."""
    trial = blocked | ring(doors, 1)
    entrance, exit_front = fronts
    plans = [plan_queue_beside(ground, trial, entrance, exit_front, route, with_connector, allow_stairs)
             for route in exit_routes(ground, exit_front, trial)]
    return min((plan for plan in plans if plan is not None), default=None, key=lambda plan: plan[0])


def house_candidates(ground, owner, rect, free_tile):
    """(steps to the network, nw, facing, doors, fronts) for every 3x3 house in `rect` whose doors are free ground of
    `owner` (free_tile(t, owner)) and whose fronts can take a queue (the entrance) and a path (the exit), best first."""
    field = ground.field()
    candidates = []
    x0, y0, x1, y1 = rect
    for ny in range(y0, y1 - 1):
        for nx in range(x0, x1 - 1):
            for facing in sorted(DIR_STEP):
                doors, fronts = door_geometry((nx, ny), facing)
                if any(not free_tile(t, owner) or t in ground.paths for t in doors):
                    continue
                # the entrance front is a queue tile, so it is new ground; the exit front may be on the network
                if not free_tile(fronts[0]) or fronts[0] in ground.paths or not (
                        free_tile(fronts[1]) or fronts[1] in ground.paths):
                    continue
                candidates.append((min(field.get(t, 99) for t in fronts), (nx, ny), facing, doors, fronts))
    candidates.sort(key=lambda c: (c[0], c[1], c[2]))
    return candidates


def place_house(ground, owner, rect, free_tile, blocked) -> Optional[HousePlan]:
    """The cheapest house in `rect` with a queue line and an exit joined to the network, or None. Plans in order of
    preference: a queue that joins by itself, then one that ends in a plain path (a connector); a staircase of corner
    tiles is the last resort of either."""
    candidates = house_candidates(ground, owner, rect, free_tile)
    best = None
    passes = ((False, False, candidates), (True, False, candidates[:QUEUE_CONNECTOR_TRIES]),
              (False, True, candidates), (True, True, candidates[:QUEUE_CONNECTOR_TRIES]))
    for connect, stairs, tries in passes:
        for _, nw, facing, doors, fronts in tries:
            plan = plan_house_access(ground, blocked, doors, fronts, connect, stairs)
            if plan is not None and (best is None or plan[0] < best.cost):
                best = HousePlan(plan[0], nw, facing, doors, fronts, plan[1], plan[2], plan[3])
        if best is not None:
            break  # a connector (a plain path after the queue) is the second resort
    return best


def queue_join(queue, paths):
    """The walking path tile a queue ends beside."""
    return next(m for m in (add(queue[-1], d) for d in N4) if m in paths and m not in queue)


def place_shop(ground, want, blocked, taken):
    """(tile, facing) for a kiosk nearest `want` on free ground beside the network and clear of the kiosks in `taken`, or
    None. Facing is the first direction (DIR_STEP order) with a path tile in front."""
    best = None
    for dy in range(-SHOP_REACH, SHOP_REACH + 1):
        for dx in range(-SHOP_REACH, SHOP_REACH + 1):
            t = (want[0] + dx, want[1] + dy)
            if not ground.is_free(t, blocked) or t in ground.paths or t in taken or ring([t], 1) & taken:
                continue
            for direction, step in DIR_STEP.items():
                if add(t, step) in ground.paths:
                    d = (dx * dx + dy * dy, t, direction)
                    if best is None or d < best:
                        best = d
                    break
    return None if best is None else (best[1], best[2])
