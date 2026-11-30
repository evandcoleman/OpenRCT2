"""The main path network of a fictional zoo (M31 S5 fix round): a circuit through the land, cross paths and the spine.

The circuit visits WAYPOINTS round the land's centre, each at CIRCUIT_REACH of the way from the centre to the land's edge
along its ray, and joins them by least-cost routes that grade the ground they cross (grade.Router: level runs and
standard one-step ramps, cut and filled within a budget, few turns), so terrain sets its shape and broken slope does not
stop it. Each route's tiles are fixed in the ground as it is laid, so later routes and pads keep them as they are.
Where two waypoints stand on land that water parts (a delta's channels, a river), a straight bridge deck joins them, built
as Bronx's are (replica/bridges.py): the deck at the water level + HEADROOM, two bank tiles under each end dug to the
water level, and each landing flat at the deck's height on the third shore ring, so the deck clears the ground by a step.
The spine is laid first, from the gate to the nearest waypoint it reaches (so the circuit cannot box the entrance in), and
the circuit starts there. Cross paths join opposite waypoints through the middle. Where the way back is cut (water no deck
spans), loose ends are closed into loops where a route exists and pruned otherwise, so no walk is a dead end.
"""
import math
from dataclasses import dataclass, field
from typing import List

from replica.bridges import near_water

from . import grade
from . import site as sitelib
from . import terrain as ft

WAYPOINTS = {64: 8, 96: 10, 128: 12}
CROSS_PATHS = {64: 1, 96: 2, 128: 3}
CIRCUIT_REACH = 0.62
SNAP = 8  # how far a waypoint may move from its ray point to stand on flat, dry ground
WAYPOINT_GAP = 6
MIN_PART = 120  # land smaller than this (an islet, a sliver between channels) gets no waypoint
HEADROOM = 4
DECK_HEIGHT = ft.WATER_LEVEL + HEADROOM
MAX_DECK = 14
DECK_TRIES = 12
LANDING_CLEAR = 2  # a landing stands beyond the first two shore rings


@dataclass(frozen=True)
class Deck:
    start: tuple
    end: tuple
    height: int
    landings: tuple

    @property
    def tiles(self):
        (x0, y0), (x1, y1) = self.start, self.end
        return [(x, y) for y in range(min(y0, y1), max(y0, y1) + 1) for x in range(min(x0, x1), max(x0, x1) + 1)]


@dataclass
class Network:
    paths: set = field(default_factory=set)
    decks: List[Deck] = field(default_factory=list)
    order: list = field(default_factory=list)  # path tiles in the order laid (the circuit first), to spread pieces along
    waypoints: list = field(default_factory=list)


def land_of(site):
    n = site.size
    return {t for t in site.slopes if 2 <= t[0] < n - 2 and 2 <= t[1] < n - 2 and t not in site.wet
            and site.height(t) <= ft.BUILD_CEILING}


def parts_of(land):
    """{tile: part index} of the 4-connected parts of `land`, largest part first, and each part's size."""
    left, parts = set(land), []
    for start in sorted(land):
        if start not in left:
            continue
        part, todo = {start}, [start]
        left.discard(start)
        while todo:
            x, y = todo.pop()
            for dx, dy in sitelib.N4:
                m = (x + dx, y + dy)
                if m in left:
                    left.discard(m)
                    part.add(m)
                    todo.append(m)
        parts.append(part)
    parts.sort(key=lambda p: (-len(p), min(p)))
    return {t: i for i, p in enumerate(parts) for t in p}, [len(p) for p in parts]


