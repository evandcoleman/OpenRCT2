"""Visitor path network from OSM footways (M29 D-3771). Stdlib only, deterministic.

Footway filter. The Overpass pull holds 708 `highway~footway|path|pedestrian|steps` ways, but 493 of them are city
sidewalks and street crossings around the zoo (`footway=sidewalk|crossing`) and 13 are traffic islands. Keeping them
would draw Fordham Road and Southern Boulevard into the park. `keep_footway` keeps a way only when it is a
footway/path/pedestrian line that is not a sidewalk, crossing, traffic island or access aisle (a `bridge=yes` sidewalk
is kept: inside the zoo box those are the Bronx River Gate approach over the river), has no `access=no`, is
not a tunnel, covered passage or indoor way, and (in `footway_polylines`) lies inside the zoo box (cut at the Fordham Road Gate). Steps are dropped too:
the tile network has no stairs, the engine builds slopes. 203 ways remain; those inside the box are the zoo's own walks
(Zoo Center Path, Mitsubishi Riverwalk, the dam portage and the service tracks). Polygons are plazas, not lines.

Pipeline: project, Douglas-Peucker at 0.75 tile, each segment becomes one axis run or an L (long diagonals are cut
into L chunks so a run never drifts more than a few tiles), short jogs are collapsed so there are no staircases, union
into a tile set, thin 2x2 blocks outside plazas, prune dead ends under 4 tiles that are not at a target, join the
components (and every target) with a turn-penalised shortest path, then decompose into straight runs and mark runs over
water or dips as bridge candidates.
"""
import heapq
from dataclasses import dataclass
from functools import lru_cache

from . import osm, outlines

ZOO_BOX = (2, 17, 96, 155)  # REFERENCE section 1 (x 2-96, y 0-155), cut at the Fordham Road Gate: north of it is the street
DP_EPSILON = 0.75
CHUNK = 4  # an L chunk spans about this many tiles on its short side
JOG = 2  # a run this short between two corners is a staircase step and gets collapsed
MIN_DEAD_END = 4
TARGET_REACH = 2  # a dead end this close to a target is the stub to it
PEN_COST, WATER_COST, TURN_COST = 3, 30, 3
BLOCKED_COST = 400  # tiles the emitter reserved (pens, footprints): a join route only crosses one when nothing else links
JOIN_MAX_COST = 24  # a loose piece farther than this from the network (and with no target) is dropped
DECK_CLEARANCE = 2  # bridge deck sits this many height steps above the higher of water level and rim
DIP_DEPTH = 2  # ground this far under both landings counts as a dip

# Places the network must reach (REFERENCE sections 3 and 4, H or M confidence): gates, plus one point per big exhibit.
TARGETS = (
    ("Fordham Road Gate", (47, 18)), ("Southern Boulevard Gate", (10, 56)), ("Zoo Entrance", (19, 61)),
    ("Bronx River Gate", (72, 40)), ("Asia Gate", (49, 135)), ("Fountain Circle", (44, 31)),
    ("Tiger Valley Pavilion", (50, 60)), ("Flamingos", (19, 84)), ("World of Reptiles", (36, 80)),
    ("Bears", (45, 86)), ("World of Darkness", (44, 98)), ("Edge of the Forest", (15, 92)),
    ("African Wild Dogs", (20, 103)), ("Lions", (45, 109)),
)
_EXCLUDED_FOOTWAY = {"sidewalk", "crossing", "traffic_island", "access_aisle"}
_EXCLUDED_TUNNEL = {"building_passage", "covered", "yes"}


def _is_gate_bridge(p):
    """A `bridge=yes` sidewalk is a real way over the river (the Bronx River Gate approach), not a street edge."""
    return p.get("footway") == "sidewalk" and p.get("bridge") == "yes"


def keep_footway(feature):
    p = feature["properties"]
    return (p.get("highway") in ("footway", "path", "pedestrian")
            and (p.get("footway") not in _EXCLUDED_FOOTWAY or _is_gate_bridge(p))
            and p.get("access") != "no"
            and p.get("tunnel") not in _EXCLUDED_TUNNEL
            and p.get("indoor") not in ("yes", "room", "corridor")
            and feature["geometry"]["type"] == "LineString")


def _inside(p, box):
    return box[0] <= p[0] <= box[2] and box[1] <= p[1] <= box[3]


def footway_polylines(features, box=ZOO_BOX):
    """Projected polylines of the kept footways, cut where they leave the zoo box."""
    out = []
    for f in features:
        if not keep_footway(f):
            continue
        for line in osm.lines(f):
            piece = []
            for p in line:
                if _inside(p, box):
                    piece.append(p)
                else:
                    out.append(piece)
                    piece = []
            out.append(piece)
    return [p for p in out if len(p) >= 2]


