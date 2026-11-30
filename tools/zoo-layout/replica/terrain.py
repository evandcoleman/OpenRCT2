"""A Python port of the loader's terrain resolution (M29 D-3774, D-3775): shore rings, border match, slope settling and the
wet-tile pin, in the order ResolveLayoutTerrain runs them. The emitter checks its own heights against this before it writes.
Heights are land units (even); a grid is a list of rows, grid[y][x].
"""
SIZE = 160
STEP = 2
BED_DEPTH = 2  # wet tiles are dug this far under the water surface (kShoreBedDepth)
MIN_LAND, MAX_LAND = 2, 254
CORNERS = (("N", 1, 1), ("E", 1, 0), ("S", 0, 0), ("W", 0, 1))
N8 = [(dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]


def clamp_even(value):
    return min(max(value, MIN_LAND), MAX_LAND) & ~1


def is_interior(t, size=SIZE):
    return 1 <= t[0] <= size - 2 and 1 <= t[1] <= size - 2


def raised_corners(grid, x, y):
    """Corners of tile (x, y) that a taller neighbour lifts (TerrainGrid slopeOf)."""
    own = grid[y][x]
    raised = set()
    for name, cx, cy in CORNERS:
        dx, dy = (1 if cx else -1), (1 if cy else -1)
        if grid[y][x + dx] > own or grid[y + dy][x] > own or grid[y + dy][x + dx] > own:
            raised.add(name)
    return frozenset(raised)


def shore_rings(grid, wet, level):
    """ShoreRings: dig every wet tile to level-2, then cap ring k of land round it at level+2(k-1) until a ring is not cut."""
    size = len(grid)
    out = [row[:] for row in grid]
    seen = set()
    ring = []
    for t in sorted(wet, key=lambda t: (t[1], t[0])):
        if is_interior(t, size) and t not in seen:
            seen.add(t)
            out[t[1]][t[0]] = clamp_even(level - BED_DEPTH)
            ring.append(t)
    k = 1
    while True:
        nxt = []
        for t in ring:
            for dx, dy in N8:
                n = (t[0] + dx, t[1] + dy)
                if is_interior(n, size) and n not in seen:
                    seen.add(n)
                    nxt.append(n)
        ring = nxt
        limit = clamp_even(level + STEP * (k - 1))
        binding = False
        for x, y in ring:
            if out[y][x] > limit:
                out[y][x] = limit
                binding = True
        if not binding:
            return out
        k += 1


def settle(grid):
    """MatchBorderToInterior then SettleSlopes. Returns (settled grid, {tile: raised corners})."""
    size = len(grid)
    grid = [row[:] for row in grid]
    for y in range(size):
        grid[y][0], grid[y][size - 1] = grid[y][1], grid[y][size - 2]
    for x in range(size):
        grid[0][x], grid[size - 1][x] = grid[1][x], grid[size - 2][x]
    slopes = {}
    changed = True
    while changed:
        changed = False
        nxt = [row[:] for row in grid]
        for y in range(1, size - 1):
            for x in range(1, size - 1):
                raised = raised_corners(grid, x, y)
                if len(raised) == 4:
                    nxt[y][x] = grid[y][x] + STEP
                    changed = True
                slopes[(x, y)] = raised
        grid = nxt
    return grid, slopes


def pin_wet(grid, slopes, wet, level):
    """PinWetTiles: wet tiles settling lifted go back to the bed; slopes are re-derived from the final heights (no lifting)."""
    size = len(grid)
    bed = clamp_even(level - BED_DEPTH)
    grid = [row[:] for row in grid]
    pinned = [t for t in sorted(wet, key=lambda t: (t[1], t[0])) if is_interior(t, size) and grid[t[1]][t[0]] > bed]
    if not pinned:
        return grid, slopes
    for x, y in pinned:
        grid[y][x] = bed
    slopes = dict(slopes)
    for y in range(1, size - 1):
        for x in range(1, size - 1):
            slopes[(x, y)] = raised_corners(grid, x, y)
    for t in pinned:
        slopes[t] = frozenset()
    return grid, slopes


def resolve_terrain(heights, bodies, size=SIZE):
    """The settled terrain of a `size` square heightmap `heights` {tile: height} with shore bodies [(wet tiles, level)].
    Returns (pre-shore grid, shored grid, settled grid, slopes). The other functions take the size from the grid."""
    base = [[heights.get((x, y), 0) for x in range(size)] for y in range(size)]
    shored = base
    for wet, level in bodies:
        shored = shore_rings(shored, wet, level)
    grid, slopes = settle(shored)
    for wet, level in bodies:
        grid, slopes = pin_wet(grid, slopes, wet, level)
    return base, shored, grid, slopes


def diagonal_steep(grid, x, y, raised):
    if len(raised) != 3:
        return False
    down = ({"N", "E", "S", "W"} - raised).pop()
    cx, cy = {n: (cx, cy) for n, cx, cy in CORNERS}[down]
    dx, dy = (-1 if cx else 1), (-1 if cy else 1)
    return grid[y + dy][x + dx] - grid[y][x] >= 2 * STEP


def classify_path(slope):
    n = len(slope)
    if n == 0:
        return "flat"
    if n == 2:
        if slope in (frozenset("NE"), frozenset("SW")):
            return "alongX"
        if slope in (frozenset("SE"), frozenset("NW")):
            return "alongY"
        return "bad"
    return "corner-down" if n == 3 else "bad"


def corner_heights(grid, slopes, tile):
    """Heights of a settled tile's four corners (N, E, S, W): its base plus a step for each raised corner (steep diagonals
    raise the opposite corner two steps, as the loader's slopes do)."""
    x, y = tile
    own = grid[y][x]
    heights = {name: own + (STEP if name in slopes[tile] else 0) for name, _cx, _cy in CORNERS}
    if len(slopes[tile]) == 3 and diagonal_steep(grid, x, y, slopes[tile]):
        down = ({"N", "E", "S", "W"} - slopes[tile]).pop()
        heights[{"N": "S", "S": "N", "E": "W", "W": "E"}[down]] += STEP
    return heights


def highest_corner(grid, slopes, tile):
    return max(corner_heights(grid, slopes, tile).values())


def edge_rise(grid, slopes, tile, edge_corners):
    """How much higher one end of a tile's edge is than the other (0 = a flat edge); `edge_corners` is the edge's corner pair."""
    a, b = edge_corners
    h = corner_heights(grid, slopes, tile)
    return abs(h[a] - h[b])
