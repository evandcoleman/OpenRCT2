"""The replica's piece placement and terrain solving (M29 S8b). Pieces are the v0 pens, the reserved footprints, houses,
moats, kiosks and the OSM path network; `Park` lays them out and solves the ground under them.

Order: water bodies and reserved footprints, the OSM path network (cut around fixed pieces), bridge decks over water,
houses, the aviary, moats and gate spurs on the v0 pen rects, kiosks, the pens grown over their zone outlines, then the
height solve (shore rings, flat classes, one-step slopes) that `validate.check` re-derives with the loader's own rules.
"""
import heapq
import math
import os
import sys
from collections import deque

from . import bridges, monorail, outlines, osm, pens as penlib, queues, regions, vegetation, water
from . import paths as netpaths
from .tables import (AVIARY, DIR_STEP, GAP, GATES, HOUSES, MIN_FLAT, MOATS, N4, N8, PENS, RESERVED, RESERVED_BOXES,
                     MAIN_GATE, SHOPS, SIZE, STEP, WALL_FLOOR, EAST, NORTH, SOUTH, WEST, STEEL)

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = osm.SOURCES
BIG = 10 ** 6
# Pens that keep exactly their v0 rect: a pool pane (glass) needs a single-rect pen.
FIXED_RECT = {"otter-pool", "sea-lion-pool"}
# The hand-placed crossing OSM does not have (REFERENCE section 6: the Wild Asia road runs on the east side of the river
# bend): name, body, a tile on the water to cross near. The far bank gets a short loop so the deck lands on a path.
HAND_BRIDGES = (("Wild Asia approach", "Bronx River below the dams", (80, 62)),)
WATER_ROOM = 2  # added water stays out of this many tiles round every pen and reserved footprint (the water margin)
GATE_MARGIN = 2  # a gate only moves for a saving of at least this many steps
GATE_ROUNDS = 4
STAIR_RUN = 2  # corner tiles in a row that count as a staircase (a one-tile jog is two)
SPUR_REACH = 24  # the longest spur the gate choice looks for, in tiles
SPUR_TRIES = 4  # candidate gate edges routed per pen, best entrance walk first
JOIN_SLACK = 3  # a spur may join this many steps (of entrance walk) beyond the best join, to keep its route straight
STUB_LOOP_TRIES = 8  # routes sought for one join before it is given up
STUB_LOOP_MAX = 12  # a dead-end walk beside a pen is looped back with at most this many new tiles
QUEUE_CONNECTOR_TRIES = 12  # house placements tried with a plain path after the queue, when no queue joins by itself
EXIT_ALTERNATIVES = 4  # exit routes tried per house placement, each joining the network at a different tile
LOOP_SIDE = 4  # the far-bank loop is a ring this many tiles on a side


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


def in_bounds(t, margin=1):
    return margin <= t[0] <= SIZE - 1 - margin and margin <= t[1] <= SIZE - 1 - margin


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


def height_of_metres(metres):
    return water.height_of(metres)


def load_elevation():
    import json
    with open(os.path.join(SOURCES, "elevation-8x8.json")) as f:
        data = json.load(f)
    cols, rows, v = data["cols"], data["rows"], data["v"]

    def at(c, r):
        return v[r * len(cols) + c]

    def sample(x, y):
        fx = min(max((x - cols[0]) / (cols[1] - cols[0]), 0.0), len(cols) - 1.0)
        fy = min(max((y - rows[0]) / (rows[1] - rows[0]), 0.0), len(rows) - 1.0)
        c0, r0 = min(int(fx), len(cols) - 2), min(int(fy), len(rows) - 2)
        tx, ty = fx - c0, fy - r0
        top = at(c0, r0) * (1 - tx) + at(c0 + 1, r0) * tx
        bottom = at(c0, r0 + 1) * (1 - tx) + at(c0 + 1, r0 + 1) * tx
        return top * (1 - ty) + bottom * ty

    return sample


def natural_target():
    """The unshored ground: the elevation grid in land steps, never below the wall floor."""
    sample = load_elevation()
    return {(x, y): max(water.height_of(sample(x + 0.5, y + 0.5)) & ~1, WALL_FLOOR)
            for y in range(1, SIZE - 1) for x in range(1, SIZE - 1)}


def reserved_footprints():
    boxes = {}
    with open(os.path.join(SOURCES, "osm-exhibit-tiles.tsv")) as f:
        next(f)
        for line in f:
            osm_id, name, kind, x0, y0, x1, y1 = line.rstrip("\n").split("\t")
            if kind == "building":
                prior = boxes.get(name)
                box = tuple(float(v) for v in (x0, y0, x1, y1))
                if prior is None or (box[2] - box[0]) * (box[3] - box[1]) > (prior[2] - prior[0]) * (prior[3] - prior[1]):
                    boxes[name] = box
    out = []
    for osm_name, ident, zone, what in RESERVED:
        x0, y0, x1, y1 = boxes[osm_name]
        lo = (int(math.floor(x0 + 0.5)), int(math.floor(y0 + 0.5)))
        hi = (max(lo[0], int(math.floor(x1 + 0.5)) - 1), max(lo[1], int(math.floor(y1 + 0.5)) - 1))
        out.append((ident, zone, (lo[0], lo[1], hi[0], hi[1]), what))
    out += list(RESERVED_BOXES)
    return out


def clip_rect(rect, avoid):
    """The largest rect inside `rect` with no tile in `avoid` (the original when none is in it); ties go to the first found."""
    if not any(t in avoid for t in rect_tiles(rect)):
        return rect
    x0, y0, x1, y1 = rect
    best = None
    for ya in range(y0, y1 + 1):
        for yb in range(ya, y1 + 1):
            for xa in range(x0, x1 + 1):
                for xb in range(xa, x1 + 1):
                    area = (xb - xa + 1) * (yb - ya + 1)
                    if (best is None or area > best[0]) and not any(t in avoid for t in rect_tiles((xa, ya, xb, yb))):
                        best = (area, (xa, ya, xb, yb))
    if best is None:
        sys.exit(f"nothing of {rect} is clear of the water margin")
    return best[1]


def door_geometry(nw, facing):
    """The two door tiles of a house (3x3 from `nw`, front towards `facing`) and the path tile in front of each. The same
    arithmetic as the loader's LayoutExhibits DoorsOf."""
    out, along = DIR_STEP[facing], DIR_STEP[(facing + 1) % 4]
    front_centre = (nw[0] + 1 + 2 * out[0], nw[1] + 1 + 2 * out[1])
    entrance = add(front_centre, along)
    exit_ = (front_centre[0] - along[0], front_centre[1] - along[1])
    return [entrance, exit_], [add(entrance, out), add(exit_, out)]


