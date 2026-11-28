#!/usr/bin/env python3
"""Writes the M25 scale fixture: a 160x160 layout with hills, a river and lake, about 20 pens and a path grid.

    python3 -I tools/zoo-layout/make_fixtures.py [out_dir]     # default: test/tests/testdata/zoo/layouts

Writes scale-160.json and scale-160-height.png. Stdlib only and deterministic: the same script always writes the same
bytes. Before writing it checks the park against the loader's own rules (a Python port of the terrain settling), so a
bad edit fails here with a message rather than in the loader.

Terrain recipe. The land is base height 14 plus a hill function, capped so that the ground rises at most one step per
tile away from everything that needs level ground (paths, flat pens, the entrance, shops). Water is carved below
the base: a three-tile-wide river core at height 10 with a rim at 12, ending in a lake. Two pens stand on real
hillsides (M25b, D-3714): the land climbs (or falls) across the whole pen and the fence crosses the slope. One rises to
the east, one falls to the south-east. The pen's west column stays at the avenue's level (the path beside it must not
slope across its run), and the gate tile and the tiles under troughs, enrichment and ponds sit on a level 3x3 patch,
because those need flat ground. A hillside pen's foliage count is chosen to fit its flat free tiles.
"""
import json
import math
import os
import struct
import sys
import zlib

SIZE = 160
BASE = 14
STEP = 2
WATER_LEVEL = 12
LOW, HIGH = 6, 46  # greyscale range of the heightmap: pixel 0 -> LOW, 255 -> HIGH
MAX_RISE_STEPS = 8

# Direction: 0 = -x (west), 1 = +y (south), 2 = +x (east), 3 = -y (north). Tiles are [x, y].
WEST, SOUTH, EAST, NORTH = 0, 1, 2, 3
DIR_NAME = {WEST: "west", SOUTH: "south", EAST: "east", NORTH: "north"}
DIR_STEP = {WEST: (-1, 0), SOUTH: (0, 1), EAST: (1, 0), NORTH: (0, -1)}

SPINE_Y = 80
AVENUE_XS = (45, 85, 125)
AVENUE_Y0, AVENUE_Y1 = 12, 148

STEEL = "zoo.wall.fence_steel"
WOOD = "zoo.wall.fence_wood"
GATE = "zoo.wall.fence_gate"
GRASS = None
SAND = "rct2.terrain_surface.sand"


def pen(name, rects, gate_tile, gate_edge, species, count, barrier, surface=GRASS, troughs=1, enrichment=1,
        foliage=0, ponds=0, pool=None, glass=None, relief=None):
    return {
        "name": name, "rects": rects, "gate": (gate_tile, gate_edge), "species": species, "count": count,
        "barrier": barrier, "surface": surface, "troughs": troughs, "enrichment": enrichment, "foliage": foliage,
        "ponds": ponds, "pool": pool, "glass": glass, "relief": relief, "flat": relief is None,
    }