def waypoints(site, land, part_of, sizes, front, avoid, count):
    """The circuit's waypoints in order round the land's centre, starting with the one nearest the gate."""
    big = {t for t in land if sizes[part_of[t]] >= MIN_PART}
    cx = sum(t[0] for t in big) / len(big)
    cy = sum(t[1] for t in big) / len(big)
    good = {t for t in big if site.flat(t) and t not in avoid
            and not any((t[0] + dx, t[1] + dy) in site.wet for dx, dy in sitelib.N8)}
    out = []
    for k in range(count):
        angle = 2 * math.pi * k / count
        dx, dy = math.cos(angle), math.sin(angle)
        far, r = 0.0, 0.5
        while 0 <= cx + r * dx < site.size and 0 <= cy + r * dy < site.size:
            if (round(cx + r * dx), round(cy + r * dy)) in big:
                far = r
            r += 0.5
        px, py = cx + CIRCUIT_REACH * far * dx, cy + CIRCUIT_REACH * far * dy
        near = [(math.hypot(t[0] - px, t[1] - py), t) for t in good
                if abs(t[0] - px) <= SNAP and abs(t[1] - py) <= SNAP]
        if not near:
            continue
        tile = min(near)[1]
        if all(abs(tile[0] - o[0]) + abs(tile[1] - o[1]) >= WAYPOINT_GAP for o in out):
            out.append(tile)
    if len(out) < 3:
        return out
    first = min(range(len(out)), key=lambda i: (abs(out[i][0] - front[0]) + abs(out[i][1] - front[1]), i))
    return out[first:] + out[:first]


# -- bridges --
def deck_options(site, part_of, near2, a_part, b_part, wp_a, wp_b, blocked):
    """(cost, landing a, step, deck tiles, landing b) for every straight crossing from part a to part b, cheapest first."""
    n = site.size
    out = []
    for a in sorted(t for t, p in part_of.items() if p == a_part and t not in near2):
        for d in sitelib.N4:
            t = (a[0] + d[0], a[1] + d[1])
            if t not in near2:
                continue
            deck = []
            while len(deck) <= MAX_DECK and 2 <= t[0] < n - 2 and 2 <= t[1] < n - 2 and t in near2:
                deck.append(t)
                t = (t[0] + d[0], t[1] + d[1])
            b = t
            if part_of.get(b) != b_part or b in near2 or not any(x in site.wet for x in deck):
                continue
            ends = [a, (a[0] - d[0], a[1] - d[1]), b, (b[0] + d[0], b[1] + d[1])]
            if any(x in blocked or x in near2 or part_of.get(x) not in (a_part, b_part) for x in ends):
                continue
            if any(x not in site.wet and part_of.get(x) not in (a_part, b_part) for x in deck) or set(deck) & blocked:
                continue
            cost = 4 * len(deck) + abs(a[0] - wp_a[0]) + abs(a[1] - wp_a[1]) + abs(b[0] - wp_b[0]) + abs(b[1] - wp_b[1])
            out.append((cost, a, d, deck, b))
    out.sort()
    return out


def plan_deck(ground, site, part_of, near2, wp_a, wp_b, blocked):
    """The cheapest crossing between the parts of wp_a and wp_b whose ground can be shaped for it and whose landings can
    still be reached from the waypoints over the shaped ground (fixed in `ground`)."""
    for _, a, d, deck, b in deck_options(site, part_of, near2, part_of[wp_a], part_of[wp_b], wp_a, wp_b, blocked)[:DECK_TRIES]:
        behind_a, behind_b = (a[0] - d[0], a[1] - d[1]), (b[0] + d[0], b[1] + d[1])
        entries = {t: (DECK_HEIGHT, True) for t in (a, behind_a, b, behind_b)}
        # the deck's bank tiles and the tiles either side of them at the water level, so no deck tile is lifted by settling
        e = (abs(d[1]), abs(d[0]))
        bank = [t for t in deck if t not in site.wet]
        sides = [(t[0] + k * e[0], t[1] + k * e[1]) for t in deck for k in (-1, 1)]
        entries.update({t: (ft.WATER_LEVEL, False) for t in bank + sides if t not in site.wet and t not in entries})
        if any(t in ground.fixed for t in entries):
            continue
        cliffs = [frozenset((end, (first[0] + k * e[0], first[1] + k * e[1])))
                  for end, first in ((a, deck[0]), (b, deck[-1])) for k in (-1, 0, 1)]
        saved = ground.snapshot()
        if not ground.fix(entries, cliffs):
            continue
        shaped = ground.site()
        keep_off = blocked | set(deck) | set(sides)
        router = grade.Router(ground, set())
        if all(router.route([end], {resnap(shaped, w, part_of, keep_off)}, keep_off - {end})
               for end, w in ((a, wp_a), (b, wp_b))):
            return Deck(deck[0], deck[-1], DECK_HEIGHT, (a, b))
        ground.restore(saved)
    return None