def fixture_tiles(first, habitat):
    """Where the loader's LayOutPen puts troughs, enrichment and ponds on a pen's first rect (Scenarios.cpp)."""
    x0, y0, x1, y1 = first
    troughs, enrichment, _foliage, ponds = habitat
    width, depth = x1 - x0 + 1, y1 - y0 + 1
    pond_tiles = [(x0 + 1 + i, y1 - 1) for i in range(min(ponds, max(width - 2, 0)))]
    tiles = list(pond_tiles)
    for i in range(troughs):
        t = (x1 - 1 - i, y0 + depth // 2)
        tiles.append((x1 - i, y1) if t in pond_tiles else t)
    tiles += [(x1 - i, y0) for i in range(enrichment)]
    return tiles


class Park:
    def __init__(self):
        fixed = {t for p in PENS for r in p[2] for t in rect_tiles(r)} | {t for _, _, rect, _ in reserved_footprints()
                                                                           for t in rect_tiles(rect)}
        footways = {t for line in netpaths.footway_polylines(osm.load_features("footways"))
                    for a, b in zip(line, line[1:]) for t in osm.line_tiles(osm.tile_of(a), osm.tile_of(b))}
        # widening a river keeps off pens and footprints, and off the OSM footways (a bank path needs its ground; a crossing
        # stays as short as the river was)
        self.bodies = water.bodies(ring(fixed, WATER_ROOM), load_elevation(), ring(footways, 1))
        self.wet = water.all_wet(self.bodies)
        self.near_wet = bridges.near_water(self.wet, 2)
        self.shore = water.shore_bounds(self.bodies)
        self.target = natural_target()
        self.reserved = []
        for ident, zone, rect, what in reserved_footprints():
            clipped = clip_rect(rect, self.near_wet)
            self.reserved.append({"id": ident, "zone": zone, "rect": clipped, "osm_rect": rect, "what": what,
                                  "tiles": rect_tiles(clipped)})
        self.pens = [{"id": p[0], "zone": p[1], "rects": p[2], "seed": p[2][0], "species": p[3], "count": p[4], "barrier": p[5],
                      "surface": p[6], "habitat": p[7], "pool": p[8], "note": p[9],
                      "tiles": sorted({t for r in p[2] for t in rect_tiles(r)}), "grown": 0}
                     for p in PENS]
        self.entrance_tiles = [t for g in GATES for t in g.building]
        self.approaches = [t for g in GATES for t in g.approach]  # the unowned stubs outside the gates, where guests spawn
        self.anchor_of = {}  # tile -> piece key: everything that paths keep clear of
        self.flat_of = {}  # tile -> piece key: the tiles that must be level (M25b: not whole pens any more)
        problems = []
        for piece in self.pens + self.reserved:
            piece["key"] = piece["id"]
            for t in piece["tiles"]:
                if t in self.anchor_of:
                    problems.append(f"{piece['id']} overlaps {self.anchor_of[t]} at {t}")
                self.anchor_of[t] = piece["id"]
        for t in self.entrance_tiles:
            self.anchor_of[t] = "entrance"
            self.flat_of[t] = "entrance"
        for t in self.approaches:  # no spur, kiosk, door or pen lands on or beside an approach (only the gate opens onto it)
            self.anchor_of[t] = "entrance:approach"
        for piece in self.reserved:
            for t in piece["tiles"]:
                self.flat_of[t] = piece["id"]
        for piece in self.pens + self.reserved:
            for t in piece["tiles"]:
                if t in self.near_wet:
                    problems.append(f"{piece['id']} touches the water margin at {t}")
                    break
        if problems:
            sys.exit("\n".join(problems))
        self.paths = set()
        self.decks = []
        self.failures = []
        self.spur_tile = {}
        self.spur_path = {}  # pen id -> the path tiles its spur added
        self.gates = {}
        self.shops = []
        self.houses = []  # {"piece", "nw", "facing", "doors", "fronts"}
        self.moats = []  # {"pen", "kind", "rect", "key"}
        self.aviary = None  # {"piece", "rect", "line"}
        self.unplaced = {}  # reserved id -> why it stayed a plain footprint
        self.no_scatter = set()  # pen ids that take no scatter block
        self.slopes = None  # the settled slopes, set by fit_foliage
        self.footprints = []
        self.notes = []  # what the generator changed from the raw sources, for the todo file
        self.ride_tiles = frozenset()  # the monorail's track, entrance and exit (monorail.reserve)
        self.ride_clear = frozenset()  # route tiles pens do not grow onto: the station and the low track by it
        self.ride = None  # the planned monorail (monorail.plan), once the terrain is settled
        self.zone_regions = outlines.zone_regions()

    # -- routing --
    def buffer(self):
        return ring(list(self.anchor_of), GAP)

    def is_free(self, t, blocked):
        return in_bounds(t, 2) and t not in blocked and t not in self.near_wet and t not in self.anchor_of


    def astar(self, starts, goal_test, heuristic, blocked):
        """Straight-ish route over free tiles from any of `starts` to a tile passing goal_test."""
        TURN, REUSE, HUG = 2.5, 0.35, 0.9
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
                if not self.is_free(n, blocked) and not (n in self.paths and in_bounds(n, 2) and n not in self.wet):
                    continue
                cost = REUSE if n in self.paths else 1.0
                if n not in self.paths and any(add(n, o) in self.paths for o in N8):
                    cost += HUG
                if d != -1 and nd != d:
                    cost += TURN
                ng = g + cost
                if ng < best.get((n, nd), 1e18):
                    best[(n, nd)] = ng
                    heapq.heappush(frontier, (ng + heuristic(n), ng, n, nd, (t, d)))
        return None

    def distance_to_network(self):
        """Steps from every tile to the nearest path tile (4-neighbour flood). Kept between calls: tiles added to the network
        only lower distances, so a call relaxes outward from the new tiles and a call with the same paths is free."""
        known = getattr(self, "_field_paths", None)
        if known is not None and self.paths >= known:
            fresh = self.paths - known
            if not fresh:
                return self._field
            field, todo = self._field, list(fresh)
            field.update({t: 0 for t in fresh})
        else:
            field, todo = {t: 0 for t in self.paths}, list(self.paths)
        last = SIZE - 2
        while todo:
            nxt = []
            for x, y in todo:
                d = field[(x, y)] + 1
                for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                    if 1 <= n[0] <= last and 1 <= n[1] <= last and field.get(n, d + 1) > d:
                        field[n] = d
                        nxt.append(n)
            todo = nxt
        self._field, self._field_paths = field, frozenset(self.paths)
        return field

    # -- the OSM network and the decks over water --
    def seed_tiles(self):
        return {t for p in self.pens for t in p["tiles"]} | {t for r in self.reserved for t in r["tiles"]}

    def nearest_free(self, t, blocked):
        for r in range(0, 12):
            ring_t = sorted((t[0] + dx, t[1] + dy) for dy in range(-r, r + 1) for dx in range(-r, r + 1) if max(abs(dx), abs(dy)) == r)
            for c in ring_t:
                if in_bounds(c, 2) and c not in blocked and c not in self.near_wet:
                    return c
        sys.exit(f"nothing free near {t}")

    def lay_network(self):
        # the footways keep off each gate's approach and the tiles beside it: guests outside the park reach it only by the gate
        blocked = self.seed_tiles() | set(self.entrance_tiles) | ring(self.approaches, 1) | set(self.approaches)
        front_of = {g.name: g.front for g in GATES}
        targets = [self.nearest_free(front_of.get(name, t), blocked) for name, t in netpaths.TARGETS]
        zone_raw = frozenset().union(*(r.tiles for regs in self.zone_regions.values() for r in regs))
        polylines = netpaths.footway_polylines(osm.load_features("footways"))
        net = netpaths.build_network(polylines, self.wet | zone_raw | blocked, osm.plaza_tiles(), targets, self.wet,
                                     blocked=blocked)
        tiles = set(net.tiles)
        decks, deck_tiles = [], set()
        for cand in net.bridges:
            if not cand.wet:
                continue
            body = bridges.body_of(self.bodies, cand.wet[0])
            hint = cand.wet[len(cand.wet) // 2]
            deck = bridges.plan_crossing(f"{body.name} crossing at {hint[0]},{hint[1]}", body, hint, self.wet, blocked,
                                         self.near_wet)
            if deck is None:
                self.failures.append(f"no straight deck over {body.name} near {hint}")
                continue
            if set(deck.tiles) & deck_tiles:
                continue
            decks.append(deck)
            deck_tiles |= set(deck.tiles)
            tiles -= set(cand.gap) | set(deck.tiles)
        for name, body_name, hint in HAND_BRIDGES:
            body = next(b for b in self.bodies if b.name == body_name)
            deck = bridges.plan_crossing(name, body, hint, self.wet, blocked | deck_tiles, self.near_wet, is_hand=True)
            if deck is None:
                self.failures.append(f"no straight deck for the hand bridge {name} near {hint}")
                continue
            loop = self.far_bank_loop(deck, blocked | deck_tiles)
            if loop is None:
                self.failures.append(f"no room for the far-bank loop of {name}")
                continue
            decks.append(deck)
            deck_tiles |= set(deck.tiles)
            tiles = (tiles - set(deck.tiles)) | set(loop)
        self.decks = decks
        tiles -= self.wet  # a footway that ends in the water (the river's far south) is not built
        landings = [t for d in decks for t in d.landings]
        tiles |= set(landings)
        tiles = self.join_with_decks(tiles, blocked | deck_tiles, targets + landings)
        self.targets = targets
        self.paths = tiles

    def far_bank_loop(self, deck, avoid):
        """A square ring of path on the far side of a hand bridge, starting beside its second landing."""
        (ax, ay), (bx, by) = deck.landings
        along_x = deck.start[1] == deck.end[1]
        sx, sy = ((1 if bx > ax else -1), 0) if along_x else (0, (1 if by > ay else -1))
        px, py = (0, 1) if along_x else (1, 0)  # sideways
        for side in (1, -1):
            corner = (bx + sx, by + sy)
            ring_tiles = set()
            for i in range(LOOP_SIDE + 1):
                for j in (0, LOOP_SIDE):
                    ring_tiles.add((corner[0] + sx * i + px * side * j, corner[1] + sy * i + py * side * j))
                    ring_tiles.add((corner[0] + sx * j + px * side * i, corner[1] + sy * j + py * side * i))
            if all(in_bounds(t, 2) and t not in avoid and t not in self.near_wet for t in ring_tiles):
                return ring_tiles
        return None

    def join_with_decks(self, tiles, blocked, targets):
        """One connected network: the tile set plus a link between each deck's landings, extra pieces joined by the cheapest
        route that keeps off water and the blocked tiles, dead-end stubs under 4 tiles pruned (landings protected)."""
        tiles = set(tiles)
        cost = lambda t: (netpaths.BLOCKED_COST if t in blocked or t in self.wet else 0)  # noqa: E731
        links = [(d.landings[0], d.landings[1]) for d in self.decks]

        def merged_components():
            comps = [set(c) for c in netpaths.components(tiles)]
            for a, b in links:
                ia = next((i for i, c in enumerate(comps) if a in c), None)
                ib = next((i for i, c in enumerate(comps) if b in c), None)
                if ia is not None and ib is not None and ia != ib:
                    comps[ia] |= comps[ib]
                    del comps[ib]
            return sorted(comps, key=lambda c: (-len(c), min(c)))

        tiles = netpaths.prune(tiles, targets)
        for _ in range(8):
            comps = merged_components()
            if len(comps) == 1:
                break
            main = comps[0]
            c, route = netpaths.join_path(comps[1], main, cost)
            if c is None:
                self.failures.append(f"cannot join a path piece near {min(comps[1])} to the network")
                break
            tiles |= set(route)
        return tiles

    def lay_paths(self):
        self.paths.update(self.approaches)
        self.paths.update(g.front for g in GATES)  # the tile inside each gate
        monorail.reserve(self)  # before the houses, moats and spurs, which keep off its anchors
        self.place_aviary()
        self.place_houses()
        self.place_moats()
        blocked = self.buffer()
        for piece in self.pens + self.reserved:
            if piece["id"] in self.house_ids or piece["id"] == AVIARY[0]:
                continue
            self.add_spur(piece, blocked)
        self.improve_gates(self.pens)
        self.straighten_stairs()

    def aviary_id(self):
        return self.aviary["piece"]["id"] if self.aviary else None

    @property
    def house_ids(self):
        return {h["piece"]["id"] for h in self.houses}

    def piece(self, ident):
        return next(p for p in self.pens + self.reserved if p["id"] == ident)

    def free_tile(self, t, owner=None):
        """Free ground for a new piece: inside the map margin, dry, not fixed and unclaimed (or claimed by `owner`)."""
        return (in_bounds(t, 2) and t not in self.near_wet
                and self.anchor_of.get(t, owner) == owner)

    def route_out(self, starts, blocked):
        """A route from the nearest of `starts` to the network (one tile when a start is on it), or None."""
        if any(t in self.paths for t in starts):
            return [next(t for t in starts if t in self.paths)]
        field = self.distance_to_network()
        return self.astar(list(starts), lambda t: t in self.paths, lambda t: field.get(t, 0), blocked - set(starts))


    # -- exhibit houses (M26) --
    def place_houses(self):
        for ident in sorted(HOUSES):
            piece = self.piece(ident)
            blocked = self.buffer()
            field = self.distance_to_network()
            candidates = []
            x0, y0, x1, y1 = piece["rect"]
            for ny in range(y0, y1 - 1):
                for nx in range(x0, x1 - 1):
                    for facing in sorted(DIR_STEP):
                        doors, fronts = door_geometry((nx, ny), facing)
                        if any(not self.free_tile(t, ident) or t in self.paths for t in doors):
                            continue
                        # the entrance front is a queue tile, so it is new ground; the exit front may be on the network
                        if not self.free_tile(fronts[0]) or fronts[0] in self.paths or not (
                                self.free_tile(fronts[1]) or fronts[1] in self.paths):
                            continue
                        candidates.append((min(field.get(t, 99) for t in fronts), (nx, ny), facing, doors, fronts))
            candidates.sort(key=lambda c: (c[0], c[1], c[2]))
            best = None
            # plans in order of preference: a queue that joins by itself, then one that ends in a plain path (a connector); a
            # staircase of corner tiles is the last resort of either
            passes = ((False, False, candidates), (True, False, candidates[:QUEUE_CONNECTOR_TRIES]),
                      (False, True, candidates), (True, True, candidates[:QUEUE_CONNECTOR_TRIES]))
            for connect, stairs, tries in passes:
                for _, nw, facing, doors, fronts in tries:
                    plan = self.plan_house_access(blocked, doors, fronts, connect, stairs)
                    if plan is not None and (best is None or plan[0] < best[0]):
                        best = (plan[0], nw, facing, doors, fronts, plan[1], plan[2], plan[3])
                if best is not None:
                    break  # a connector (a plain path after the queue) is the second resort
            if best is None:
                self.unplaced[ident] = "no door side could be given a queue line joined to the path network"
                continue
            _, nw, facing, doors, fronts, exit_route, queue, connector = best
            self.paths.update(exit_route)
            self.paths.update(connector)
            self.paths.add(fronts[1])
            for t in doors:
                self.anchor_of[t] = ident
                self.flat_of[t] = ident
                piece["tiles"].append(t)
            for t in queue:
                self.anchor_of[t] = f"queue:{ident}"
            self.houses.append({"piece": piece, "nw": nw, "facing": facing, "doors": doors, "fronts": fronts,
                                "queue": queue, "join": self.queue_join(queue)})

    def exit_routes(self, exit_front, trial, count=EXIT_ALTERNATIVES):
        """Routes from the exit front to the network: the shortest, then the best ones joining elsewhere (a join on a bend
        or at the end of a run can make a staircase with the route's own corners)."""
        if exit_front in self.paths:
            return [[exit_front]]
        field, banned, routes = self.distance_to_network(), set(), []
        for _ in range(count):
            route = self.astar([exit_front], lambda t: t in self.paths and t not in banned, lambda t: field.get(t, 0),
                               trial - {exit_front})
            if route is None:
                break
            routes.append(route)
            banned.add(route[-1])
        return routes

    def plan_house_access(self, blocked, doors, fronts, with_connector=False, allow_stairs=False):
        """(cost, exit route, queue, connector) for a house with these doors, or None. The exit front joins the network by the
        shortest route; the entrance front starts a queue line (queues.plan) that ends beside the network and keeps clear of
        the exit. A staircase of corner tiles (see straighten_stairs) is refused unless allow_stairs."""
        trial = blocked | ring(doors, 1)
        entrance, exit_front = fronts
        plans = [self.plan_queue_beside(trial, entrance, exit_front, route, with_connector, allow_stairs)
                 for route in self.exit_routes(exit_front, trial)]
        return min((plan for plan in plans if plan is not None), default=None, key=lambda plan: plan[0])

    def plan_queue_beside(self, trial, entrance, exit_front, exit_route, with_connector, allow_stairs):
        new_exit = [t for t in exit_route if t not in self.paths]
        past_exit = [t for t in new_exit if t != exit_front][:1]
        foreign = self.paths | set(exit_route) | {exit_front}

        def connect(route):
            kept = trial | set(route) | ring(route[:-1], 1) | set(exit_route)
            ends = [n for n in (add(route[-1], d) for d in N4) if self.is_free(n, kept)]
            return self.astar(ends, lambda t: t in self.paths, lambda t: 0, kept - set(ends)) if ends else None

        planned = queues.plan(entrance, lambda t: self.is_free(t, trial) and t not in foreign, self.paths, foreign,
                              {exit_front, *past_exit}, connect if with_connector else None)
        if planned is None:
            return None
        queue, connector = planned
        added = set(exit_route) | set(queue) | set(connector)
        everything = self.paths | added
        corners = {t for t in everything if netpaths._is_corner(t, everything)}
        if not allow_stairs and any(len(c) >= 3 and c & added for c in netpaths.components(corners)):
            return None
        short = queues.SHORT_PENALTY if len(queue) < queues.MIN_LEN + 1 else 0
        return len(new_exit) + len(queue) + len(connector) + short, exit_route, queue, connector

    def queue_join(self, queue):
        """The walking path tile a queue ends beside."""
        return next(m for m in (add(queue[-1], d) for d in N4) if m in self.paths and m not in queue)

    @property
    def queue_tiles(self):
        return {t for h in self.houses for t in h["queue"]}

    # -- the walk-through aviary (M26) --
    def place_aviary(self):
        piece = self.piece(AVIARY[0])
        x0, y0, x1, y1 = piece["rect"]
        reasons = []
        for vertical in ((y1 - y0) >= (x1 - x0), (y1 - y0) < (x1 - x0)):
            mid = (x0 + x1) // 2 if vertical else (y0 + y1) // 2
            line = [(mid, y) for y in range(y0, y1 + 1)] if vertical else [(x, mid) for x in range(x0, x1 + 1)]
            ends = [add(line[0], (0, -1) if vertical else (-1, 0)), add(line[-1], (0, 1) if vertical else (1, 0))]
            blocked = self.buffer() - ring(piece["tiles"], 1)  # the ends may hug the aviary's own net
            routes = [self.route_out([end], blocked) if self.free_tile(end) else None for end in ends]
            if any(r is None for r in routes):
                reasons.append(f"the ends {ends} of a {'vertical' if vertical else 'horizontal'} path are not both free and joinable")
                continue
            for end, route in zip(ends, routes):
                self.paths.update(route)
                self.paths.add(end)
            self.paths.update(line)
            self.aviary = {"piece": piece, "rect": piece["rect"], "line": line}
            return
        self.unplaced[AVIARY[0]] = "; ".join(reasons)

    # -- moats (M26) --
    def place_moats(self):
        for pid in sorted(MOATS):
            pen = self.piece(pid)
            x0, y0, x1, y1 = pen["rects"][0]
            sides = {
                WEST: [(x0 - 1, y) for y in range(y0, y1 + 1)], EAST: [(x1 + 1, y) for y in range(y0, y1 + 1)],
                NORTH: [(x, y0 - 1) for x in range(x0, x1 + 1)], SOUTH: [(x, y1 + 1) for x in range(x0, x1 + 1)],
            }
            blocked = self.buffer()
            best = None
            for side, strip in sides.items():
                view = add(strip[len(strip) // 2], DIR_STEP[side])
                around = ring(strip, 1)
                if any(not self.free_tile(t) or t in self.paths for t in strip):
                    continue
                if any(t in self.near_wet or (t in self.anchor_of and self.anchor_of[t] != pid) for t in around - {view}):
                    continue
                if not (self.free_tile(view) or view in self.paths):
                    continue
                route = self.route_out([view], blocked | set(strip))
                if route is None:
                    continue
                if best is None or len(route) < len(best[0]):
                    best = (route, side, strip, view)
            if best is None:
                self.unplaced[pid] = "no side has room for a moat and a view path"
                continue
            route, side, strip, view = best
            self.paths.update(route)
            self.paths.add(view)
            self.paths.update(self.promenade(pid, strip, side, view))
            key = f"moat:{pid}"
            for t in strip:
                self.anchor_of[t] = key
                self.flat_of[t] = key
            for t in ring(strip, 1):
                if t not in self.flat_of and t not in self.anchor_of and t not in self.paths:
                    self.flat_of[t] = f"{key}:bank"
            rect = (min(t[0] for t in strip), min(t[1] for t in strip), max(t[0] for t in strip), max(t[1] for t in strip))
            self.moats.append({"pen": pid, "kind": MOATS[pid], "rect": rect, "key": key, "tile": strip[0]})

    def promenade(self, pid, strip, side, view):
        """The view row beside a moat, one tile past each end: guests walk its length. It stops at the first tile that is not
        free ground or that crowds another piece."""
        step = DIR_STEP[side]
        along = (0, 1) if side in (WEST, EAST) else (1, 0)
        row = {view}
        for sign in (-1, 1):
            t = view
            for _ in range(len(strip)):
                t = (t[0] + sign * along[0], t[1] + sign * along[1])
                near = {self.anchor_of[n] for n in ring([t], 1) if n in self.anchor_of} - {pid, f"moat:{pid}"}
                if not (self.free_tile(t) or t in self.paths) or near:
                    break
                row.add(t)
        return row

    def walk_from_entrance(self):
        """{tile: footpath steps from the tile inside the main gate} over the path network and the bridge decks (4-neighbour
        walk). Gate placement measures from there (M29b); the other gates' fronts are on the same network."""
        walkable = self.paths | {t for d in self.decks for t in d.tiles}
        root = MAIN_GATE.front
        dist, queue = {root: 0}, deque([root])
        while queue:
            t = queue.popleft()
            for step in N4:
                n = add(t, step)
                if n in walkable and n not in dist:
                    dist[n] = dist[t] + 1
                    queue.append(n)
        return dist

    def spur_reach(self, walk, blocked):
        """{tile: (steps, network tile)}: the footpath steps from the entrance to each free tile through a straight-ish spur
        of at most SPUR_REACH tiles from the network, and the network tile that spur leaves from (Dijkstra over the tiles a
        spur may use)."""
        frontier = [(d, 0, t, t) for t, d in walk.items()]
        heapq.heapify(frontier)
        best = {}
        while frontier:
            d, length, t, origin = heapq.heappop(frontier)
            if t in best:
                continue
            best[t] = (d, origin)
            if length >= SPUR_REACH:
                continue
            for step in N4:
                n = add(t, step)
                if n not in best and self.is_free(n, blocked):
                    heapq.heappush(frontier, (d + 1, length + 1, n, origin))
        return best

    def add_spur(self, piece, blocked):
        """A one-tile spur beside the piece (its gate or door), joined to the network by a route. Among the first rect's edges the
        gate takes the one with the shortest walk from the entrance (M29b): the spur's own length plus the network walk to
        where it joins, so a gate never opens on a dead-end strip behind the pen when another side is closer by foot."""
        own = set(piece["tiles"])
        first = set(rect_tiles(piece["rects"][0] if "rects" in piece else piece["rect"]))
        others = {t for t, k in self.anchor_of.items() if k != piece["id"]}
        candidates = []
        for inside in sorted(first):
            for direction, step in DIR_STEP.items():
                s = add(inside, step)
                if s in own or not in_bounds(s, 2) or s in self.near_wet or s in others:
                    continue
                if s not in self.paths and ring([s], GAP) & others:  # a new spur tile stays clear; a path that is there already may not
                    continue
                candidates.append((s, inside, direction))
        field = self.distance_to_network()
        walk = self.walk_from_entrance()
        reach = self.spur_reach(walk, blocked)
        unreachable = BIG

        def steps(s):
            if s in walk:
                return walk[s]
            near = [reach[n][0] + 1 for n in (add(s, o) for o in N4) if n in reach]
            return min(near, default=unreachable)

        candidates.sort(key=lambda c: (steps(c[0]), field.get(c[0], 99), c[0]))
        best = None
        for s, inside, direction in candidates[:SPUR_TRIES]:
            if s in self.paths:
                best = (0, [s], s, inside, direction)
                break
            join = min((reach[n][1] for n in (add(s, o) for o in N4) if n in reach and reach[n][0] + 1 == steps(s)), default=None)
            near_join = lambda t: t in self.paths and join is not None and walk.get(t, unreachable) <= walk.get(join, unreachable) + JOIN_SLACK  # noqa: E731
            path = self.astar([s], near_join, lambda t: field.get(t, 0), blocked - {s}) if join is not None else None
            if path is None:
                path = self.astar([s], lambda t: t in self.paths, lambda t: field.get(t, 0), blocked - {s})
            if path is not None:
                cost = walk.get(path[-1], unreachable) + len(path)
                if best is None or cost < best[0]:
                    best = (cost, path, s, inside, direction)
        if best is None:
            self.failures.append(f"no spur for {piece['id']}")
            return
        _, path, s, inside, direction = best
        self.spur_path[piece["id"]] = frozenset(path) - self.paths
        self.paths.update(path)
        self.spur_tile[piece["id"]] = s
        self.gates[piece["id"]] = (inside, direction)

    def gate_candidates(self, piece):
        """(across tile, gate tile, edge) for every edge of the piece's first rect that faces free ground (as add_spur takes them)."""
        own = set(piece["tiles"])
        first = set(rect_tiles(piece["rects"][0] if "rects" in piece else piece["rect"]))
        others = {t for t, k in self.anchor_of.items() if k != piece["id"]}
        out = []
        for inside in sorted(first):
            for direction, step in DIR_STEP.items():
                s = add(inside, step)
                if s in own or not in_bounds(s, 2) or s in self.near_wet or s in others:
                    continue
                if s not in self.paths and ring([s], GAP) & others:
                    continue
                out.append((s, inside, direction))
        return out

    def gate_steps(self, walk, s):
        """Entrance walk to a gate whose front tile is `s`: the tile's own walk, or one step past the nearest path tile."""
        if s in walk:
            return walk[s]
        return min((walk[n] + 1 for n in (add(s, o) for o in N4) if n in walk), default=BIG)

    def protected_path_tiles(self):
        """Path tiles that other pieces lean on: gate fronts, house door fronts, deck landings, each entrance's stub and front."""
        keep = set(self.spur_tile.values()) | set(self.approaches) | {g.front for g in GATES}
        keep |= {h["fronts"][1] for h in self.houses} | {h["join"] for h in self.houses}
        keep |= {t for d in self.decks for t in d.landings}
        return keep

    def straighten_stairs(self):
        """Replaces each staircase run (3 or more corner tiles in a row, which the gate spurs and links laid after the OSM
        network can leave) by one L between the path tiles at its ends, the way netpaths.destair does for the OSM network. A run
        is left alone when neither L is free ground (clear of pens, water and the pen buffer) or when the swap would drop a protected
        tile, break the network or lengthen any gate's walk. Returns the runs straightened."""
        done, tried = 0, set()
        keep = self.protected_path_tiles()
        base_blocked = self.buffer()
        while True:
            corners = {t for t in self.paths if netpaths._is_corner(t, self.paths)}
            run = next((c for c in netpaths.components(corners) if len(c) >= STAIR_RUN and min(c) not in tried), None)
            if run is None:
                return done
            tried.add(min(run))
            ends = sorted({n for t in run for n in netpaths.neighbours(t, self.paths)} - run)
            if len(ends) != 2:
                continue
            a, b = ends
            before = self.gate_walks()
            # the pens whose gate front is in the run may be touched by the straightened run (their gate is there already)
            gated = [p for p in self.pens if self.spur_tile.get(p["id"]) in run]
            blocked = base_blocked - ring([t for p in gated for t in p["tiles"]], GAP)
            for corner in ([] if a[0] == b[0] or a[1] == b[1] else [(a[0], b[1]), (b[0], a[1])]) or [None]:
                legs = netpaths.corners_to_tiles([a, b] if corner is None else [a, corner, b])
                if not all(t in self.paths or self.is_free(t, blocked) for t in legs):
                    continue
                old = set(self.paths)
                self.paths = (self.paths - run) | legs
                if keep <= self.paths and self.connected() and not any(w > before[k] for k, w in self.gate_walks().items()):
                    done += 1
                    break
                self.paths = old

    def gate_walks(self):
        """{pen id: entrance walk to its gate front} for every pen with a gate (BIG when the front is off the network)."""
        walk = self.walk_from_entrance()
        return {pid: walk.get(add(inside, DIR_STEP[direction]), BIG) for pid, (inside, direction) in self.gates.items()}

    def connected(self):
        """Whether every path tile can be walked to from the tile inside the main gate (bridge decks count as walkable; the
        stubs outside the gates, where guests spawn, are the one part that is not)."""
        return set(self.walk_from_entrance()) >= self.paths - set(self.approaches)

    def improve_gates(self, pens, margin=GATE_MARGIN):
        """Moves a pen's gate to an edge of its first rect that is nearer the entrance by footpath, now that every spur is laid
        (a pen processed early could not see the shortcuts later spurs made). The old spur goes when nothing else needs it.
        Repeats while any gate moves. Returns the ids moved."""
        moved = []
        for _ in range(GATE_ROUNDS):
            changed = False
            for pen in pens:
                if pen["id"] not in self.gates:
                    continue
                walk = self.walk_from_entrance()
                inside, direction = self.gates[pen["id"]]
                old_front = add(inside, DIR_STEP[direction])
                now = self.gate_steps(walk, old_front)
                options = [(self.gate_steps(walk, s), s, i, d) for s, i, d in self.gate_candidates(pen)]
                options = [o for o in options if o[0] < BIG]
                if not options:
                    continue
                steps, s, i, d = min(options)
                if steps + margin > now:
                    continue
                gone = set(self.spur_path.get(pen["id"], ())) - {s}
                self.paths.add(s)
                self.spur_tile[pen["id"]] = s
                self.gates[pen["id"]] = (i, d)
                self.spur_path[pen["id"]] = frozenset() if s in walk else frozenset({s})
                before = self.gate_walks()
                self.paths -= gone
                if not self.connected() or any(w > before[k] for k, w in self.gate_walks().items()):
                    self.paths |= gone  # another gate leans on that spur: it stays
                moved.append(pen["id"])
                changed = True
            if not changed:
                break
        return moved

    def lay_shops(self):
        blocked = self.buffer()
        taken = set()
        for obj, zone, want in SHOPS:
            best = None
            for dy in range(-9, 10):
                for dx in range(-9, 10):
                    t = (want[0] + dx, want[1] + dy)
                    if not self.is_free(t, blocked) or t in self.paths or t in taken or ring([t], 1) & taken:
                        continue
                    for direction, step in DIR_STEP.items():
                        p = add(t, step)
                        if p in self.paths:
                            d = (dx * dx + dy * dy, t, direction)
                            if best is None or d < best:
                                best = d
                            break
            if best is None:
                sys.exit(f"no place for {obj} near {want}")
            _, t, direction = best
            taken.add(t)
            self.shops.append({"object": obj, "zone": zone, "tile": t, "facing": direction})
            self.anchor_of[t] = f"shop@{t[0]},{t[1]}"
            self.flat_of[t] = f"shop@{t[0]},{t[1]}"

    # -- stubs (bronx-polish) --
    def stub_ends(self):
        """The path tiles where a walkway may end: something stands at its end (a gate's approach or inside tile, a pen's spur,
        a kiosk or a house door, a queue's join, a bridge landing)."""
        ends = self.protected_path_tiles() | {add(s["tile"], DIR_STEP[s["facing"]]) for s in self.shops}
        return ends | {t for h in self.houses for t in h["fronts"]} | monorail.door_fronts()

    def connect_landings(self):
        """A deck whose landing has no path beside it (the pen that grew over the far bank took the walk with it) is a bridge to
        nowhere: the landing gets the shortest free route to the rest of the network. Fails the build when there is none."""
        for deck in self.decks:
            for landing in deck.landings:
                if any(add(landing, d) in self.paths for d in N4):
                    continue
                route = self.astar([landing], lambda t: t in self.paths and t != landing, lambda t: 0, frozenset())
                if route is None:
                    self.failures.append(f"{deck.name}: the landing {landing} has no route to the path network")
                    continue
                self.paths = self.paths | set(route)

    def viewing_tiles(self, pen=None, paths=None):
        """The walking path tiles beside a pen (or beside any pen): where a guest stands to watch it."""
        paths = self.paths if paths is None else paths
        pens = [p for p in self.pens if pen is None or p["id"] == pen]
        beside = {add(t, d) for p in pens for t in p["tiles"] for d in N4}
        return paths & beside

    def stub_chain(self, tip, keep):
        """The tiles from a dead-end `tip` back to (not including) the junction or kept tile its walk hangs from."""
        chain, prev, cur = [tip], None, tip
        while True:
            onward = [n for n in (add(cur, d) for d in N4) if n in self.paths and n != prev]
            if len(onward) != 1:
                return chain
            nxt = onward[0]
            if nxt in keep or sum(add(nxt, d) in self.paths for d in N4) != 2:
                return chain
            chain.append(nxt)
            prev, cur = cur, nxt

    def clear_route(self, start, blocked, chain):
        """The shortest route from `start` to a path tile in self.paths (at most STUB_LOOP_MAX new tiles) whose new tiles touch no
        other path: a walk laid alongside another one would merge the two into one flat class of the terrain solve (and the
        slope of the run it hugs would be lost). Tiles that do touch are blocked and the route is sought again."""
        extra = set()
        for _ in range(STUB_LOOP_TRIES):
            route = self.astar([start], lambda t: t in self.paths, lambda t: 0, frozenset(blocked | extra))
            if route is None or len(route) - 2 > STUB_LOOP_MAX:
                return None
            others = self.paths | set(chain)

            def hugs(i, t):  # the first tile may touch the walk it leaves, the last the walk it joins
                ends = ([route[0]] if i == 1 else []) + ([route[-1]] if i == len(route) - 2 else [])
                return any(add(t, o) in others and add(t, o) not in (route[i - 1], route[i + 1])
                           and all(max(abs(add(t, o)[0] - e[0]), abs(add(t, o)[1] - e[1])) > 1 for e in ends) for o in N8)

            touching = {t for i, t in enumerate(route[1:-1], 1) if hugs(i, t)}
            if not touching:
                return route
            extra |= touching
        return None

    def loop_stub(self, chain, keep):
        """The best way to keep a viewing walk without a dead end: (index, new tiles). The walk is joined from chain[index]
        to the nearest other path (at most STUB_LOOP_MAX new tiles over free ground, clear of every queue line and gate
        approach) and the tiles tip-ward of it, chain[:index], go; index 0 loops the whole walk. The join that keeps the most
        pen-adjacent tiles wins (then the longest walk, then the shortest join). None when no tile of the walk can be joined."""
        beside = self.viewing_tiles(paths=self.paths | {add(t, d) for t in chain for d in N4})  # pen-adjacent tiles near the walk
        avoid = ring(list(self.queue_tiles) + list(self.approaches), 1)
        whole, best = self.paths, None
        near = set(chain) | (ring(chain, 1) & whole)  # this walk and the junction it hangs from: not a way back to the network
        self.paths = whole - near
        try:
            for index, tile in enumerate(chain):
                if tile in keep:
                    continue
                route = self.clear_route(tile, avoid | near, chain)
                if route is None:
                    continue
                new = set(route[1:-1])
                score = (len(beside & (set(chain[index:]) | new)), -index, -len(new))
                if best is None or score > best[0]:
                    best = (score, index, new)
        finally:
            self.paths = whole
        return None if best is None else (best[1], best[2])

    def prune_stubs(self):
        """Dead-end tails of footway (OSM ways the zone outlines and houses cut short) go, except where they are a viewing
        walk: a tail with a pen-adjacent tile is joined to the network (loop_stub), from the tile that keeps the most viewing
        tiles, and only what lies tip-ward of the join goes, so it is no dead end. A tail that views nothing, or cannot be
        joined, is pruned whole back to its junction (trimming it to its viewing part would only move the dead end to the new
        tip). A 2x2 block of path a cut leaves is
        thinned the way the OSM network is. Returns the tiles removed."""
        self.connect_landings()
        self.pre_prune_paths = frozenset(self.paths)
        self.unjoinable_view = set()  # pen-watching tiles of tails that no join could save (a dead end by geometry)
        for _ in range(GATE_ROUNDS):
            self.prune_pass()
            if not self.improve_gates(self.pens):  # the loops and cuts can open a nearer gate edge for a pen
                break
        return self.pre_prune_paths - self.paths

    def prune_pass(self):
        keep = self.stub_ends()
        cut, joined = set(), set()
        while True:
            tips = sorted(t for t in self.paths if t not in keep and sum(add(t, d) in self.paths for d in N4) <= 1)
            if tips:
                chain = self.stub_chain(tips[0], keep)
                viewed = self.viewing_tiles()
                if any(t in viewed for t in chain):
                    loop = self.loop_stub(chain, keep)
                    if loop is not None:
                        index, route = loop
                        cut |= ring(chain[:index], 1)
                        self.paths = (self.paths - set(chain[:index])) | route
                        joined |= route
                        continue
                    self.unjoinable_view |= set(chain) & viewed
                cut |= ring(chain, 1)
                self.paths = self.paths - set(chain)
                continue
            thinned = self.thin_at(cut & self.paths, keep | joined)
            if thinned == self.paths:
                return
            self.paths = thinned

    def thin_at(self, cut, keep):
        """The network with one tile gone from each full 2x2 block that touches a `cut` tile (see netpaths.thin), or as it was."""
        near = {(x + dx, y + dy) for x, y in cut for dx in (-1, 0) for dy in (-1, 0)}  # the blocks' north-west corners
        for x, y in sorted(near):
            block = [(x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)]
            if not all(t in self.paths for t in block):
                continue
            for t in sorted((t for t in block if t not in keep), key=lambda t: (sum(add(t, d) in self.paths for d in N4), t)):
                if netpaths._stays_connected(t, self.paths):
                    return self.paths - {t}
        return self.paths

    # -- pens grown over the zone outlines (M29 D-3772) --
    def grow_pens(self):
        """Grow the v0 pens over their zone outlines (see replica/pens.py) and add the leftover pens."""
        by_id = {z.id: z for z in outlines.ZONES}
        target_of = outlines.source_tiles
        order = penlib.claim_order(list(by_id.values()), target_of)
        raw = {z.id: frozenset().union(*(r.tiles for r in self.zone_regions[z.id])) for z in order}
        claimed = penlib.resolve_overlaps(raw, order)
        lost = {z.id: len(raw[z.id]) - len(claimed[z.id]) for z in order}
        self.overlap_loss = {zid: n for zid, n in lost.items() if n}
        zoo = netpaths.ZOO_BOX
        in_zoo = lambda t: zoo[0] <= t[0] <= zoo[2] and zoo[1] <= t[1] <= zoo[3]  # noqa: E731
        non_zone = [p for p in self.pens if p["zone"] not in by_id]
        pieces = ([p for p in self.pens if p["zone"] not in by_id] + self.reserved)
        keep_clear = set(self.paths) | {t for d in self.decks for t in d.tiles} | set(self.entrance_tiles)
        keep_clear |= {t for t, k in self.anchor_of.items() if k.startswith(("shop@", "moat:", "entrance"))}
        keep_clear |= {t for h in self.houses for t in h["doors"] + h["fronts"] + h["queue"]}
        unavailable = ring(keep_clear, 1) | keep_clear | self.near_wet
        for p in pieces:
            unavailable |= set(p["tiles"]) | ring(p["tiles"], 1)
        for h in self.houses:
            unavailable |= ring(h["piece"]["tiles"], 1)
        unavailable |= self.ride_clear
        seed_of = {p["id"]: frozenset(rect_tiles(p["seed"])) for p in self.pens}
        all_seed = set().union(*(seed_of[p["id"]] for p in self.pens if p["zone"] in by_id))
        free = {(x, y) for y in range(SIZE) for x in range(SIZE) if in_bounds((x, y), 2) and in_zoo((x, y))} - unavailable - all_seed
        bases = {zid: frozenset((claimed[zid] & free) | {t for p in self.pens if p["zone"] == zid for t in seed_of[p["id"]]})
                 for zid in claimed}
        held = set().union(*bases.values())
        regions_of = {}
        for z in order:
            region = penlib.grow(bases[z.id], int(target_of(z) * penlib.GROW_SLACK), free, held - bases[z.id])
            held |= region
            regions_of[z.id] = region
        shares, seeds_for, order_ids, zone_of_leftover = {}, {}, [p["id"] for p in self.pens], {}
        for z in order:
            zone_pens = [p for p in self.pens if p["zone"] == z.id]
            flood = {p["id"]: seed_of[p["id"]] for p in zone_pens if p["id"] not in FIXED_RECT}
            fixed_seeds = {t for p in zone_pens if p["id"] in FIXED_RECT for t in seed_of[p["id"]]}
            owner = penlib.flood_share(regions_of[z.id] - fixed_seeds, flood)
            for p in zone_pens:
                shares[p["id"]] = {t for t, pid in owner.items() if pid == p["id"]} | set(seed_of[p["id"]])
                seeds_for[p["id"]] = seed_of[p["id"]]
            left = regions_of[z.id] - set(owner) - {t for p in zone_pens for t in seed_of[p["id"]]}
            for k, tiles in enumerate(penlib.leftover_pens(left), 1):
                pid = f"{z.name.lower().replace(' ', '-').replace(chr(39), '')}-{k}"
                shares[pid] = set(tiles)
                seeds_for[pid] = frozenset()
                zone_of_leftover[pid] = z
                order_ids.append(pid)
        for p in non_zone:
            shares[p["id"]] = set(seed_of[p["id"]])
            seeds_for[p["id"]] = seed_of[p["id"]]
        shares = penlib.separate(shares, seeds_for, order_ids)
        self.leftover = []
        for pid in order_ids:
            tiles = shares[pid]
            piece = next((p for p in self.pens if p["id"] == pid), None)
            if piece is None:
                parts = [c for c in penlib.components(tiles) if len(c) >= penlib.MIN_LEFTOVER]
                if not parts:
                    continue
                zone = zone_of_leftover[pid]
                twin = next(p for p in self.pens if p["zone"] == zone.id)
                rects = list(regions.cover_rects(parts[0]))
                self.leftover.append({"id": pid, "zone": zone.id, "rects": rects, "seed": rects[0], "species": None, "count": 0,
                                      "barrier": twin["barrier"], "surface": None, "habitat": (0, 0, 0, 0), "pool": None,
                                      "note": f"the part of {zone.name} no v0 pen reaches", "tiles": sorted(parts[0]),
                                      "grown": len(parts[0]), "key": pid,
                                      "wooded": zone.id in vegetation.WOODED_LEFTOVER_ZONES})
                continue
            if pid in FIXED_RECT:
                continue
            keep = penlib.connected_to(tiles, seeds_for[pid])
            if len(keep) > regions.MAX_REGION_TILES:
                keep = penlib.nearest_to(keep, seeds_for[pid], regions.MAX_REGION_TILES)
            extra = keep - seeds_for[pid]
            piece["rects"] = [piece["seed"]] + (list(regions.cover_rects(extra)) if extra else [])
            piece["tiles"] = sorted(keep)
            piece["grown"] = len(extra)
        for p in self.pens:
            for t in p["tiles"]:
                self.anchor_of[t] = p["id"]
        for piece in self.leftover:  # each needs a gate beside a path; one that cannot get one is not built
            self.pens.append(piece)
            for t in piece["tiles"]:
                self.anchor_of[t] = piece["id"]
            failed = len(self.failures)
            self.add_spur(piece, self.buffer())
            if len(self.failures) > failed:
                del self.failures[failed:]
                self.pens.remove(piece)
                for t in piece["tiles"]:
                    self.anchor_of.pop(t, None)
                self.notes.append(f"{piece['id']}: dropped, no path could reach a gate")
        self.improve_gates(self.pens)
        self.straighten_stairs()

    # -- heights --
    def habitat_avoid(self, pen):
        """What the loader's HabitatAvoidTiles keeps clear of a pen's habitat (sloped ground aside): the pool, any path
        tile inside the pen (a walk-through pen's path is not habitat) and the ride tiles over it (M30)."""
        pool = set(rect_tiles(pen["pool"])) if pen["pool"] else set()
        return pool | ((self.paths | self.ride_tiles) & set(pen["tiles"]))

    def laid_out_foliage(self, pen, slopes=None):
        """The tiles the loader's LayOutPen / LayOutShapedPen gives the pen's foliage (Scenarios.cpp): every n-th of the pen's
        tiles in row order that no fixture, the gate, the pool or a path holds and (when `slopes` is known) that are flat."""
        troughs, enrichment, foliage, ponds = pen["habitat"]
        taken = set(fixture_tiles(pen["rects"][0], pen["habitat"])) | {self.gates[pen["id"]][0]} | self.habitat_avoid(pen)
        if slopes is not None:
            taken |= {t for t in pen["tiles"] if slopes[t]}
        free = [t for t in sorted(pen["tiles"], key=lambda t: (t[1], t[0])) if t not in taken]
        count = min(foliage, len(free))
        return [free[i * len(free) // count] for i in range(count)]

    def free_tiles(self, pen):
        """The pen's tiles the loader's PlanPenScatter leaves free (LayoutScatter.cpp): not the habitat's pool or path, the
        fixtures and foliage it laid out, the gate, explicit scenery (none in the replica) or water."""
        taken = (self.habitat_avoid(pen) | set(fixture_tiles(pen["rects"][0], pen["habitat"])) | {self.gates[pen["id"]][0]}
                 | set(self.laid_out_foliage(pen, self.slopes)) | self.wet)
        return [t for t in pen["tiles"] if t not in taken]

    def fit_foliage(self, slopes):
        """Cuts each pen's foliage to what the loader can place: small scenery needs flat ground (D-3713), and keeps off
        the pool, the fixtures, the gate tile and paths. Pens that stay level keep their count. Keeps `slopes` for the
        scatter's free tiles."""
        self.slopes = slopes
        self.foliage_cut = []
        for pen in self.pens:
            troughs, enrichment, foliage, ponds = pen["habitat"]
            taken = set(fixture_tiles(pen["rects"][0], pen["habitat"])) | {self.gates[pen["id"]][0]} | self.habitat_avoid(pen)
            room = sum(1 for t in pen["tiles"] if t not in taken and not slopes[t])
            if room < foliage:
                self.foliage_cut.append((pen["id"], foliage, room))
                pen["habitat"] = (troughs, enrichment, room, ponds)
        if self.aviary:
            line = set(self.aviary["line"])
            room = sum(1 for t in self.aviary["piece"]["tiles"] if t not in line and not slopes[t])
            self.aviary["foliage"] = min(AVIARY[3], room)

    def claim_pen_flats(self):
        """The tiles of each pen that must be level: the gate tile, the pool and its ring, troughs, enrichment, ponds."""
        for pen in self.pens:
            first = pen["rects"][0]
            gate_tile, _ = self.gates[pen["id"]]
            self.flat_of[gate_tile] = f"{pen['id']}:gate"
            for t in fixture_tiles(first, pen["habitat"]):
                self.flat_of[t] = f"{pen['id']}:fixture@{t[0]},{t[1]}"
            if pen["pool"]:
                pool = pen["pool"]
                ring_rect = (pool[0] - 1, pool[1] - 1, pool[2] + 1, pool[3] + 1)
                for t in rect_tiles(ring_rect):
                    self.flat_of[t] = f"{pen['id']}:pool"

    def height_classes(self):
        """Union-find over flat pieces and path tiles; returns (find, ramp edges)."""
        parent = {}

        def find(a):
            parent.setdefault(a, a)
            while parent[a] != a:
                parent[a] = parent[parent[a]]
                a = parent[a]
            return a

        def union(a, b):
            ra, rb = find(a), find(b)
            if ra != rb:
                parent[max(ra, rb)] = min(ra, rb)

        keys = {}
        for t, k in self.flat_of.items():
            keys[t] = ("A", k)
            find(("A", k))
        for t in self.paths:
            keys[t] = ("P", t)
            find(("P", t))
        for t, k in self.flat_of.items():
            for o in N8:
                n = add(t, o)
                if n in self.flat_of and self.flat_of[n] != k:
                    union(keys[t], keys[n])
                if n in self.paths:
                    union(keys[t], keys[n])
        axis = {}
        for t in self.paths:
            nb = [d for d, s in DIR_STEP.items() if add(t, s) in self.paths]
            if len(nb) == 2 and nb[0] in (WEST, SOUTH) and (nb == [WEST, EAST] or nb == [SOUTH, NORTH]):
                axis[t] = "x" if nb == [WEST, EAST] else "y"
        # A deck landing at the end of a straight run (the walk reaches it from one side only, once the stubs are pruned) is an
        # end of that run: it ramps to its neighbour like the mid-run landing it was when a tail ran on past it.
        for d in self.decks:
            for t in d.landings:
                nb = [s for s in N4 if add(t, s) in self.paths]
                if len(nb) == 1 and add(t, nb[0]) in axis and axis[add(t, nb[0])] == ("x" if nb[0][1] == 0 else "y"):
                    axis[t] = axis[add(t, nb[0])]
        ramps = []
        for t in sorted(self.paths):
            for o in N8:
                n = add(t, o)
                if n not in self.paths or n < t:
                    continue
                is_edge4 = (o in N4)
                if is_edge4 and t in axis and n in axis and axis[t] == axis[n] == ("x" if o[1] == 0 else "y"):
                    ramps.append((t, n))
                else:
                    union(keys[t], keys[n])
        return find, keys, ramps

    def solve_heights(self):
        """Heights of the flat classes: even, inside each class's bounds (the shore rings' limits near water, a deck landing's
        exact height), and within one step of every class a path ramps to. Bounds are propagated over the ramp edges, then
        each class takes the value nearest its elevation inside them, so no choice can make a later one impossible."""
        find, keys, ramps = self.height_classes()
        members = {}
        for t, k in keys.items():
            members.setdefault(find(k), []).append(t)
        landing_height = {t: d.height for d in self.decks for t in d.landings}
        lo, hi, want = {}, {}, {}
        for root, tiles in members.items():
            lo[root] = max([MIN_FLAT] + [self.shore.get(t, (0, 0))[0] for t in tiles] + [landing_height.get(t, 0) for t in tiles])
            hi[root] = min([BIG] + [self.shore[t][1] for t in tiles if t in self.shore] + [landing_height.get(t, BIG) for t in tiles])
            mean = sum(self.target[t] for t in tiles) / len(tiles)
            want[root] = int(round(mean / STEP)) * STEP
        adj = {root: set() for root in members}
        for a, b in ramps:
            ra, rb = find(keys[a]), find(keys[b])
            if ra != rb:
                adj[ra].add(rb)
                adj[rb].add(ra)
        for _ in range(6):
            height = self.assign_classes(members, lo, hi, want, adj)
            valleys = self.valley_floors(find, keys, height)
            if not valleys:
                break
            for root, floor in valleys.items():
                lo[root] = max(lo[root], floor)
        flat = {t: height[find(keys[t])] for t in keys}
        return flat, find, keys

    @staticmethod
    def propagate(lo, hi, adj, queue):
        queue = deque(queue)
        while queue:
            a = queue.popleft()
            for b in adj[a]:
                nlo, nhi = max(lo[b], lo[a] - STEP), min(hi[b], hi[a] + STEP)
                if (nlo, nhi) != (lo[b], hi[b]):
                    lo[b], hi[b] = nlo, nhi
                    queue.append(b)

    def assign_classes(self, members, lo, hi, want, adj):
        lo, hi = dict(lo), dict(hi)
        roots = sorted(members, key=lambda r: min(members[r]))
        self.propagate(lo, hi, adj, roots)
        height = {}
        for root in roots:
            if lo[root] > hi[root]:
                self.failures.append(f"the height classes round {min(members[root])} cannot be satisfied (bounds {lo[root]}..{hi[root]})")
                lo[root] = hi[root]
            height[root] = min(max(want[root], lo[root]), hi[root])
            lo[root] = hi[root] = height[root]
            self.propagate(lo, hi, adj, [root])
        return height

    def valley_floors(self, find, keys, height):
        """A path tile lower than both its neighbours along the run would be lifted by the settling: floors that level it."""
        floors = {}
        for t in self.paths:
            nb = [add(t, s) for s in N4 if add(t, s) in self.paths]
            if len(nb) != 2 or (nb[0][0] - t[0]) != -(nb[1][0] - t[0]) or (nb[0][1] - t[1]) != -(nb[1][1] - t[1]):
                continue
            r, r0, r1 = find(keys[t]), find(keys[nb[0]]), find(keys[nb[1]])
            if r not in (r0, r1) and height[r] < height[r0] and height[r] < height[r1]:
                floors[r] = max(floors.get(r, 0), min(height[r0], height[r1]))
        return floors

    def terrain(self):
        flat, self.find, self.keys = self.solve_heights()
        self.flat = flat
        fixed = {}
        for b in self.bodies:
            for t in b.tiles:
                fixed[t] = b.level - 2
        for t, (lo_b, hi_b) in self.shore.items():
            if lo_b and lo_b == hi_b and t not in fixed:
                fixed[t] = lo_b  # ring 1 is exactly the level
        for d in self.decks:
            # The deck's banks stay at the level, and so do their side neighbours: a bank tile with taller ground on both
            # sides would be lifted whole by the settling and reach the deck.
            for t in d.tiles:
                fixed.setdefault(t, d.level)
            for t in d.tiles:
                for n in water.neighbours8(t):
                    if n not in d.landings and n in self.target:
                        fixed.setdefault(n, d.level)
        fixed.update(flat)
        # one step a tile of every fixed tile: clamp the elevation between the cone below and the cone above
        upper = self.cone(fixed, 1)
        lower = self.cone(fixed, -1)
        heights = {}
        for t in self.target:
            if t in fixed:
                heights[t] = fixed[t]
                continue
            lo, hi = lower[t], upper[t]
            v = self.target[t]
            if t in self.shore:
                v = min(max(v, self.shore[t][0]), self.shore[t][1])
            v = min(max(v, lo), hi) if lo <= hi else hi
            heights[t] = v
        # nothing beside a flat piece may stand higher than it: the piece's slope would give way
        cap_from = set(flat)
        for t in sorted(heights):
            if t in fixed:
                continue
            adj = [flat[add(t, o)] for o in N8 if add(t, o) in cap_from]
            if adj:
                heights[t] = min(heights[t], min(adj))
        # lowering a capped tile may leave its neighbours more than a step above it: cut them down too
        # (a greatest fixed point, so the order of the work does not change the result)
        around = {t: [n for n in (add(t, o) for o in N8) if n in heights] for t in heights if t not in fixed}
        todo = sorted(around)
        while todo:
            t = todo.pop()
            low = min(heights[n] for n in around[t]) + STEP
            if heights[t] > low:
                heights[t] = low
                todo.extend(n for n in around[t] if n in around)
        return heights

    def cone(self, fixed, sign):
        """min over fixed tiles of (height + 2 d) for sign=+1 (the upper bound), max of (height - 2 d) for sign=-1."""
        best = {}
        frontier = []
        for t, h in fixed.items():
            v = h * sign
            best[t] = v
            heapq.heappush(frontier, (v, t))
        while frontier:
            v, t = heapq.heappop(frontier)
            if v > best[t]:
                continue
            for o in N8:
                n = add(t, o)
                if n in self.target and v + STEP < best.get(n, 1e18):
                    best[n] = v + STEP
                    heapq.heappush(frontier, (v + STEP, n))
        return {t: best[t] * sign for t in best}