PENS = [
    # North of the spine, gates on the spine (edge south).
    pen("capybara", [[5, 66, 20, 79]], [8, 79], SOUTH, "zoo.animal.capybara", 6, WOOD, foliage=24, ponds=2),
    pen("kangaroo", [[22, 70, 34, 79]], [26, 79], SOUTH, "zoo.animal.red_kangaroo", 4, STEEL, foliage=12),
    pen("meerkat", [[36, 68, 44, 79]], [40, 79], SOUTH, "zoo.animal.meerkat", 6, WOOD, surface=SAND, enrichment=2,
        foliage=4),
    pen("zebra", [[47, 60, 62, 79]], [51, 79], SOUTH, "zoo.animal.zebra", 5, STEEL, foliage=20),
    pen("giraffe", [[64, 66, 78, 79]], [70, 79], SOUTH, "zoo.animal.giraffe", 3, STEEL, foliage=14),
    pen("lemur", [[87, 66, 99, 79]], [92, 79], SOUTH, "zoo.animal.ring_tailed_lemur", 4, STEEL, enrichment=2,
        foliage=40),
    pen("red-panda", [[101, 66, 111, 79]], [105, 79], SOUTH, "zoo.animal.red_panda", 3, STEEL, enrichment=2,
        foliage=40),
    # Pool exhibits: glass on the spine side, gate on the avenue.
    pen("hippo", [[113, 70, 124, 79]], [124, 75], EAST, "zoo.animal.hippo", 2, STEEL, troughs=1, enrichment=1,
        pool=[[115, 72, 122, 77]], glass=SOUTH),
    # South of the spine, gates on the spine (edge north).
    pen("rhino", [[46, 81, 77, 112]], [50, 81], NORTH, "zoo.animal.white_rhino", 3, STEEL, foliage=60),
    pen("elephant", [[87, 81, 118, 112]], [91, 81], NORTH, "zoo.animal.elephant", 3, STEEL, foliage=60),
    pen("lion", [[5, 81, 20, 96]], [8, 81], NORTH, "zoo.animal.lion", 2, STEEL, foliage=16),
    pen("tortoise", [[22, 81, 34, 92]], [26, 81], NORTH, "zoo.animal.giant_tortoise", 4, STEEL, foliage=12),
    # East of avenue 125.
    pen("gorilla", [[126, 81, 141, 100]], [126, 85], WEST, "zoo.animal.gorilla", 4, STEEL, foliage=40),
    pen("tiger-L", [[126, 102, 145, 111], [126, 112, 135, 125]], [126, 106], WEST, "zoo.animal.tiger", 2, STEEL,
        foliage=40),
    pen("crocodile", [[113, 114, 124, 123]], [124, 118], EAST, "zoo.animal.nile_crocodile", 2, STEEL, surface=SAND,
        pool=[[115, 116, 122, 121]], glass=NORTH),
    # North, along avenues 45 and 125.
    pen("flamingo", [[29, 14, 44, 29]], [44, 20], EAST, "zoo.animal.flamingo", 6, WOOD, surface=SAND, troughs=1,
        enrichment=0, foliage=6, ponds=2),
    pen("zebra-north", [[46, 14, 61, 29]], [46, 20], WEST, "zoo.animal.zebra", 4, STEEL, foliage=20),
    pen("giraffe-north", [[69, 14, 84, 29]], [84, 20], EAST, "zoo.animal.giraffe", 2, STEEL, foliage=14),
    # Hillside pens (M25b): the fence crosses the slope. One climbs to the east, one falls to the south-east.
    pen("kangaroo-hill", [[126, 14, 140, 28]], [126, 20], WEST, "zoo.animal.red_kangaroo", 4, STEEL, foliage=10,
        relief="rise"),
    pen("capybara-slope", [[126, 34, 140, 48]], [126, 40], WEST, "zoo.animal.capybara", 5, WOOD, enrichment=0, foliage=10,
        ponds=1, relief="fall"),
]

SHOPS = [
    ("zoo.ride.food_stall", [40, 81], NORTH),
    ("zoo.ride.drink_stall", [80, 81], NORTH),
    ("zoo.ride.gift_shop", [120, 81], NORTH),
]
ENTRANCE = ([3, SPINE_Y], EAST)
SPAWN = ([1, SPINE_Y], WEST)

# The river runs from the north down to the lake; the lake is an ellipse.
RIVER_Y0, RIVER_Y1 = 3, 42
RIVER_X = 104
LAKE_CENTRE = (104, 50)
LAKE_RADII = (11, 8)


# ---- geometry helpers -------------------------------------------------------------------------------------------------
def rect_tiles(rect):
    x0, y0, x1, y1 = rect
    return [(x, y) for y in range(y0, y1 + 1) for x in range(x0, x1 + 1)]


def run_tiles(a, b):
    sx = (b[0] > a[0]) - (b[0] < a[0])
    sy = (b[1] > a[1]) - (b[1] < a[1])
    n = max(abs(b[0] - a[0]), abs(b[1] - a[1]))
    return [(a[0] + sx * i, a[1] + sy * i) for i in range(n + 1)]


def path_runs():
    """Straight runs (from, to): the outside stub, the spine with the entrance gap, and the avenues in two halves."""
    runs = [((1, SPINE_Y), (2, SPINE_Y)), ((4, SPINE_Y), (155, SPINE_Y))]
    for x in AVENUE_XS:
        runs.append(((x, AVENUE_Y0), (x, SPINE_Y - 1)))
        runs.append(((x, SPINE_Y + 1), (x, AVENUE_Y1)))
    return runs


