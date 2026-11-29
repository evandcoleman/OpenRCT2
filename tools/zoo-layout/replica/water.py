"""Water bodies of the replica from the OSM water polygons (M29 D-3770, D-3774, D-3775).

A body is a set of wet tiles at one level. The tiles come from the OSM polygon rasters (a tile is wet when its centre is
inside); `polygon_rings` writes them back as integer-corner rings the engine rasterises to exactly the same tiles
(`rasterise` is a port of the engine's RasterisePolygon, and the tests round-trip it).

Bodies and their surface levels are REFERENCE section 5. The Bronx River is one body above the twin dams and one below,
split at the dams (the OSM river is a single polygon). Ponds the zoo draws as part of an exhibit (flamingos, sea lions,
the Fountain Circle basin, the pools inside pens) are not bodies: those pens dig or fill their own. The ponds of the
northern chain are bodies too (M29b): the upper pond and the small one beside it, a step above the southern Northern Pond
since the chain falls north to south; the footways near them go round or over them.
"""
from dataclasses import dataclass

from . import osm
from .terrain import SIZE, is_interior

M_PER_STEP = 1.5
M_AT_HEIGHT_4 = 2.3
RIVER_FEATURES = ("relation/14767349", "relation/14768793")
DAM_BOX = (66, 31)  # river tiles north-west of this corner are above the dams (x <= 66 and y <= 31)
MIN_PIECE = 2  # a river piece smaller than this (a lone wet tile) is dropped
DAM_GAP = 4  # lower-river tiles this close to the upper river stay dry: the dam wall (keeps the two shore bounds consistent)
SPECS = (  # name, level in metres, OSM feature ids (None: the river)
    ("Bronx River above the twin dams", 10.1, None),
    ("Bronx River below the dams", 7.0, None),
    ("Cope Lake", 16.0, ("relation/3125353",)),
    ("Northern Ponds", 14.5, ("way/742062942",)),
    ("Northern Pond, upper", 15.0, ("way/742062936",)),  # M29b: the head of the chain, a little above the pond below it
    ("Northern Pond, small", 15.0, ("way/1133167833",)),
)


WIDENED = {"Northern Pond, upper"}  # a pond OSM draws as a diagonal sliver gets the river's widening, so it is not a puddle chain


def height_of(metres):
    return 4 + 2 * round((metres - M_AT_HEIGHT_4) / M_PER_STEP)


@dataclass(frozen=True)
class Body:
    name: str
    level: int
    tiles: frozenset


def feature_tiles(feature_id):
    feature = next(f for f in osm.load_features("water") if f["id"] == feature_id)
    out = set()
    for poly in osm.polygons(feature):
        out |= osm.fill_polygon(poly)
    return {t for t in out if is_interior(t)}