# -- the circuit --
def plan(ground, gate, blocked, entrance_zone):
    """The network on `ground` (bridges levelled into it), its routes off `blocked` and its waypoints and decks out of
    `entrance_zone`. Raises ValueError when no circuit can be laid."""
    size = ground.size
    site = ground.site()
    land = land_of(site)
    part_of, sizes = parts_of(land)
    near2 = near_water(site.wet, LANDING_CLEAR)
    wps = waypoints(site, land, part_of, sizes, gate.front, entrance_zone, WAYPOINTS[size])
    if len(wps) < 3:
        raise ValueError("too little land for a circuit")
    net = Network()
    blocked = set(blocked)
    legs = []
    for i, w in enumerate(wps):
        nxt = wps[(i + 1) % len(wps)]
        deck = None
        if part_of[w] != part_of[nxt]:
            deck = plan_deck(ground, site, part_of, near2, w, nxt, blocked | entrance_zone | set(wps))
            if deck:
                blocked |= set(deck.tiles) | {(x + dx, y + dy) for x, y in deck.tiles for dx, dy in sitelib.N4
                                               if (x + dx, y + dy) not in deck.landings}
        legs.append((deck, nxt))
    site = ground.site()
    # a bridge's earthworks can tilt a waypoint: it moves to the nearest flat tile of its part
    moved = {w: resnap(site, w, part_of, blocked) for w in wps}
    wps = [moved[w] for w in wps]
    legs = [(deck, moved[nxt]) for deck, nxt in legs]
    # the spine goes first, so the circuit cannot box the entrance in: to the nearest waypoint it reaches
    first = next((i for i in sorted(range(len(wps)), key=lambda i: (min(i, len(wps) - i), i))
                  if lay(ground, net, [gate.front], {wps[i]}, (blocked | set(wps)) - {gate.front, wps[i]})),
                 None)
    if first is None:
        raise ValueError("no route from the gate to the circuit")
    if first:  # the circuit starts where the spine landed
        wps, legs = rotate(wps, legs, first)
    lay_circuit(ground, net, wps, legs, blocked)
    lay_cross_paths(ground, net, CROSS_PATHS[size], blocked)
    close_spurs(ground, net, blocked, keep={gate.front})
    prune(ground, net, keep={gate.front})
    if len(net.paths) <= 1:  # pruning a tree leaves only the gate's front: no loop survived
        raise ValueError("the network has no loop")
    return net, ground.site()


def rotate(wps, legs, k):
    """The circuit's waypoints from the k-th, the legs turned with them (leg i runs from waypoint i to waypoint i + 1,
    over its deck if it has one)."""
    return wps[k:] + wps[:k], legs[k:] + legs[:k]


def lay(ground, net, starts, goals, blocked, reuse=False, budget=grade.MAX_EXPANSIONS):
    """Routes from `starts` to `goals`, fixes the route's ground and adds it to the network; the route's tiles, or None.
    With `reuse`, a graded route over new ground is tried first, then one on the ground as it lies that may run along the
    network."""
    steps = grade.Router(ground, net.paths).route(starts, goals, blocked, budget)
    if steps is None and reuse:
        site = ground.site()
        tiles = sitelib.route(site, starts, set(goals), blocked, net.paths, reuse=True)
        steps = [(t, site.height(t)) for t in tiles] if tiles else None
    if steps is None or not ground.fix(grade.profile(steps, ground.fixed)):
        return None
    tiles = [t for t, _ in steps]
    add(net, tiles)
    return tiles


def degree_of(net):
    partner = {a: b for d in net.decks for a, b in (d.landings, d.landings[::-1])}

    def degree(t):
        return sum((t[0] + dx, t[1] + dy) in net.paths for dx, dy in sitelib.N4) + (partner.get(t) in net.paths)
    return degree


def spur_of(net, tip, degree):
    """The tiles from a dead-end tip back to (not including) the first junction."""
    spur, t = [tip], tip
    while True:
        nxt = [m for m in ((t[0] + dx, t[1] + dy) for dx, dy in sitelib.N4) if m in net.paths and m not in spur]
        if len(nxt) != 1 or degree(nxt[0]) > 2:
            return spur
        t = nxt[0]
        spur.append(t)