def pen_tiles(p):
    return sorted(set(t for r in p["rects"] for t in rect_tiles(r)))


def water_tiles():
    """(core, rim): river and lake tiles dug to BASE-4 and BASE-2."""
    core = set()
    for y in range(RIVER_Y0, RIVER_Y1 + 1):
        cx = RIVER_X + round(5 * math.sin((y - RIVER_Y0) / 8.0))
        for x in range(cx - 1, cx + 2):
            core.add((x, y))
    cx, cy = LAKE_CENTRE
    rx, ry = LAKE_RADII
    for y in range(cy - ry, cy + ry + 1):
        for x in range(cx - rx, cx + rx + 1):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0:
                core.add((x, y))
    rim = set()
    for (x, y) in core:
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                t = (x + dx, y + dy)
                if t not in core:
                    rim.add(t)
    return core, rim


def chebyshev_distance(seed_tiles):
    """Distance in steps (8-neighbour) to the nearest seed tile, for every interior tile."""
    inf = 10 ** 6
    dist = [[inf] * SIZE for _ in range(SIZE)]
    frontier = []
    for (x, y) in seed_tiles:
        dist[y][x] = 0
        frontier.append((x, y))
    while frontier:
        nxt = []
        for (x, y) in frontier:
            d = dist[y][x] + 1
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 1 <= nx < SIZE - 1 and 1 <= ny < SIZE - 1 and dist[ny][nx] > d:
                        dist[ny][nx] = d
                        nxt.append((nx, ny))
        frontier = nxt
    return dist


def hill(x, y):
    """Rolling hills in step units, 0..MAX_RISE_STEPS, with a slope of well under one step per tile."""
    value = (3.0 + 2.5 * math.sin(x / 13.0 + 0.5) * math.cos(y / 17.0) + 1.5 * math.sin((x + y) / 9.0)
             + 3.0 * math.exp(-((x - 146) ** 2 + (y - 31) ** 2) / (2 * 14.0 ** 2)))
    return max(0.0, min(float(MAX_RISE_STEPS), value))


# ---- the terrain ------------------------------------------------------------------------------------------------------
def level_tiles():
    """Tiles that must be level: paths, flat pens, the entrance (three wide) and the shops, and the spawn stub."""
    tiles = set()
    for a, b in path_runs():
        tiles.update(run_tiles(a, b))
    for p in PENS:
        if p["flat"]:
            tiles.update(pen_tiles(p))
    ex, ey = ENTRANCE[0]
    tiles.update({(ex, ey - 1), (ex, ey), (ex, ey + 1)})  # the entrance is three tiles wide
    tiles.add(tuple(SPAWN[0]))
    for _obj, tile, _facing in SHOPS:
        tiles.add(tuple(tile))
    return tiles