def neighbours8(t):
    return [(t[0] + dx, t[1] + dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]


def fill_holes(tiles):
    """The tile set with every enclosed dry tile made wet (a polygon ring cannot have holes)."""
    x0, y0 = min(t[0] for t in tiles) - 1, min(t[1] for t in tiles) - 1
    x1, y1 = max(t[0] for t in tiles) + 1, max(t[1] for t in tiles) + 1
    outside, stack = set(), [(x0, y0)]
    while stack:
        t = stack.pop()
        if t in outside or t in tiles or not (x0 <= t[0] <= x1 and y0 <= t[1] <= y1):
            continue
        outside.add(t)
        stack.extend((t[0] + dx, t[1] + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    return frozenset((x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if (x, y) not in outside)


def widen_diagonals(tiles, keep_dry=frozenset()):
    """The tile set with every diagonal step of the raster two tiles wide. A river that runs along the tile diagonal is a
    one-tile staircase after rasterising: its tiles meet only at corners, or edge to edge in a zig-zag, and either way it
    reads as a chain of puddles. Wherever two wet tiles of the input touch diagonally, both tiles they share go wet, so the
    step is a 2x2 block. One pass over the input (the new tiles do not widen again, or the river would grow into a lake).
    Tiles in `keep_dry` and off the interior never go wet."""
    wet = set(tiles)
    for t in sorted(tiles, key=lambda t: (t[1], t[0])):
        for dx, dy in ((1, 1), (1, -1)):
            if (t[0] + dx, t[1] + dy) in tiles:
                wet.update(c for c in ((t[0] + dx, t[1]), (t[0], t[1] + dy)) if is_interior(c) and c not in keep_dry)
    return frozenset(wet)


def join_corners(tiles, ground, keep_dry=frozenset()):
    """The tile set with every remaining corner-only join closed: where two wet tiles meet only diagonally, one of the two
    tiles they share goes wet, the one on lower ground (`ground(tile)`, ties to the lower coordinate). Repeats until none is
    left (each added tile closes its join, and a join with no allowed tile is left)."""
    wet = set(tiles)
    todo = sorted(wet, key=lambda t: (t[1], t[0]))
    while todo:
        t = todo.pop(0)
        for dx, dy in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
            if (t[0] + dx, t[1] + dy) not in wet or (t[0] + dx, t[1]) in wet or (t[0], t[1] + dy) in wet:
                continue
            options = [c for c in ((t[0] + dx, t[1]), (t[0], t[1] + dy)) if is_interior(c) and c not in keep_dry]
            if options:
                pick = min(options, key=lambda c: (ground(c), c[1], c[0]))
                wet.add(pick)
                todo.append(pick)
    return frozenset(wet)


def drop_specks(tiles, smallest=MIN_PIECE):
    """The tile set without its 4-connected pieces under `smallest` tiles: a lone wet tile is a puddle, not river."""
    left, keep = set(tiles), set()
    while left:
        piece, stack = set(), [left.pop()]
        piece.update(stack)
        while stack:
            x, y = stack.pop()
            for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if n in left:
                    left.discard(n)
                    piece.add(n)
                    stack.append(n)
        if len(piece) >= smallest:
            keep |= piece
    return frozenset(keep)


def bodies(keep_dry=frozenset(), ground=None, no_widen=frozenset()):
    """The kept water bodies, in a fixed order. `keep_dry` are tiles no added water may flood (the room the pens and reserved
    footprints need), `no_widen` tiles neither widening nor the corner joins may flood (round the OSM footways, so a bank
    path keeps its ground); `ground(x, y)` is the terrain in metres, the tie-break of join_corners. The OSM river is 1 to 2 tiles wide, so its raster is a staircase where it runs
    along the tile diagonal: those steps are widened to 2x2 and lone river tiles dropped."""
    river = set()
    for fid in RIVER_FEATURES:
        river |= feature_tiles(fid)
    upper = {t for t in river if t[0] <= DAM_BOX[0] and t[1] <= DAM_BOX[1]}
    near_upper = {n for t in upper for dy in range(-DAM_GAP, DAM_GAP + 1) for dx in range(-DAM_GAP, DAM_GAP + 1)
                  for n in [(t[0] + dx, t[1] + dy)]}
    lower = river - upper - near_upper
    height = (lambda t: ground(t[0] + 0.5, t[1] + 0.5)) if ground else (lambda t: 0)
    raw = []
    for name, metres, ids in SPECS:
        if ids is None:
            raw.append(upper if "above" in name else lower)
        else:
            raw.append(set().union(*(feature_tiles(i) for i in ids)))
    out = []
    for k, (name, metres, ids) in enumerate(SPECS):
        tiles = raw[k]
        if ids is None or name in WIDENED:  # added water keeps clear of every other body, so the shore rings of the two never meet
            clear = set()
            for n, other in enumerate(raw):
                if n == k:
                    continue
                room = abs(height_of(SPECS[n][1]) - height_of(metres)) // 2 + 1  # a ring-1 bank 2*room up needs the room
                clear |= {(x + dx, y + dy) for x, y in other for dy in range(-room, room + 1) for dx in range(-room, room + 1)}
            dry = clear | set(keep_dry)
            tiles = drop_specks(join_corners(widen_diagonals(tiles, dry | set(no_widen)), height, dry | set(no_widen)))
        out.append(Body(name, height_of(metres), fill_holes(tiles)))
    return tuple(out)


def all_wet(bs):
    return frozenset().union(*(b.tiles for b in bs))


def ring_distance(tiles, limit):
    """{tile: Chebyshev distance 1..limit from `tiles`} over interior land (the shore ring number)."""
    seen = set(tiles)
    dist, ring = {}, list(tiles)
    for k in range(1, limit + 1):
        nxt = []
        for t in ring:
            for n in neighbours8(t):
                if n not in seen and is_interior(n):
                    seen.add(n)
                    dist[n] = k
                    nxt.append(n)
        ring = nxt
    return dist


def shore_bounds(bs, limit=12):
    """{tile: (lowest, highest)} the heightmap may hold on land near water: ring 1 is exactly the level and ring k at most
    level + 2(k-1) (the shore ring formula), for the nearest body."""
    out = {}
    for b in bs:
        for t, k in ring_distance(b.tiles, limit).items():
            lo, hi = (b.level if k == 1 else 0), b.level + 2 * (k - 1)
            old = out.get(t)
            out[t] = (lo, hi) if old is None else (max(old[0], lo), min(old[1], hi))
            if out[t][0] > out[t][1]:
                raise ValueError(f"the shore bounds at {t} conflict ({out[t][0]} > {out[t][1]}): two bodies too close")
    return out


# ---- polygons ---------------------------------------------------------------------------------------------------------
def polygon_rings(tiles):
    """Integer-corner rings (tile (x, y) spans corners x..x+1, y..y+1) whose union the engine rasterises back to `tiles`.
    One ring per outer boundary, collinear vertices merged. `tiles` must have no holes (see fill_holes)."""
    edges = {}
    for (x, y) in tiles:
        if (x, y - 1) not in tiles:
            edges.setdefault((x, y), []).append((x + 1, y))
        if (x + 1, y) not in tiles:
            edges.setdefault((x + 1, y), []).append((x + 1, y + 1))
        if (x, y + 1) not in tiles:
            edges.setdefault((x + 1, y + 1), []).append((x, y + 1))
        if (x - 1, y) not in tiles:
            edges.setdefault((x, y + 1), []).append((x, y))
    rings = []
    while edges:
        start = min(edges)
        ring, cur, heading = [start], start, None
        while True:
            outs = edges[cur]
            nxt = outs[0] if len(outs) == 1 else min(outs, key=lambda n: _turn(heading, cur, n))
            outs.remove(nxt)
            if not outs:
                del edges[cur]
            heading = (nxt[0] - cur[0], nxt[1] - cur[1])
            cur = nxt
            if cur == start:
                break
            ring.append(cur)
        rings.append(_merge_collinear(ring))
    return rings


def _turn(heading, at, to):
    """Sort key preferring the sharpest right turn (clockwise boundary on screen axes), so rings do not cross at pinches."""
    if heading is None:
        return 0
    step = (to[0] - at[0], to[1] - at[1])
    cross = heading[0] * step[1] - heading[1] * step[0]
    return -cross


def _merge_collinear(ring):
    out = []
    n = len(ring)
    for i in range(n):
        a, b, c = ring[i - 1], ring[i], ring[(i + 1) % n]
        if (b[0] - a[0]) * (c[1] - b[1]) != (b[1] - a[1]) * (c[0] - b[0]):
            out.append(b)
    return out


def rasterise(ring, size=SIZE):
    """The engine's RasterisePolygon: tiles whose centre (2x+1, 2y+1) is inside the ring by even-odd crossing."""
    doubled = [(2 * x, 2 * y) for x, y in ring]
    tiles = set()
    for y in range(size):
        row_y = 2 * y + 1
        crossings = []
        for a, b in zip(doubled, doubled[1:] + doubled[:1]):
            if (a[1] < row_y) != (b[1] < row_y):
                crossings.append(_first_tile_east_of(a, b, row_y))
        crossings.sort()
        for lo, hi in zip(crossings[::2], crossings[1::2]):
            tiles.update((x, y) for x in range(max(lo, 0), min(hi, size)))
    return tiles


def _first_tile_east_of(a, b, row_y):
    numerator = a[0] * (b[1] - a[1]) + (row_y - a[1]) * (b[0] - a[0])
    denominator = b[1] - a[1]
    if denominator < 0:
        numerator, denominator = -numerator, -denominator
    top, bottom = numerator - denominator, 2 * denominator
    quotient = top // bottom  # floor division: the engine's truncating form agrees for the signs it handles
    return quotient if top - quotient * bottom == 0 else quotient + 1
