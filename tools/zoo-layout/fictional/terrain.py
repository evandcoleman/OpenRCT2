"""Procedural terrain for the fictional zoos (M31 S4, D-3796): `generate(style, size, seed) -> Terrain(heights, water, plots)`.

Stdlib only and deterministic: one random.Random(seed) per map, value-noise fBm in land-height units, nothing iterated in hash
order. Each style is a few operators on a height grid (canonical orientation: the north edge, y = 0, always has dry ground
for the entrance), then one slope limit so neighbouring tiles differ by at most a step. The result is checked under the
loader's own rules (replica/terrain.resolve_terrain): every style asserts its invariant and a floor of flat, dry, buildable
land, and `generate` raises TerrainProblem when either fails.

- heights: {(x, y): land height} for every tile, even units (the heightmap before shore rings and settling).
- water: ((wet tiles, level), ...): one shore body per sea or river, the form resolve_terrain takes.
- plots: ((x0, y0, x1, y1), ...): disjoint rects of buildable land, largest first, each side at least PLOT_MIN.
"""
import heapq
import math
import random
from typing import NamedTuple

from replica import terrain as rt

STYLES = ("meadow", "valley-river", "forest", "coast", "island", "quarry", "highland", "delta")
SIZES = (64, 96, 128)
STEP = 2
WATER_LEVEL = 10  # every sea and river surface; the bed is two units under it
BASE = WATER_LEVEL + STEP  # the lowest dry ground away from the shore
BUILD_CEILING = 64  # land units; Bronx tops out at 36, and track and buildings need headroom above the ground
MARGIN = 2  # tiles in from the edge that no piece takes (replica in_bounds)
PLOT_MIN = 4
MAX_PLOTS = 24
CAUSEWAY_WIDTH = 3  # the island's dry way in from the north edge: an entrance building is three tiles across
BEACH = 3  # tiles of flat sand at the sea's level along a coast
MEADOW_RELIEF = 8
FOREST_RELIEF = (4, 16)
HIGHLAND_RELIEF = 20
PLATEAUS, PLATEAU_RISE = 5, 3 * STEP  # highland: plateau levels above the lowest, and the rise between two of them
FLOOR_TILES = 36  # the quarry floor holds at least a 6x6 pen
ENCLOSED_MIN = 9  # a delta's wedge of land between two channels holds at least a 3x3
# the least share of flat, dry, buildable land (two tiles in from the edge) each style keeps. Set at least 0.03 under the lowest share
# measured over seeds 1-400 at 64x64 (meadow 0.83, valley-river 0.36, forest 0.67, coast 0.59, island 0.23, quarry 0.76,
# highland 0.19, delta 0.52; forest seed 710 measured 0.64 in a 10,400-map review sweep); the lowest at 96x96 (seeds 1-100) and 128x128 (seeds 1-40) are higher for every style.
FLOORS = {"meadow": 0.80, "valley-river": 0.30, "forest": 0.60, "coast": 0.55, "island": 0.20, "quarry": 0.70,
          "highland": 0.15, "delta": 0.50}
