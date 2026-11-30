"""Dead-end pruning over plain tile sets (bronx-polish, moved out of `park.Park` in M31 S3).

A dead-end tail of walking path goes, except where it is a viewing walk: a tail with a pen-adjacent tile is joined back to
the network from the tile that keeps the most viewing tiles, and only what lies tip-ward of the join goes. Nothing here
reads the replica tables' pieces: the network, the kept tiles and the pens come in as sets, routing as an `access.Ground`.
"""
from . import paths as netpaths
from .access import add, ring
from .tables import N4, N8

STUB_LOOP_TRIES = 8  # routes sought for one join before it is given up
STUB_LOOP_MAX = 12  # a dead-end walk beside a pen is looped back with at most this many new tiles


def viewing_tiles(pen_tiles, paths):
    """The path tiles beside any of the pens (each an iterable of tiles): where a guest stands to watch one."""
    beside = {add(t, d) for tiles in pen_tiles for t in tiles for d in N4}
    return paths & beside


def stub_chain(tip, keep, paths):
    """The tiles from a dead-end `tip` back to (not including) the junction or kept tile its walk hangs from."""
    chain, prev, cur = [tip], None, tip
    while True:
        onward = [n for n in (add(cur, d) for d in N4) if n in paths and n != prev]
        if len(onward) != 1:
            return chain
        nxt = onward[0]
        if nxt in keep or sum(add(nxt, d) in paths for d in N4) != 2:
            return chain
        chain.append(nxt)
        prev, cur = cur, nxt


def clear_route(ground, start, blocked, chain):
    """The shortest route from `start` to a path tile of ground.paths (at most STUB_LOOP_MAX new tiles) whose new tiles touch
    no other path: a walk laid alongside another one would merge the two into one flat class of the terrain solve (and the
    slope of the run it hugs would be lost). Tiles that do touch are blocked and the route is sought again."""
    paths = ground.paths
    extra = set()
    for _ in range(STUB_LOOP_TRIES):
        route = ground.astar([start], lambda t: t in paths, lambda t: 0, frozenset(blocked | extra))
        if route is None or len(route) - 2 > STUB_LOOP_MAX:
            return None
        others = paths | set(chain)

        def hugs(i, t):  # the first tile may touch the walk it leaves, the last the walk it joins
            ends = ([route[0]] if i == 1 else []) + ([route[-1]] if i == len(route) - 2 else [])
            return any(add(t, o) in others and add(t, o) not in (route[i - 1], route[i + 1])
                       and all(max(abs(add(t, o)[0] - e[0]), abs(add(t, o)[1] - e[1])) > 1 for e in ends) for o in N8)

        touching = {t for i, t in enumerate(route[1:-1], 1) if hugs(i, t)}
        if not touching:
            return route
        extra |= touching
    return None


def loop_stub(ground, chain, keep, pen_tiles, avoid):
    """The best way to keep a viewing walk without a dead end: (index, new tiles). The walk is joined from chain[index]
    to the nearest other path of ground.paths (at most STUB_LOOP_MAX new tiles over free ground, clear of `avoid`) and the
    tiles tip-ward of it, chain[:index], go; index 0 loops the whole walk. The join that keeps the most pen-adjacent tiles
    wins (then the longest walk, then the shortest join). None when no tile of the walk can be joined."""
    whole = ground.paths
    beside = viewing_tiles(pen_tiles, whole | {add(t, d) for t in chain for d in N4})  # pen-adjacent tiles near the walk
    near = set(chain) | (ring(chain, 1) & whole)  # this walk and the junction it hangs from: not a way back to the network
    rest = ground.on(whole - near)
    best = None
    for index, tile in enumerate(chain):
        if tile in keep:
            continue
        route = clear_route(rest, tile, avoid | near, chain)
        if route is None:
            continue
        new = set(route[1:-1])
        score = (len(beside & (set(chain[index:]) | new)), -index, -len(new))
        if best is None or score > best[0]:
            best = (score, index, new)
    return None if best is None else (best[1], best[2])


def thin_at(paths, cut, keep):
    """The network with one tile gone from each full 2x2 block that touches a `cut` tile (see netpaths.thin), or as it was."""
    near = {(x + dx, y + dy) for x, y in cut for dx in (-1, 0) for dy in (-1, 0)}  # the blocks' north-west corners
    for x, y in sorted(near):
        block = [(x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1)]
        if not all(t in paths for t in block):
            continue
        for t in sorted((t for t in block if t not in keep), key=lambda t: (sum(add(t, d) in paths for d in N4), t)):
            if netpaths._stays_connected(t, paths):
                return paths - {t}
    return paths


def prune_pass(ground, keep, pen_tiles, avoid):
    """One pruning pass over ground.paths: (the new network, the pen-watching tiles of tails no join could save). `keep` are
    the tiles a walk may end at (something stands there); `avoid` is ground no join may cross. The input is not changed."""
    paths = set(ground.paths)
    unjoinable = set()
    cut, joined = set(), set()
    while True:
        tips = sorted(t for t in paths if t not in keep and sum(add(t, d) in paths for d in N4) <= 1)
        if tips:
            chain = stub_chain(tips[0], keep, paths)
            viewed = viewing_tiles(pen_tiles, paths)
            if any(t in viewed for t in chain):
                loop = loop_stub(ground.on(paths), chain, keep, pen_tiles, avoid)
                if loop is not None:
                    index, route = loop
                    cut |= ring(chain[:index], 1)
                    paths = (paths - set(chain[:index])) | route
                    joined |= route
                    continue
                unjoinable |= set(chain) & viewed
            cut |= ring(chain, 1)
            paths = paths - set(chain)
            continue
        thinned = thin_at(paths, cut & paths, keep | joined)
        if thinned == paths:
            return paths, unjoinable
        paths = thinned