def fixture_tiles(p):
    """Where the loader's LayOutPen puts troughs, enrichment and ponds on the first rect (Scenarios.cpp), plus the gate
    tile: the tiles that need level ground."""
    x0, y0, x1, y1 = p["rects"][0]
    width, depth = x1 - x0 + 1, y1 - y0 + 1
    ponds = [(x0 + 1 + i, y1 - 1) for i in range(min(p["ponds"], max(width - 2, 0)))]
    tiles = list(ponds)
    for i in range(p["troughs"]):
        t = (x1 - 1 - i, y0 + depth // 2)
        tiles.append((x1 - i, y1) if t in ponds else t)
    tiles += [(x1 - i, y0) for i in range(p["enrichment"])]
    tiles.append(tuple(p["gate"][0]))
    return tiles


def tilt_steps(p, x, y):
    """The hillside's height above the base, in steps, at a tile: climbs east, or falls to the south-east."""
    x0, y0 = p["rects"][0][0], p["rects"][0][1]
    if p["relief"] == "rise":
        return min(2, (x - x0) // 5)
    return -min(3, (x - x0 + max(0, y - y0)) // 8)  # diagonal contours: no two steps meet at a tile corner


HILL_MARGIN = 1  # the hillside carries on this far round the fence before it blends into the rolling land


def hillside_steps(level, water):
    """tile -> steps for every hillside pen: its rect plus a margin (kept off level ground), the same tilt throughout,
    with a level 3x3 patch under each tile that needs flat ground."""
    steps = {}
    for p in PENS:
        if p["flat"]:
            continue
        x0, y0, x1, y1 = p["rects"][0]
        for y in range(y0 - HILL_MARGIN, y1 + HILL_MARGIN + 1):
            for x in range(x0, x1 + HILL_MARGIN + 1):
                if (x, y) not in level and (x, y) not in water:
                    steps[(x, y)] = tilt_steps(p, x, y)
        for fx, fy in fixture_tiles(p):
            at = tilt_steps(p, fx, fy)
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if (fx + dx, fy + dy) in steps:
                        steps[(fx + dx, fy + dy)] = at
    return steps


def relax(heights, fixed):
    """One-step-a-tile limit for the tiles that are not fixed: raise a tile to within a step of its highest neighbour,
    lower it to within a step of its lowest, until nothing changes. Blends the rolling land into a hillside."""
    changed = True
    while changed:
        changed = False
        for y in range(1, SIZE - 1):
            for x in range(1, SIZE - 1):
                if (x, y) in fixed:
                    continue
                near = [heights[y + dy][x + dx] for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                        if (dx or dy) and 1 <= x + dx < SIZE - 1 and 1 <= y + dy < SIZE - 1]
                v = min(max(heights[y][x], max(near) - STEP), min(near) + STEP)
                if v != heights[y][x]:
                    heights[y][x] = v
                    changed = True


def design_heights():
    core, rim = water_tiles()
    level = level_tiles()
    clash = level & (core | rim)
    assert not clash, f"water meets level ground at {sorted(clash)[:5]}"
    hills = hillside_steps(level, core | rim)
    clash = {t for p in PENS if not p["flat"] for t in pen_tiles(p) if t not in hills}
    assert not clash, f"a hillside pen meets level ground or water at {sorted(clash)[:5]}"
    dist = chebyshev_distance(set(level | core | rim))
    heights = [[BASE] * SIZE for _ in range(SIZE)]
    for y in range(1, SIZE - 1):
        for x in range(1, SIZE - 1):
            if (x, y) in hills:
                steps = hills[(x, y)]
            elif (x, y) in core:
                steps = -2
            elif (x, y) in rim:
                steps = -1
            else:
                steps = int(math.floor(round(min(hill(x, y), dist[y][x] - 1), 6))) if dist[y][x] >= 1 else 0
                steps = max(0, steps)
            heights[y][x] = BASE + STEP * steps
    relax(heights, set(hills) | level | core | rim)
    return heights, core, rim


def greyscale_for(height):
    k = height - LOW
    value = -(-k * 255 // (HIGH - LOW))  # ceil
    assert 0 <= value <= 255, height
    assert LOW + (value * (HIGH - LOW)) // 255 == height
    return value


def png_bytes(rows):
    """8-bit greyscale PNG, no interlace, one filter-0 scanline per row."""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def heightmap_rows(heights):
    """Pixel (px, py) lands on tile (1 + py, 1 + px): rows are tile x, columns are tile y."""
    return [[greyscale_for(heights[px + 1][py + 1]) for px in range(SIZE - 2)] for py in range(SIZE - 2)]


# ---- a port of the loader's terrain settling, to check the design before it is written --------------------------------
CORNERS = (("N", 1, 1), ("E", 1, 0), ("S", 0, 0), ("W", 0, 1))


def settle(heights):
    """Returns (settled heights, set of raised corners per tile) as TerrainGrid.cpp computes them."""
    grid = [row[:] for row in heights]
    for y in range(SIZE):  # the map border takes its interior neighbour's height
        grid[y][0], grid[y][SIZE - 1] = grid[y][1], grid[y][SIZE - 2]
    for x in range(SIZE):
        grid[0][x], grid[SIZE - 1][x] = grid[1][x], grid[SIZE - 2][x]
    slopes = {}
    changed = True
    while changed:
        changed = False
        nxt = [row[:] for row in grid]
        for y in range(1, SIZE - 1):
            for x in range(1, SIZE - 1):
                own = grid[y][x]
                raised = set()
                for name, cx, cy in CORNERS:
                    dx, dy = (1 if cx else -1), (1 if cy else -1)
                    if grid[y][x + dx] > own or grid[y + dy][x] > own or grid[y + dy][x + dx] > own:
                        raised.add(name)
                if len(raised) == 4:
                    nxt[y][x] = own + STEP
                    changed = True
                slopes[(x, y)] = frozenset(raised)
        grid = nxt
    return grid, slopes


def is_diagonal_steep(grid, x, y, raised):
    if len(raised) != 3:
        return False
    down = ({"N", "E", "S", "W"} - raised).pop()
    cx, cy = {n: (cx, cy) for n, cx, cy in CORNERS}[down]
    dx, dy = (-1 if cx else 1), (-1 if cy else 1)
    return grid[y + dy][x + dx] - grid[y][x] >= 2 * STEP


def classify_path(slope):
    """flat / alongX / alongY / corner-down / bad, as LayoutValidate.cpp's ClassifyForPath."""
    n = len(slope)
    if n == 0:
        return "flat"
    if n == 2:
        if slope in (frozenset("NE"), frozenset("SW")):
            return "alongX"  # kTileSlopeNESideUp / SWSideUp
        if slope in (frozenset("SE"), frozenset("NW")):
            return "alongY"
        return "bad"
    if n == 3:
        return "corner-down"
    return "bad"


def edge_rise(grid, slopes, tile, edge):
    """How much higher one end of a tile's edge sits than the other (0 for a flat edge)."""
    x, y = tile
    heights = {}
    for name, _cx, _cy in CORNERS:
        heights[name] = grid[y][x] + (STEP if name in slopes[tile] else 0)
    if is_diagonal_steep(grid, x, y, slopes[tile]):
        down = ({"N", "E", "S", "W"} - slopes[tile]).pop()
        heights[{"N": "S", "S": "N", "E": "W", "W": "E"}[down]] += STEP
    a, b = {WEST: ("S", "W"), EAST: ("E", "N"), SOUTH: ("N", "W"), NORTH: ("E", "S")}[edge]
    return abs(heights[a] - heights[b])


def validate(heights):
    grid, slopes = settle(heights)
    problems = []
    for a, b in path_runs():
        tiles = run_tiles(a, b)
        along_x = a[1] == b[1]
        for (x, y) in tiles:
            kind = classify_path(slopes[(x, y)])
            if is_diagonal_steep(grid, x, y, slopes[(x, y)]):
                kind = "bad"
            if kind in ("flat", "corner-down"):
                continue
            if kind == "bad" or (len(tiles) > 1 and along_x != (kind == "alongX")):
                problems.append(f"path {a}->{b} on {kind} ground at {(x, y)}")
                break
    ex, ey = ENTRANCE[0]
    for label, tile in [(f"entrance {dy}", (ex, ey + dy)) for dy in (-1, 0, 1)] + [(f"shop {s[0]}", tuple(s[1])) for s in SHOPS]:
        if slopes[tile]:
            problems.append(f"{label} at {tile} is not flat")
    for p in PENS:
        tiles = pen_tiles(p)
        sloped = sum(1 for t in tiles if slopes[t] or grid[t[1]][t[0]] != BASE)
        if p["flat"] and sloped:
            problems.append(f"flat pen {p['name']} has {sloped} uneven tiles")
        if not p["flat"] and sloped < len(tiles) // 2:
            problems.append(f"hillside pen {p['name']} has only {sloped} of {len(tiles)} tiles off the base height")
        for t in fixture_tiles(p):
            if slopes[t]:
                problems.append(f"{p['name']}: the tile at {t} (gate, trough, enrichment or pond) is not flat")
        free = [t for t in tiles if t not in set(fixture_tiles(p)) and not slopes[t]
                and not any(t in set(rect_tiles(r)) for r in (p["pool"] or []))]
        if len(free) < p["foliage"]:
            problems.append(f"{p['name']}: {p['foliage']} foliage items but only {len(free)} flat free tiles")
    # A fence may cross a slope (M25b) but only by one step, the slope the sprites cover; a gate stands on a flat edge.
    for p in PENS:
        tiles = set(pen_tiles(p))
        gate_tile, gate_edge = p["gate"]
        for (x, y) in sorted(tiles):
            for edge, (dx, dy) in DIR_STEP.items():
                if (x + dx, y + dy) in tiles:
                    continue
                rise = edge_rise(grid, slopes, (x, y), edge)
                if rise > STEP:
                    problems.append(f"{p['name']}: the fence at {(x, y)} edge {DIR_NAME[edge]} climbs {rise // STEP} steps")
                if [x, y] == list(gate_tile) and edge == gate_edge and rise:
                    problems.append(f"{p['name']}: the gate edge at {(x, y)} is sloped")
    # The ground must stay within one step per tile (no cliffs), the design's promise.
    worst, where = 0, None
    for y in range(1, SIZE - 1):
        for x in range(1, SIZE - 1):
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if not (1 <= x + dx < SIZE - 1 and 1 <= y + dy < SIZE - 1):
                        continue
                    d = abs(heights[y][x] - heights[y + dy][x + dx])
                    if d > worst:
                        worst, where = d, (x, y, dx, dy)
    if worst > STEP:
        problems.append(f"terrain has a {worst // STEP}-step drop between neighbours at {where}")
    return problems


def validate_pens_and_paths():
    problems = []
    owner = {}
    for p in PENS:
        tiles = pen_tiles(p)
        if len(tiles) > 1024:
            problems.append(f"{p['name']} covers {len(tiles)} tiles")
        for r in p["rects"]:
            if r[2] - r[0] + 1 > 32 or r[3] - r[1] + 1 > 32:
                problems.append(f"{p['name']} rect {r} is over 32 a side")
            if min(r[0], r[1]) < 1 or max(r[2], r[3]) > SIZE - 2:
                problems.append(f"{p['name']} rect {r} touches the map border")
        for t in tiles:
            if t in owner:
                problems.append(f"{p['name']} overlaps {owner[t]} at {t}")
            owner[t] = p["name"]
        tile_set = set(tiles)
        gate_tile, gate_edge = p["gate"]
        if tuple(gate_tile) not in set(rect_tiles(p["rects"][0])):
            problems.append(f"{p['name']} gate is not in rects[0]")
        dx, dy = DIR_STEP[gate_edge]
        if (gate_tile[0] + dx, gate_tile[1] + dy) in tile_set:
            problems.append(f"{p['name']} gate edge points into the pen")
    path_set = set()
    for a, b in path_runs():
        path_set.update(run_tiles(a, b))
    for t in sorted(path_set):
        if t in owner:
            problems.append(f"a path crosses {owner[t]} at {t}")
    for p in PENS:
        gate_tile, gate_edge = p["gate"]
        dx, dy = DIR_STEP[gate_edge]
        across = (gate_tile[0] + dx, gate_tile[1] + dy)
        if across not in path_set:
            problems.append(f"{p['name']}: no path across the gate at {across}")
    # Every pen's pool keeps one tile in from the rim.
    for p in PENS:
        if p["pool"]:
            tiles = set(pen_tiles(p))
            for t in (t for r in p["pool"] for t in rect_tiles(r)):
                if any((t[0] + dx, t[1] + dy) not in tiles for dx, dy in DIR_STEP.values()) or t not in tiles:
                    problems.append(f"{p['name']} pool tile {t} is on the rim")
                    break
    # Path connectivity from the entrance's front tile.
    start = (4, SPINE_Y)
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for dx, dy in DIR_STEP.values():
            n = (x + dx, y + dy)
            if n in path_set and n not in seen:
                seen.add(n)
                todo.append(n)
    if seen != path_set - {(1, SPINE_Y), (2, SPINE_Y)}:
        problems.append("the path network is not one connected piece")
    shop_tiles = {tuple(s[1]) for s in SHOPS}
    for t in shop_tiles:
        if t in owner or t in path_set:
            problems.append(f"shop at {t} stands on a pen or a path")
    for obj, tile, facing in SHOPS:
        dx, dy = DIR_STEP[facing]
        if (tile[0] + dx, tile[1] + dy) not in path_set:
            problems.append(f"shop {obj} at {tile} does not face a path")
    return problems


# ---- the layout file --------------------------------------------------------------------------------------------------
def water_rects(core, rim):
    """One rectangle per row of river and lake (core and rim), merged where tiles touch."""
    rows = {}
    for (x, y) in core | rim:
        rows.setdefault(y, []).append(x)
    rects = []
    for y in sorted(rows):
        xs = sorted(rows[y])
        start = prev = xs[0]
        for x in xs[1:] + [None]:
            if x is None or x != prev + 1:
                rects.append([start, y, prev, y])
                if x is not None:
                    start = x
            prev = x
    return rects


def layout_json(core, rim):
    pens = []
    for p in PENS:
        gate_tile, gate_edge = p["gate"]
        entry = {
            "rects": p["rects"],
            "barrier": p["barrier"],
            "gate": {"tile": gate_tile, "edge": DIR_NAME[gate_edge], "object": GATE},
            "habitat": {"troughs": p["troughs"], "enrichment": p["enrichment"], "foliage": p["foliage"],
                        "ponds": p["ponds"]},
            "animals": [{"species": p["species"], "count": p["count"]}],
        }
        if p["surface"]:
            entry["surface"] = p["surface"]
        if p["pool"]:
            entry["pool"] = {"rects": p["pool"], "depth": 2, "glass": DIR_NAME[p["glass"]]}
        pens.append(entry)
    animals = sum(p["count"] for p in PENS)
    return {
        "schemaVersion": 1,
        "seed": [1592590337, 1592590338],
        "map": {"width": SIZE, "height": SIZE},
        "terrain": {
            "baseHeight": BASE,
            "heightmap": {"png": "scale-160-height.png", "origin": [1, 1], "low": LOW, "high": HIGH},
        },
        "water": [{"level": WATER_LEVEL, "rects": water_rects(core, rim)}],
        "ownership": {"ownAll": True, "unown": [[1, SPINE_Y, 2, SPINE_Y]]},
        "entrance": {"tile": ENTRANCE[0], "facing": DIR_NAME[ENTRANCE[1]]},
        "paths": [{"from": list(a), "to": list(b)} for a, b in path_runs()],
        "peepSpawns": [{"tile": SPAWN[0], "facing": DIR_NAME[SPAWN[1]]}],
        "scenario": {
            "name": "Scale 160",
            "details": "A test park: a hundred and sixty tiles a side with hills, a river, a lake and twenty pens.",
            "category": "beginner",
            "objective": {"kind": "animalsBy", "year": 2, "target": animals},
        },
        "unloadSpecies": [],
        "objects": [],
        "sceneryGroups": [
            "rct2.scenery_group.scgpathx", "zoo.scenery_group.plants", "zoo.scenery_group.fences",
            "rct2.scenery_group.scgwater",
        ],
        "pens": pens,
        "shops": [{"object": obj, "tile": tile, "facing": DIR_NAME[facing]} for obj, tile, facing in SHOPS],
        "staff": {"zookeepers": 6, "vets": 2},
        "finances": {"cash": 500000.00, "loan": 0.00, "maxLoan": 0.00},
        "entranceFee": 3.80,
        "open": True,
    }


def main():
    default_out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "test", "tests", "testdata",
                               "zoo", "layouts")
    out_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else default_out)
    problems = validate_pens_and_paths()
    heights, core, rim = design_heights()
    problems += validate(heights)
    if problems:
        sys.exit("fixture design problems:\n  " + "\n  ".join(problems))
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "scale-160-height.png"), "wb") as f:
        f.write(png_bytes(heightmap_rows(heights)))
    with open(os.path.join(out_dir, "scale-160.json"), "w") as f:
        json.dump(layout_json(core, rim), f, indent=2)
        f.write("\n")
    print(f"wrote {out_dir}/scale-160.json and scale-160-height.png ({len(PENS)} pens)")


if __name__ == "__main__":
    main()
