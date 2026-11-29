"""The emitter's own check (M29 S8b): the loader's terrain rules re-derived in Python (terrain.py), then the rules the
validators apply to paths, pens, water and bridge decks. It stops the generator on any mismatch, before a file is written."""
from . import terrain, water
from .tables import DIR_NAME, DIR_STEP, EAST, GATES, NORTH, SIZE, SOUTH, STEP, WEST

EDGE_CORNERS = {WEST: ("S", "W"), EAST: ("E", "N"), SOUTH: ("N", "W"), NORTH: ("E", "S")}
MAX_PROBLEMS = 60
MAX_PEN_TILES = 1024
MAX_PEN_SIDE = 32
DECK_CLEARANCE = 2  # the ground and the water stay this far under a deck


def add(t, d):
    return (t[0] + d[0], t[1] + d[1])


def runs_of(paths):
    """Partition path tiles into straight runs: horizontal first, then vertical, then single tiles."""
    horizontal = {t for t in paths if add(t, (-1, 0)) in paths or add(t, (1, 0)) in paths}
    runs, seen = [], set()
    for t in sorted(horizontal, key=lambda t: (t[1], t[0])):
        if t in seen:
            continue
        end = t
        while add(end, (1, 0)) in horizontal:
            end = add(end, (1, 0))
        runs.append((t, end))
        seen.update((x, t[1]) for x in range(t[0], end[0] + 1))
    rest = paths - horizontal
    for t in sorted(rest):
        if t in seen:
            continue
        end = t
        while add(end, (0, 1)) in rest:
            end = add(end, (0, 1))
        runs.append((t, end))
        seen.update((t[0], y) for y in range(t[1], end[1] + 1))
    return runs


def check_paths(park, grid, slopes, problems):
    for a, b in park.runs:
        tiles = [(x, y) for y in range(a[1], b[1] + 1) for x in range(a[0], b[0] + 1)]
        along_x = a[1] == b[1]
        for (x, y) in tiles:
            kind = terrain.classify_path(slopes[(x, y)])
            if terrain.diagonal_steep(grid, x, y, slopes[(x, y)]):
                kind = "bad"
            if kind in ("flat", "corner-down"):
                continue
            if kind == "bad" or (len(tiles) > 1 and along_x != (kind == "alongX")):
                problems.append(f"path run {a}->{b} is on {kind} ground at {(x, y)}")
                break
    for t, key in park.flat_of.items():
        if slopes[t]:
            problems.append(f"{key} is not flat at {t}")


def fence_edges(tiles):
    """The fence of a pen in the generator's model: one (tile, edge) for every side of a pen tile that faces outside."""
    inside = set(tiles)
    return [(t, e) for t in sorted(inside) for e, s in DIR_STEP.items() if add(t, s) not in inside]


def _edge_ends(tile, edge):
    x, y = tile
    return {WEST: ((x, y), (x, y + 1)), EAST: ((x + 1, y), (x + 1, y + 1)),
            NORTH: ((x, y), (x + 1, y)), SOUTH: ((x, y + 1), (x + 1, y + 1))}[edge]


def enclosure_problems(name, tiles, gate):
    """Why a pen is not one closed enclosure, as a list: its tiles are one 4-connected block, its fence is one closed loop
    set (every corner post meets an even number of fence edges, all linked), and the gate (when it has one) is a fence edge."""
    problems = []
    tiles = set(tiles)
    seen, stack = set(), [min(tiles)]
    while stack:
        t = stack.pop()
        if t not in seen:
            seen.add(t)
            stack.extend(n for n in (add(t, s) for s in DIR_STEP.values()) if n in tiles and n not in seen)
    if seen != tiles:
        problems.append(f"{name}: {len(tiles - seen)} tiles are not 4-connected to the rest")
    fence = fence_edges(tiles)
    posts = {}
    for t, e in fence:
        for end in _edge_ends(t, e):
            posts.setdefault(end, []).append((t, e))
    if any(len(edges) % 2 for edges in posts.values()):
        problems.append(f"{name}: the fence does not close")
    linked, stack = set(), [fence[0]]
    while stack:
        edge = stack.pop()
        if edge not in linked:
            linked.add(edge)
            stack.extend(e for end in _edge_ends(*edge) for e in posts[end] if e not in linked)
    if len(linked) != len(fence):
        problems.append(f"{name}: the fence is {len(fence) - len(linked)} edges short of one enclosure (a hole or a gap)")
    if gate is not None and tuple(gate) not in set(fence):
        problems.append(f"{name}: the gate {gate} is not on the fence")
    return problems


