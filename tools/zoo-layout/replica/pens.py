"""Pens grown from the v0 pens over the zone outlines (M29 D-3772).

OSM maps no exhibit outlines at the Bronx Zoo, so each outlined zone is its REFERENCE guess box scaled to the published
acreage (outlines.py). Here that outline becomes pens:

1. Overlaps. The guess boxes of different zones overlap (African Plains and Congo, Wild Asia and Tiger Mountain, Himalayan
   Highlands and Big Bears, Bison Range and Wild Asia). The smaller zone keeps a contested tile: zones are processed by
   ascending target tile count (ties by zone number), and a zone gives up every tile an earlier zone holds. Named small
   exhibits are mapped more reliably than the big sprawling ones, which is why they win.
2. Room. A zone's pens cannot stand on water or its banks, on paths and a tile of margin round them, on reserved footprints,
   or on a neighbouring piece. Those tiles are cut from the zone, and the zone then grows outward over free, unclaimed
   ground (nearest its centre first) until it is back at its target, so a river across a zone costs the zone no acreage.
3. Seeds. Every v0 pen's rect is kept whole inside its zone, so its gate, pool, troughs and species stay as v0 placed them.
   The zone's tiles are shared out between its v0 pens by a breadth-first flood from the seed rects (ties go to the pen
   listed first), and two pens never touch: of two touching tiles the non-seed, later pen's tile is dropped.
4. Leftovers. A connected piece of a zone that no seed reaches (the far bank of a river, ground beyond a path) becomes an
   empty fenced pen of its own, split to at most 1,024 tiles; pieces under MIN_LEFTOVER tiles are dropped.
"""
import heapq
from collections import deque

from . import regions

N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
N8 = tuple((dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy)
MIN_LEFTOVER = 40
GROW_SLACK = 1.0  # a zone grows back to this share of its target


def claim_order(zones, target_of):
    return sorted(zones, key=lambda z: (target_of(z), z.id))


def resolve_overlaps(raster, order):
    """{zone id: tiles} with every tile held by one zone: `order` (smallest first) decides, see the module docstring."""
    held, out = set(), {}
    for z in order:
        out[z.id] = frozenset(raster[z.id] - held)
        held |= out[z.id]
    return out


def centroid(tiles):
    n = len(tiles)
    return (sum(t[0] for t in tiles) / n, sum(t[1] for t in tiles) / n)


def grow(tiles, want, free, taken):
    """`tiles` plus free, untaken tiles next to them, nearest the centroid first, until `want` tiles (or no more)."""
    tiles = set(tiles)
    if not tiles or len(tiles) >= want:
        return frozenset(tiles)
    cx, cy = centroid(tiles)
    heap, queued = [], set(tiles)

    def push(t):
        for dx, dy in N4:
            n = (t[0] + dx, t[1] + dy)
            if n in free and n not in taken and n not in queued:
                queued.add(n)
                heapq.heappush(heap, ((n[0] - cx) ** 2 + (n[1] - cy) ** 2, n))

    for t in sorted(tiles):
        push(t)
    while heap and len(tiles) < want:
        _, n = heapq.heappop(heap)
        tiles.add(n)
        push(n)
    return frozenset(tiles)


def components(tiles):
    """4-connected components, largest first (ties by smallest tile)."""
    left, out = set(tiles), []
    while left:
        start = min(left)
        comp, stack = set(), [start]
        while stack:
            t = stack.pop()
            if t in comp:
                continue
            comp.add(t)
            stack.extend((t[0] + dx, t[1] + dy) for dx, dy in N4 if (t[0] + dx, t[1] + dy) in left and (t[0] + dx, t[1] + dy) not in comp)
        left -= comp
        out.append(frozenset(comp))
    return sorted(out, key=lambda c: (-len(c), min(c)))


def flood_share(region, seeds):
    """{tile: seed id} for every tile of `region` reachable from the seeds; `seeds` is {id: tiles} in priority order."""
    owner, queue = {}, deque()
    for pid, tiles in seeds.items():
        for t in sorted(tiles):
            if t in region and t not in owner:
                owner[t] = pid
                queue.append(t)
    while queue:
        t = queue.popleft()
        for dx, dy in N4:
            n = (t[0] + dx, t[1] + dy)
            if n in region and n not in owner:
                owner[n] = owner[t]
                queue.append(n)
    return owner


def separate(shares, seed_tiles, priority):
    """Drop tiles so that no two pens touch (8-neighbour). `shares` {pen id: set of tiles} is edited into new sets: of two
    touching tiles a seed tile stays; otherwise the tile of the pen later in `priority` goes."""
    shares = {p: set(t) for p, t in shares.items()}
    seeds = {t for ts in seed_tiles.values() for t in ts}
    rank = {p: i for i, p in enumerate(priority)}
    changed = True
    while changed:
        changed = False
        owner = {t: p for p, ts in shares.items() for t in ts}
        for t in sorted(owner):
            p = owner[t]
            for dx, dy in N8:
                n = (t[0] + dx, t[1] + dy)
                q = owner.get(n)
                if q is None or q == p or t not in shares[p] or n not in shares[q]:
                    continue
                loser = None
                if t in seeds and n in seeds:
                    continue
                if n in seeds:
                    loser = (p, t)
                elif t in seeds:
                    loser = (q, n)
                else:
                    loser = (p, t) if rank[p] > rank[q] else (q, n)
                shares[loser[0]].discard(loser[1])
                changed = True
    return shares


def connected_to(tiles, seed):
    """The 4-connected part of `tiles` holding the seed tiles (the largest such part when a cut split the seed)."""
    parts = components(tiles)
    held = [c for c in parts if c & seed]
    return max(held, key=lambda c: (len(c & seed), len(c))) if held else frozenset()


def leftover_pens(tiles):
    """Fenced empty pens for the pieces of `tiles` no seed reached: connected, at least MIN_LEFTOVER tiles, split to at
    most 1,024 tiles (along the median, as regions.split does). Returns a list of tile sets."""
    out = []
    for comp in components(tiles):
        if len(comp) < MIN_LEFTOVER:
            continue
        for part in regions.split(comp):
            out.extend(c for c in components(part) if len(c) >= MIN_LEFTOVER)
    return out


def nearest_to(tiles, seed, limit):
    """The `limit` tiles of `tiles` first reached by a 4-neighbour flood from `seed` (so the result stays connected)."""
    tiles, seen, queue, out = set(tiles), set(seed), deque(sorted(seed)), []
    out.extend(sorted(seed))
    while queue and len(out) < limit:
        t = queue.popleft()
        for dx, dy in N4:
            n = (t[0] + dx, t[1] + dy)
            if n in tiles and n not in seen and len(out) < limit:
                seen.add(n)
                out.append(n)
                queue.append(n)
    return frozenset(out)