def close_spurs(ground, net, blocked, keep):
    """Turns each dead-end spur into part of a loop by a new route from its tip to the network beyond it, where one exists."""
    degree = degree_of(net)
    for tip in [t for t in net.order if t not in keep and degree(t) <= 1]:
        if tip not in net.paths or degree(tip) > 1:
            continue
        spur = spur_of(net, tip, degree)
        goals = net.paths - set(spur) - keep
        lay(ground, net, [tip], goals, blocked, budget=grade.OPTIONAL_EXPANSIONS)


def prune(ground, net, keep):
    """Drops dead-end spurs (a leg that walked back along the path it came by leaves its waypoint a tip), tip by tip, but
    for `keep` (the gate's front). A landing's deck counts as a neighbour: a pruned landing takes its partner's turn next,
    and a deck that loses a landing is dropped."""
    degree = degree_of(net)
    partner = {a: b for d in net.decks for a, b in (d.landings, d.landings[::-1])}
    tips = [t for t in net.order if t not in keep and degree(t) <= 1]
    while tips:
        t = tips.pop()
        if t not in net.paths or t in keep or degree(t) > 1:
            continue
        net.paths.discard(t)
        ground.fixed.pop(t, None)
        tips.extend(m for m in ((t[0] + dx, t[1] + dy) for dx, dy in sitelib.N4) if m in net.paths)
        if partner.get(t) in net.paths:
            tips.append(partner[t])
    net.order = [t for t in net.order if t in net.paths]
    net.waypoints = [t for t in net.waypoints if t in net.paths]
    net.decks = [d for d in net.decks if all(end in net.paths for end in d.landings)]
    if not ground.rebuild():
        raise ValueError("the network's ground clashes after pruning")


def resnap(site, w, part_of, blocked):
    if site.flat(w):
        return w
    near = [(abs(t[0] - w[0]) + abs(t[1] - w[1]), t) for t in part_of
            if part_of[t] == part_of[w] and abs(t[0] - w[0]) <= SNAP and abs(t[1] - w[1]) <= SNAP and site.flat(t)
            and t not in blocked]
    return min(near)[1] if near else w


def add(net, tiles):
    for t in tiles:
        if t not in net.paths:
            net.paths.add(t)
            net.order.append(t)


def lay_circuit(ground, net, wps, legs, blocked):
    """Routes wp0 -> wp1 -> ... -> wp0, over each leg's deck where it has one; a waypoint no route reaches is skipped."""
    current = wps[0]
    if current not in ground.fixed and not ground.fix({current: (ground.site().height(current), True)}):
        raise ValueError("the circuit's first waypoint cannot be held flat")
    add(net, [current])
    net.waypoints.append(current)
    others = set(wps)
    for deck, target in legs:
        avoid = blocked | (others - {target, current})
        if deck is not None:
            a, b = deck.landings
            if lay(ground, net, [current], {a}, avoid, reuse=True) is None:
                continue
            net.decks.append(deck)
            add(net, [b])
            current = b
        if lay(ground, net, [current], {target}, avoid, reuse=True) is None:
            continue
        current = target
        if target not in net.waypoints:
            net.waypoints.append(target)
    if current != wps[0]:  # the way back is cut (water no deck spans): the loose end is closed or pruned later
        lay(ground, net, [current], net.paths - {current}, blocked, reuse=True)
    if len(net.waypoints) < 3:
        raise ValueError("the circuit reaches fewer than three waypoints")


CROSS_REACH = 3  # a cross path may leave or join the circuit this near its waypoint (a corner waypoint faces outward)


def near(net, w):
    return sorted(t for t in net.paths if max(abs(t[0] - w[0]), abs(t[1] - w[1])) <= CROSS_REACH)


def lay_cross_paths(ground, net, count, blocked):
    """Up to `count` routes between waypoints across the circuit, the most opposite pairs first."""
    wps = net.waypoints
    k = len(wps)
    pairs = sorted(((i, (i + k // 2) % k) for i in range(k)), key=lambda p: ((p[0] * 2) % k, p))
    laid, used = 0, set()
    for i, j in pairs:
        if laid >= count:
            break
        if i in used or j in used:
            continue
        if lay(ground, net, near(net, wps[i]), set(near(net, wps[j])), blocked,
               budget=grade.OPTIONAL_EXPANSIONS) is not None:
            used |= {i, j}
            laid += 1