def check_pens(park, grid, slopes, problems):
    """A fence may cross a slope (M25b) but only the one-step slope the sprites cover, and a gate stands on a flat edge."""
    for pen in park.pens:
        inside = set(pen["tiles"])
        if len(inside) > MAX_PEN_TILES:
            problems.append(f"{pen['id']} covers {len(inside)} tiles, over {MAX_PEN_TILES}")
        for r in pen["rects"]:
            if r[2] - r[0] + 1 > MAX_PEN_SIDE or r[3] - r[1] + 1 > MAX_PEN_SIDE:
                problems.append(f"{pen['id']} rect {r} is over {MAX_PEN_SIDE} a side")
        gate_tile, gate_edge = park.gates[pen["id"]]
        problems.extend(enclosure_problems(pen["id"], inside, (gate_tile, gate_edge)))
        for (x, y) in pen["tiles"]:
            for edge, (dx, dy) in DIR_STEP.items():
                if (x + dx, y + dy) in inside:
                    continue
                if terrain.edge_rise(grid, slopes, (x, y), EDGE_CORNERS[edge]) > STEP:
                    problems.append(f"{pen['id']}: fence at {(x, y)} edge {DIR_NAME[edge]} climbs more than one step")
                if (x, y) == gate_tile and edge == gate_edge and terrain.edge_rise(grid, slopes, (x, y), EDGE_CORNERS[edge]) != 0:
                    problems.append(f"{pen['id']}: the gate edge at {(x, y)} is sloped")


def occupants(park):
    """What stands on each tile that water would damage (the loader's CheckWater): ground paths (a deck stands over its water),
    the entrances, kiosks and pen tiles."""
    out = {t: "a path" for t in park.paths}
    out.update({g.tile: f"the {g.name}" for g in GATES})
    out.update({s["tile"]: f"the {s['object']} kiosk" for s in park.shops})
    out.update({t: f"pen {p['id']}" for p in park.pens for t in p["tiles"]})
    return out


def check_flooding(park, grid, problems):
    """No body floods a tile of a path, shop, entrance or pen: one problem per body and kind of occupant."""
    stands = occupants(park)
    for b in park.bodies:
        reported = set()
        for t in sorted(b.tiles):
            what = stands.get(t)
            if what is None or grid[t[1]][t[0]] >= b.level or what in reported:
                continue
            reported.add(what)
            problems.append(f"{b.name}: water at level {b.level} floods {t}, which holds {what}")


def check_water(park, base, shored, grid, slopes, problems):
    wet_all = park.wet
    check_flooding(park, grid, problems)
    for y in range(1, SIZE - 1):  # the shore rings are meant to be a no-op on land: the heights were built to their limits
        for x in range(1, SIZE - 1):
            if (x, y) not in wet_all and shored[y][x] != base[y][x]:
                problems.append(f"the shore rings cut land at {(x, y)} from {base[y][x]} to {shored[y][x]}")
                return
    for b in park.bodies:
        dry = [t for t in b.tiles if grid[t[1]][t[0]] >= b.level]
        if dry:
            problems.append(f"{b.name}: {len(dry)} wet tiles stand at or above the level {b.level}, first {dry[0]}")
        for t in b.tiles:
            for n in water.neighbours8(t):
                if n in wet_all or not terrain.is_interior(n):
                    continue
                if grid[n[1]][n[0]] < b.level:
                    problems.append(f"{b.name}: the bank at {n} is {grid[n[1]][n[0]]}, under the level {b.level}")
                    return


def check_decks(park, grid, slopes, problems):
    on_ground = set(park.paths)
    for d in park.decks:
        limit = d.height - DECK_CLEARANCE
        for t in d.tiles:
            if terrain.highest_corner(grid, slopes, t) > limit:
                problems.append(f"{d.name}: the ground at {t} rises to {terrain.highest_corner(grid, slopes, t)}, over {limit}")
                break
        for t in d.tiles:
            if t in on_ground or t in park.anchor_of or t in park.flat_of:
                problems.append(f"{d.name}: the deck shares tile {t} with {park.anchor_of.get(t, 'a path')}")
                break
        if any(b.level > limit for b in park.bodies if set(d.tiles) & b.tiles):
            problems.append(f"{d.name}: water within a step of the deck")
        for t in d.landings:
            if t not in on_ground or slopes[t] or grid[t[1]][t[0]] != d.height:
                problems.append(f"{d.name}: the landing at {t} is not a flat path at {d.height} (it is {grid[t[1]][t[0]]})")


def check_connected(park, problems):
    """Every path tile reaches every other, a deck joining the landings at its ends."""
    paths = set(park.paths)
    links = {}
    for d in park.decks:
        a, b = d.landings
        links.setdefault(a, []).append(b)
        links.setdefault(b, []).append(a)
    for gate in GATES:  # guests walk in through the entrance building
        inner, front = gate.approach[-1], gate.front
        links.setdefault(inner, []).append(front)
        links.setdefault(front, []).append(inner)
    start = min(paths)
    seen, stack = set(), [start]
    while stack:
        t = stack.pop()
        if t in seen:
            continue
        seen.add(t)
        stack.extend(n for n in [add(t, s) for s in DIR_STEP.values()] + links.get(t, []) if n in paths and n not in seen)
    if seen != paths:
        problems.append(f"{len(paths - seen)} path tiles are cut off from the network, first {min(paths - seen)}")


def check(park, heights):
    """Returns (settled grid, slopes, problems)."""
    base, shored, grid, slopes = terrain.resolve_terrain(heights, [(b.tiles, b.level) for b in park.bodies])
    problems = []
    check_paths(park, grid, slopes, problems)
    check_pens(park, grid, slopes, problems)
    check_water(park, base, shored, grid, slopes, problems)
    check_decks(park, grid, slopes, problems)
    check_connected(park, problems)
    return grid, slopes, problems[:MAX_PROBLEMS]