def douglas_peucker(points, epsilon=DP_EPSILON):
    if len(points) < 3:
        return list(points)
    (ax, ay), (bx, by) = points[0], points[-1]
    length = ((bx - ax) ** 2 + (by - ay) ** 2) ** 0.5

    def dist(p):
        if length == 0:
            return ((p[0] - ax) ** 2 + (p[1] - ay) ** 2) ** 0.5
        return abs((bx - ax) * (ay - p[1]) - (ax - p[0]) * (by - ay)) / length

    far = max(range(1, len(points) - 1), key=lambda i: dist(points[i]))
    if dist(points[far]) <= epsilon:
        return [points[0], points[-1]]
    return douglas_peucker(points[:far + 1], epsilon)[:-1] + douglas_peucker(points[far:], epsilon)


def axis_tiles(a, b):
    """Tiles of the axis-aligned run a..b inclusive."""
    (x0, y0), (x1, y1) = a, b
    if x0 == x1:
        step = 1 if y1 >= y0 else -1
        return [(x0, y) for y in range(y0, y1 + step, step)]
    step = 1 if x1 >= x0 else -1
    return [(x, y0) for x in range(x0, x1 + step, step)]


def _l_corner(a, b, soft):
    """The corner of the L a->b whose legs cross fewer water/pen tiles, ties broken toward the open side."""
    def score(c):
        legs = axis_tiles(a, c) + axis_tiles(c, b)
        near = [(c[0] + dx, c[1] + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)]
        return (sum(t in soft for t in legs), sum(t in soft for t in near))
    return min(((b[0], a[1]), (a[0], b[1])), key=score)


def _normalise(corners):
    out = []
    for c in corners:
        if not out or out[-1] != c:
            out.append(c)
    i = 1
    while i < len(out) - 1:
        a, b, c = out[i - 1], out[i], out[i + 1]
        same_x, same_y = a[0] == b[0] == c[0], a[1] == b[1] == c[1]
        if (same_x and min(a[1], c[1]) <= b[1] <= max(a[1], c[1])) or (same_y and min(a[0], c[0]) <= b[0] <= max(a[0], c[0])):
            del out[i]
        else:
            i += 1
    return out


def _l_chain(a, b, soft):
    dx, dy = b[0] - a[0], b[1] - a[1]
    if dx == 0 or dy == 0:
        return [a, b]
    n = max(1, round(min(abs(dx), abs(dy)) / CHUNK))
    stops = [a] + [(round(a[0] + dx * i / n), round(a[1] + dy * i / n)) for i in range(1, n)] + [b]
    out = [a]
    for p, q in zip(stops, stops[1:]):
        if p[0] != q[0] and p[1] != q[1]:
            out.append(_l_corner(p, q, soft))
        out.append(q)
    return out


def _collapse_jogs(corners, soft):
    corners = _normalise(corners)
    while True:
        k = next((k for k in range(1, len(corners) - 2)
                  if abs(corners[k][0] - corners[k + 1][0]) + abs(corners[k][1] - corners[k + 1][1]) <= JOG), None)
        if k is None:
            return corners
        a, d = corners[k - 1], corners[k + 2]
        mid = [] if a[0] == d[0] or a[1] == d[1] else [_l_corner(a, d, soft)]
        corners = _normalise(corners[:k] + mid + corners[k + 2:])


def snap_polyline(points, soft):
    """Axis-run corner tiles for one projected polyline (endpoints stay on their OSM tiles)."""
    tiles = _normalise([osm.tile_of(p) for p in douglas_peucker(points)])
    if len(tiles) < 2:
        return tiles
    corners = [tiles[0]]
    for a, b in zip(tiles, tiles[1:]):
        corners += _l_chain(a, b, soft)[1:]
    return _collapse_jogs(corners, soft)


def corners_to_tiles(corners):
    out = set()
    for a, b in zip(corners, corners[1:]):
        out.update(axis_tiles(a, b))
    return out


def neighbours(t, tiles):
    x, y = t
    return [n for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)) if n in tiles]


def components(tiles):
    seen, out = set(), []
    for start in sorted(tiles):
        if start in seen:
            continue
        comp, stack = set(), [start]
        while stack:
            t = stack.pop()
            if t not in comp:
                comp.add(t)
                stack.extend(n for n in neighbours(t, tiles) if n not in comp)
        seen |= comp
        out.append(frozenset(comp))
    return out