N4 = ((1, 0), (-1, 0), (0, 1), (0, -1))
N8 = tuple((dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy)


class TerrainProblem(ValueError):
    pass


class Terrain(NamedTuple):
    heights: dict
    water: tuple
    plots: tuple


# -- noise --
def _smooth(t):
    return t * t * (3 - 2 * t)


def _normalise(grid):
    lo = min(min(row) for row in grid)
    hi = max(max(row) for row in grid)
    span = (hi - lo) or 1.0
    return [[(v - lo) / span for v in row] for row in grid]


def _value_noise(rng, size, cell):
    """Smoothstep-interpolated random lattice values, one every `cell` tiles."""
    n = size // cell + 2
    lattice = [[rng.random() for _ in range(n)] for _ in range(n)]
    out = []
    for y in range(size):
        gy, fy = divmod(y, cell)
        ty = _smooth(fy / cell)
        row = []
        for x in range(size):
            gx, fx = divmod(x, cell)
            tx = _smooth(fx / cell)
            a = lattice[gy][gx] + (lattice[gy][gx + 1] - lattice[gy][gx]) * tx
            b = lattice[gy + 1][gx] + (lattice[gy + 1][gx + 1] - lattice[gy + 1][gx]) * tx
            row.append(a + (b - a) * ty)
        out.append(row)
    return out


def fbm(rng, size, cell, octaves=3):
    """Fractal value noise in [0, 1] (stretched to the full range), the first octave `cell` tiles across."""
    total = [[0.0] * size for _ in range(size)]
    weight = 1.0
    for _ in range(octaves):
        layer = _value_noise(rng, size, max(cell, 1))
        total = [[t + weight * v for t, v in zip(trow, vrow)] for trow, vrow in zip(total, layer)]
        weight *= 0.5
        cell //= 2
    return _normalise(total)


def line_noise(rng, length, cell):
    """Smooth 1-D noise in [0, 1], one value per tile."""
    n = length // cell + 2
    knots = [rng.random() for _ in range(n)]
    values = [knots[i // cell] + (knots[i // cell + 1] - knots[i // cell]) * _smooth((i % cell) / cell) for i in range(length)]
    lo, hi = min(values), max(values)
    return [(v - lo) / ((hi - lo) or 1.0) for v in values]


def steps(value, amplitude):
    """`value` in [0, 1] as whole land steps, 0 to `amplitude` steps (in land units)."""
    return int(math.floor(value * amplitude + 0.5)) * STEP


# -- operators --
def limit_slope(grid):
    """Lowers tiles until no two 8-neighbours differ by more than a step (lowest first, so the lows hold)."""
    size = len(grid)
    out = [row[:] for row in grid]
    heap = [(out[y][x], y, x) for y in range(size) for x in range(size)]
    heapq.heapify(heap)
    while heap:
        h, y, x = heapq.heappop(heap)
        if h != out[y][x]:
            continue
        for dx, dy in N8:
            nx, ny = x + dx, y + dy
            if 0 <= nx < size and 0 <= ny < size and out[ny][nx] > h + STEP:
                out[ny][nx] = h + STEP
                heapq.heappush(heap, (h + STEP, ny, nx))
    return out


def distance_to(tiles, size):
    """Chebyshev steps from every tile to the nearest of `tiles` (absent when `tiles` is empty)."""
    dist = {t: 0 for t in tiles}
    todo = sorted(tiles)
    while todo:
        nxt = []
        for x, y in todo:
            d = dist[(x, y)] + 1
            for dx, dy in N8:
                n = (x + dx, y + dy)
                if 0 <= n[0] < size and 0 <= n[1] < size and n not in dist:
                    dist[n] = d
                    nxt.append(n)
        todo = nxt
    return dist


def dig(grid, wet):
    """The grid with every wet tile at the water's bed (the slope limit then brings its banks down to the water)."""
    bed = WATER_LEVEL - STEP
    return [[bed if (x, y) in wet else h for x, h in enumerate(row)] for y, row in enumerate(grid)]


def join_columns(spans):
    """Wet tiles for one (y0, y1) span per column, widened where two neighbouring columns do not meet edge to edge."""
    wet = set()
    for x, (y0, y1) in enumerate(spans):
        if x and (y0 > spans[x - 1][1] or y1 < spans[x - 1][0]):
            y0, y1 = min(y0, spans[x - 1][1]), max(y1, spans[x - 1][0])
        wet.update((x, y) for y in range(y0, y1 + 1))
    return wet


def sea_rows(rng, size, depth, wobble):
    """The sea along the south edge: per column, the first wet row."""
    noise = line_noise(rng, size, max(size // 6, 1))
    return [size - depth - int(v * wobble) for v in noise]


def stroke(points, width):
    """Tiles of a channel through `points` (one (x, y) per row, top to bottom), `width` tiles across, 4-connected."""
    tiles = set()
    for i, (x, y) in enumerate(points):
        lo, hi = x, x
        if i:
            px = points[i - 1][0]
            lo, hi = min(lo, px), max(hi, px)
        tiles.update((cx, y) for cx in range(lo, hi + width))
    return tiles


# -- styles: each returns (height grid, wet tiles) --
def _meadow(rng, n):
    v = fbm(rng, n, n // 4)
    return [[BASE + steps(c, 2) for c in row] for row in v], set()


def _forest(rng, n):
    v = fbm(rng, n, n // 4)
    return [[BASE + steps(c, 5) for c in row] for row in v], set()


def _highland(rng, n):
    ridge = fbm(rng, n, n // 3, 4)
    plateau = fbm(rng, n, n // 2, 2)
    mixed = _normalise([[0.6 * (1 - abs(2 * r - 1)) + 0.4 * p for r, p in zip(rrow, prow)]
                        for rrow, prow in zip(ridge, plateau)])
    # wide plateaus PLATEAU_RISE apart (the slope limit turns each rise into a ramp), the top one under the ceiling
    return [[BASE + PLATEAU_RISE * int(math.floor(c * PLATEAUS + 0.5)) for c in row] for row in mixed], set()


def _quarry(rng, n):
    wobble = fbm(rng, n, n // 4)
    rim = fbm(rng, n, n // 4)
    c, half = (n - 1) / 2, n * 0.30
    grid = []
    for y in range(n):
        row = []
        for x in range(n):
            r = max(abs(x - c), abs(y - c)) / (half * (0.94 + 0.12 * wobble[y][x]))
            if r < 0.4:
                h = BASE
            elif r < 1.0:
                h = BASE + STEP * (1 + min(2, int((r - 0.4) / 0.2)))
            else:
                h = BASE + 4 * STEP + steps(rim[y][x], 1)
            row.append(h)
        grid.append(row)
    return grid, set()


def _valley_river(rng, n):
    meander = line_noise(rng, n, max(n // 4, 1))
    centre = [int(n / 2 + (m - 0.5) * n / 4) for m in meander]
    crossings = [n // 4, n // 2, 3 * n // 4]
    spans = []
    for x in range(n):
        near = [xc for xc in crossings if abs(x - xc) <= 3]
        if near:
            y = centre[near[0]]
            spans.append((y, y) if abs(x - near[0]) <= 1 else (y, y + 1))
        else:
            spans.append((centre[x], centre[x] + 1))
    wet = join_columns(spans)
    noise = fbm(rng, n, n // 4)
    grid = []
    for y in range(n):
        row = []
        for x in range(n):
            y0, y1 = spans[x]
            d = max(y0 - y, y - y1, 0)
            row.append(BASE + steps(0.8 * min(1.0, d / (n * 0.4)) ** 0.8 + 0.2 * noise[y][x], 9))
        grid.append(row)
    return grid, wet


def _coast(rng, n):
    first = sea_rows(rng, n, n // 6, n // 8)
    wet = {(x, y) for x in range(n) for y in range(first[x], n)}
    dist = distance_to(wet, n)
    noise = fbm(rng, n, n // 4)
    grid = []
    for y in range(n):
        row = []
        for x in range(n):
            d = dist[(x, y)]
            if d <= BEACH:
                row.append(WATER_LEVEL)
            else:
                row.append(BASE + steps(0.7 * min(1.0, (d - BEACH) / (n * 0.6)) + 0.3 * noise[y][x], 6))
        grid.append(row)
    return grid, wet


def _island(rng, n):
    knots = [rng.random() for _ in range(16)]
    noise = fbm(rng, n, n // 4)
    c = n / 2
    land = {}
    for y in range(n):
        for x in range(n):
            dx, dy = x + 0.5 - c, y + 0.5 - c
            a = (math.atan2(dy, dx) / (2 * math.pi)) % 1.0 * 16
            i, f = int(a) % 16, _smooth(a - int(a))
            radius = n * (0.30 + 0.08 * (knots[i] + (knots[(i + 1) % 16] - knots[i]) * f))
            dist = math.hypot(dx, dy)
            if dist < radius:
                land[(x, y)] = 1 - dist / radius
    causeway = set()
    for x in range(n // 2 - CAUSEWAY_WIDTH // 2, n // 2 - CAUSEWAY_WIDTH // 2 + CAUSEWAY_WIDTH):
        y = 0
        while (x, y) not in land:
            causeway.add((x, y))
            y += 1
    wet = {(x, y) for y in range(n) for x in range(n) if (x, y) not in land and (x, y) not in causeway}
    grid = [[WATER_LEVEL if (x, y) in causeway else BASE + steps(0.6 * land.get((x, y), 0) + 0.4 * noise[y][x], 4)
             for x in range(n)] for y in range(n)]
    return grid, wet


def _delta(rng, n):
    first = sea_rows(rng, n, n // 8, n // 16)
    wet = {(x, y) for x in range(n) for y in range(first[x], n)}
    x0 = int(n * (0.35 + 0.3 * rng.random()))
    split = int(n * 0.35)
    count = 2 + (rng.random() < 0.5)
    mouths = [int(n * (0.2 + 0.6 * i / (count - 1)) + (rng.random() - 0.5) * n * 0.06) for i in range(count)]
    wet |= stroke([(x0, y) for y in range(split + 1)], 3)
    shore = min(first)
    # every channel leaves the trunk's foot and runs to the south edge; they share one meander, so two channels never cross
    # (their gap, (mouth - mouth') * smooth(t), only grows) and each pair encloses a wedge of land with the sea
    wiggle = line_noise(rng, n, max(n // 8, 1))
    for mouth in mouths:
        points = []
        for y in range(split, n):
            t = min((y - split) / max(shore - split, 1), 1.0)
            sway = (wiggle[y] - 0.5) * n / 12 * math.sin(math.pi * t)
            points.append((int(x0 + (mouth - x0) * _smooth(t) + sway), y))
        wet |= stroke(points, 2)
    noise = fbm(rng, n, n // 4)
    return [[BASE + steps(c, 2) for c in row] for row in noise], wet


BUILDERS = {"meadow": _meadow, "valley-river": _valley_river, "forest": _forest, "coast": _coast, "island": _island,
            "quarry": _quarry, "highland": _highland, "delta": _delta}


# -- checks --
def _component(start, tiles):
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for dx, dy in N4:
            m = (x + dx, y + dy)
            if m in tiles and m not in seen:
                seen.add(m)
                todo.append(m)
    return seen


def wet_tiles(t):
    return set().union(*(tiles for tiles, _ in t.water)) if t.water else set()


def buildable(grid, slopes, wet, size):
    """Flat, dry tiles MARGIN in from the edge, off every shore and under the ceiling: ground a pen or path can take."""
    out = set()
    for y in range(MARGIN, size - MARGIN):
        for x in range(MARGIN, size - MARGIN):
            if (x, y) in wet or any((x + dx, y + dy) in wet for dx, dy in N8):
                continue
            if not slopes[(x, y)] and grid[y][x] <= BUILD_CEILING:
                out.add((x, y))
    return out


def _relief(grid, size):
    heights = [grid[y][x] for y in range(1, size - 1) for x in range(1, size - 1)]
    return min(heights), max(heights)


def enclosed_land(wet, size):
    """The dry pieces of at least ENCLOSED_MIN tiles that touch no map edge: in a delta, the wedges between channels."""
    dry = {(x, y) for y in range(size) for x in range(size)} - wet
    pieces, seen = [], set()
    for t in sorted(dry):
        if t in seen:
            continue
        piece = _component(t, dry)
        seen |= piece
        if len(piece) >= ENCLOSED_MIN and not any(x in (0, size - 1) or y in (0, size - 1) for x, y in piece):
            pieces.append(piece)
    return pieces


def _style_problems(style, t, grid, wet, size):
    lo, hi = _relief(grid, size)
    south = [(x, size - 1) for x in range(size)]
    north = [(x, 0) for x in range(size)]
    if style in ("meadow", "forest", "highland", "quarry") and t.water:
        return [f"{style} has water"]
    if style == "meadow" and hi - lo > MEADOW_RELIEF:
        return [f"meadow relief {hi - lo} is over {MEADOW_RELIEF}"]
    if style == "forest" and not FOREST_RELIEF[0] <= hi - lo <= FOREST_RELIEF[1]:
        return [f"forest relief {hi - lo} is outside {FOREST_RELIEF}"]
    if style == "highland" and (hi - lo < HIGHLAND_RELIEF or max(max(r) for r in grid) > BUILD_CEILING):
        return [f"highland runs {lo} to {hi}: needs {HIGHLAND_RELIEF} of relief under {BUILD_CEILING}"]
    if style == "quarry":
        floor = {(x, y) for y in range(1, size - 1) for x in range(1, size - 1) if grid[y][x] == lo}
        if len(floor) < FLOOR_TILES or _component(min(floor), floor) != floor:
            return [f"the quarry floor is {len(floor)} tiles or in pieces"]
    if style in ("valley-river", "coast", "delta") and len(t.water) != 1:
        return [f"{style} needs one water body, has {len(t.water)}"]
    if style == "valley-river":
        west = sorted(tile for tile in wet if tile[0] == 0)
        widths = [sum((x, y) in wet for y in range(size)) for x in range(MARGIN, size - MARGIN)]
        if not west or not any(x == size - 1 for x, _ in _component(west[0], wet)) or 1 not in widths \
                or any(tile in wet for tile in north + south):
            return ["the river does not run west to east with a one-tile crossing"]
    if style in ("coast", "delta") and not all(tile in wet for tile in south):
        return [f"the {style} sea does not fill the south edge"]
    if style == "coast":
        shore = {(x + dx, y + dy) for x, y in wet for dx, dy in N8} - wet
        if any(grid[y][x] != WATER_LEVEL for x, y in shore if rt.is_interior((x, y), size)):
            return ["the coast has no beach at the sea's level"]
    if style == "delta" and (not any(tile in wet for tile in north) or _component(south[0], wet) != wet
                             or not enclosed_land(wet, size)):
        return ["the delta does not branch into two channels from the north edge to the sea"]
    if style == "island":
        edge = sorted({(x, y) for x in range(size) for y in (0, size - 1)} | {(x, y) for y in range(size) for x in (0, size - 1)})
        dry_edge = [tile for tile in edge if tile not in wet]
        dry = {(x, y) for y in range(size) for x in range(size)} - wet
        if len(dry_edge) != CAUSEWAY_WIDTH or any(y for _, y in dry_edge) or _component(dry_edge[0], dry) != dry:
            return ["the island is not ringed by water but for one causeway joined to all its land"]
    return []


def _entrance_problems(wet, size):
    row = "".join("0" if (x, 0) in wet or (x, 1) in wet else "1" for x in range(size))
    return [] if max(len(r) for r in row.split("0")) >= CAUSEWAY_WIDTH else ["no dry ground on the north edge for an entrance"]


def _check(style, t, grid, slopes, size):
    wet = wet_tiles(t)
    problems = _style_problems(style, t, grid, wet, size) + _entrance_problems(wet, size)
    share = len(buildable(grid, slopes, wet, size)) / (size - 2 * MARGIN) ** 2
    if share < FLOORS[style]:
        problems.append(f"{style}: buildable share {share:.2f} is under its floor {FLOORS[style]}")
    return problems


def settle(t, size):
    """(settled grid, slopes) of a terrain under the loader's rules."""
    _, _, grid, slopes = rt.resolve_terrain(t.heights, t.water, size)
    return grid, slopes


def problems(style, t, size):
    """What is wrong with terrain `t` for `style`: its invariant, the north-edge entrance ground and its buildable floor."""
    grid, slopes = settle(t, size)
    return _check(style, t, grid, slopes, size)


def buildable_share(t, size):
    grid, slopes = settle(t, size)
    return len(buildable(grid, slopes, wet_tiles(t), size)) / (size - 2 * MARGIN) ** 2


# -- plots --
def _largest_rect(land, size):
    """The largest rect of `land` with both sides at least PLOT_MIN, as (area, -y0, -x0, rect), or None."""
    best = None
    hist = [0] * size
    for y in range(size):
        hist = [hist[x] + 1 if (x, y) in land else 0 for x in range(size)]
        stack = []
        for x in range(size + 1):
            h = hist[x] if x < size else 0
            start = x
            while stack and stack[-1][1] >= h:
                start, height = stack.pop()
                width = x - start
                if height >= PLOT_MIN and width >= PLOT_MIN:
                    rect = (start, y - height + 1, x - 1, y)
                    key = (height * width, -rect[1], -rect[0], rect)
                    if best is None or key > best:
                        best = key
            stack.append((start, h))
    return best


def plots(land, size):
    """Disjoint rects of `land`, largest first, each side at least PLOT_MIN, at most MAX_PLOTS."""
    left, out = set(land), []
    while len(out) < MAX_PLOTS:
        best = _largest_rect(left, size)
        if best is None:
            break
        x0, y0, x1, y1 = best[3]
        out.append(best[3])
        left -= {(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)}
    return tuple(out)


# -- the generator --
def generate(style, size, seed):
    """The terrain of one map. Raises ValueError for an unknown style or size, TerrainProblem when the result breaks its
    style's invariant or buildable floor."""
    if style not in BUILDERS:
        raise ValueError(f"unknown terrain style {style!r}: expected one of {', '.join(STYLES)}")
    if size not in SIZES:
        raise ValueError(f"unsupported map size {size}: expected one of {', '.join(map(str, SIZES))}")
    rng = random.Random(f"{style}:{size}:{seed}")
    grid, wet = BUILDERS[style](rng, size)
    grid = limit_slope(dig(grid, wet))
    heights = {(x, y): grid[y][x] for y in range(size) for x in range(size)}
    water = ((frozenset(wet), WATER_LEVEL),) if wet else ()
    t = Terrain(heights, water, ())
    settled, slopes = settle(t, size)
    found = _check(style, t, settled, slopes, size)
    if found:
        raise TerrainProblem(f"{style} {size}x{size} seed {seed}: " + "; ".join(found))
    return t._replace(plots=plots(buildable(settled, slopes, wet, size), size))


def to_json(t):
    """A JSON-ready form of a terrain (rows of heights, sorted wet tiles), for previews and byte comparisons."""
    size = int(math.isqrt(len(t.heights)))
    return {"heights": [[t.heights[(x, y)] for x in range(size)] for y in range(size)],
            "water": [{"level": level, "tiles": sorted(list(tile) for tile in tiles)} for tiles, level in t.water],
            "plots": [list(p) for p in t.plots]}