def _stays_connected(t, tiles):
    """True when removing t leaves its neighbours in one piece."""
    ns = neighbours(t, tiles)
    if len(ns) < 2:
        return True
    rest = tiles - {t}
    seen, stack = set(), [ns[0]]
    while stack:
        n = stack.pop()
        if n not in seen:
            seen.add(n)
            stack.extend(m for m in neighbours(n, rest) if m not in seen)
    return all(n in seen for n in ns)


def thin(tiles, keep):
    """Remove tiles from fully-filled 2x2 blocks (skipping `keep` tiles) while the network stays connected."""
    tiles = set(tiles)
    changed = True
    while changed:
        changed = False
        for x, y in sorted(tiles):
            block = [(x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)]
            if not all(t in tiles for t in block):
                continue
            for t in sorted((t for t in block if t not in keep), key=lambda t: (len(neighbours(t, tiles)), t)):
                if _stays_connected(t, tiles):
                    tiles.discard(t)
                    changed = True
                    break
    return tiles


def _near(t, pts, reach=TARGET_REACH):
    return any(max(abs(t[0] - p[0]), abs(t[1] - p[1])) <= reach for p in pts)


def prune(tiles, targets):
    """Remove dead-end tails shorter than MIN_DEAD_END tiles unless the dead end is at a target."""
    tiles = set(tiles)
    while True:
        removed = False
        for end in sorted(t for t in tiles if len(neighbours(t, tiles)) <= 1):
            if end not in tiles or _near(end, targets):
                continue
            chain, prev, cur = [end], None, end
            while True:
                nxt = [n for n in neighbours(cur, tiles) if n != prev]
                if len(nxt) != 1:
                    break
                prev, cur = cur, nxt[0]
                if len(neighbours(cur, tiles)) != 2:
                    break
                chain.append(cur)
            if len(chain) < MIN_DEAD_END:
                tiles.difference_update(chain)
                removed = True
        if not removed:
            return tiles


def join_path(starts, goals, cost):
    """Cheapest route from any start tile to any goal tile; each step costs 1 + cost(tile), each turn TURN_COST.
    Returns (total cost, tiles from a start to the goal) or (None, [])."""
    heap, best, parent, counter = [], {}, {}, 0
    for s in sorted(starts):
        best[(s, -1)] = 0
        heapq.heappush(heap, (0, counter, s, -1))
    dirs = ((1, 0), (-1, 0), (0, 1), (0, -1))
    while heap:
        c, _, t, d = heapq.heappop(heap)
        if c > best.get((t, d), c):
            continue
        if t in goals and t not in starts:
            route, state = [], (t, d)
            while state in parent or state[1] == -1:
                route.append(state[0])
                if state[1] == -1 and state not in parent:
                    break
                state = parent[state]
            return c, route[::-1]
        for nd, (dx, dy) in enumerate(dirs):
            n = (t[0] + dx, t[1] + dy)
            if not osm.in_grid(n):
                continue
            nc = c + 1 + cost(n) + (TURN_COST if d not in (-1, nd) else 0)
            if nc < best.get((n, nd), 1 << 60):
                best[(n, nd)] = nc
                parent[(n, nd)] = (t, d)
                counter += 1
                heapq.heappush(heap, (nc, counter, n, nd))
    return None, []


def _join_all(tiles, targets, cost):
    """Merge components into one network. A loose piece joins when it holds a target or sits within JOIN_MAX_COST of the
    network, otherwise it is dropped; every target not on the network is then linked to it."""
    comps = sorted(components(tiles), key=lambda c: (-len(c), min(c)))
    net = set(comps[0])
    for comp in comps[1:]:
        c, route = join_path(comp, net, cost)
        if c is not None and (c <= JOIN_MAX_COST or any(_near(t, targets) for t in comp)):
            net |= comp | set(route)
    for t in sorted(targets):
        if t not in net:
            c, route = join_path({t}, net, cost)
            if c is None:
                raise ValueError(f"no route from target {t} to the path network")
            net |= set(route) | {t}
    return net


@dataclass(frozen=True)
class Bridge:
    gap: tuple  # tiles to span (wet or dip), in order along the run
    landings: tuple  # the dry tile on each end
    wet: tuple  # the wet tiles within the gap (empty for a pure dip)
    deck: int  # deck height in height steps


def bridge_candidates(tiles, wet, ground=None, water_level=None):
    """Bridge candidates in a path tile set. A wet gap is a connected stretch of wet path tiles with dry path tiles at its
    ends (the stretch may bend; S8b splits it into straight runs). A dip is a stretch of a straight run that lies
    DIP_DEPTH under both rims (needs `ground`). Deck = max(water level, higher rim) + DECK_CLEARANCE."""
    tiles = set(tiles)
    ground = ground or (lambda t: 0)
    level = water_level or (lambda t: 0)
    out = []
    for comp in components({t for t in tiles if t in wet}):
        landings = tuple(sorted({n for t in comp for n in neighbours(t, tiles)} - comp))
        if len(landings) < 2:
            continue
        deck = max(max(level(t) for t in comp), max(ground(t) for t in landings)) + DECK_CLEARANCE
        out.append(Bridge(_walk(comp, landings[0], tiles), landings, tuple(sorted(comp)), deck))
    for axis in (0, 1):
        lines = {}
        for t in sorted(tiles, key=lambda t: (t[1 - axis], t[axis])):
            lines.setdefault(t[1 - axis], []).append(t)
        for line in lines.values():
            runs, cur = [], [line[0]]
            for t in line[1:]:
                if t[axis] == cur[-1][axis] + 1:
                    cur.append(t)
                else:
                    runs.append(cur)
                    cur = [t]
            runs.append(cur)
            for run in runs:
                out.extend(_dips(run, wet, ground))
    return sorted(out, key=lambda b: b.gap)


def _walk(comp, landing, tiles):
    """The tiles of a wet stretch in path order, starting beside `landing`."""
    cur = next(n for n in neighbours(landing, tiles) if n in comp)
    order, seen = [], set()
    while cur is not None:
        order.append(cur)
        seen.add(cur)
        cur = next((n for n in neighbours(cur, comp) if n not in seen), None)
    return tuple(order)


def _dips(run, wet, ground):
    found, k = [], 1
    while k < len(run) - 1:
        a, e = run[k - 1], k
        while e < len(run) - 1 and ground(run[e]) <= ground(a) - DIP_DEPTH:
            e += 1
        gap = run[k:e]
        if gap and ground(run[e]) - DIP_DEPTH >= max(ground(t) for t in gap) and not any(t in wet for t in gap):
            found.append(Bridge(tuple(gap), (a, run[e]), (), max(ground(a), ground(run[e])) + DECK_CLEARANCE))
        k = max(e, k + 1)
    return found


def destair(tiles, soft):
    """Replace every chain of three or more adjacent corner tiles (a staircase) with one L between the tiles on either
    side of it. Corner tiles have exactly two neighbours that are not in line, so nothing branches off the chain."""
    tiles = set(tiles)
    while True:
        corners = {t for t in tiles if _is_corner(t, tiles)}
        chain = next((c for c in components(corners) if len(c) >= 3), None)
        if chain is None:
            return tiles
        ends = sorted({n for t in chain for n in neighbours(t, tiles)} - chain)
        tiles -= chain
        if len(ends) == 2:
            a, b = ends
            mid = [] if a[0] == b[0] or a[1] == b[1] else [_l_corner(a, b, soft)]
            tiles |= corners_to_tiles([a] + mid + [b])


def _is_corner(t, tiles):
    ns = neighbours(t, tiles)
    return len(ns) == 2 and ns[0][0] != ns[1][0] and ns[0][1] != ns[1][1]


@dataclass(frozen=True)
class Network:
    tiles: frozenset
    bridges: tuple


def build_network(polylines, soft, plazas, targets, wet, ground=None, water_level=None, blocked=frozenset()):
    """The full pipeline. `soft` = tiles to route around (water, pens); `targets` = tiles the network must reach;
    `blocked` = tiles the network must not use at all (the emitter's fixed pens and footprints): they are cut out of the
    snapped footways and joins route around them."""
    blocked = frozenset(blocked)
    tiles = set()
    for line in polylines:
        tiles |= corners_to_tiles(snap_polyline(line, soft))
    tiles -= blocked
    tiles = prune(thin(tiles, set(targets) | set(plazas)), targets)
    cost = lambda t: (BLOCKED_COST if t in blocked else WATER_COST if t in wet else PEN_COST if t in soft else 0)  # noqa: E731
    tiles = _join_all(destair(_join_all(tiles, targets, cost), soft), targets, cost)  # destair may cut a target stub
    for _ in range(3):  # destair and the joins may still have stepped on a blocked tile
        if not tiles & blocked:
            break
        tiles = _join_all(tiles - blocked, targets, cost)
    tiles = prune(tiles, targets)
    return Network(frozenset(tiles), tuple(bridge_candidates(tiles, wet, ground, water_level)))


@lru_cache(maxsize=None)
def default_network():
    """The Bronx Zoo network from the committed OSM extract, routed around water and the zone outlines."""
    wet = osm.water_tiles()
    pens = frozenset().union(*(r.tiles for regs in outlines.zone_regions().values() for r in regs))
    polylines = footway_polylines(osm.load_features("footways"))
    return build_network(polylines, wet | pens, osm.plaza_tiles(), [t for _, t in TARGETS], wet)
