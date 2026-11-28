#!/usr/bin/env python3
"""Writes replica v0, a first playable layout of the Bronx Zoo (docs/zoo/replica/REFERENCE.md).

    python3 -I tools/zoo-layout/make_replica.py [out_dir]     # default: data/zoo/replica

Writes bronx-v0.json, bronx-v0-height.png and bronx-v0.todo.md. Stdlib only and deterministic. Read the layout with
`openrct2-cli zoo buildpark data/zoo/replica/bronx-v0.json out.park`.
The frozen bronx-v0 now lives in test/tests/testdata/zoo/layouts/; M29 S8b moves this generator to bronx-v1.

Inputs. The elevation grid and the OSM building boxes are read from docs/zoo/replica/sources. Gates, water, main path
polylines and the pen boxes are transcribed from REFERENCE.md sections 3 to 6 into the tables below, with the zone
numbers of its section 4. Pens, buildings and kiosks sit on the 160x160 grid at 10 m a tile (north is up, no shift).

Terrain. Metres above sea level become land steps (1.5 m a step). Water is carved first: each body has a dry rim at its
level, a bed one step below it, and a valley wall that rises one step a tile. Pens follow the terrain (M25b, D-3714):
zoo fences stand on slopes, so a pen is no longer terraced. Only what needs level ground is flat: each pen's gate tile
(a gate has no sloped frame), its pool and the ring round it, and the tiles of its troughs, enrichment and ponds, plus
every reserved footprint, the entrance and the kiosks. Each path tile joins a height class with its neighbours: a tile
may only slope along its own straight run (D-3707), so corners, junctions and the tiles beside a pen's gate are flat.
What is left of the ground follows the elevation, held within one step a tile of every flat piece and never higher than
the flat piece next to it. A pen's foliage count is cut to the flat tiles that are free for it. Before it writes, the
script checks the result against the loader's own rules (a Python port of the terrain settling) and stops on any
mismatch.
"""
import heapq
import json
import math
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SOURCES = os.path.join(ROOT, "docs", "zoo", "replica", "sources")

SIZE = 160
STEP = 2
MIN_FLAT = 8  # no terrace below this: pools dig up to two steps under it
WALL_FLOOR = 2
GAP = 1  # Chebyshev distance 1 means touching; two flat pieces must be at least this far apart or share a height
ENTRANCE = (47, 18)  # Fordham Road Gate, facing south
STUB = [(47, 16), (47, 17)]

WEST, SOUTH, EAST, NORTH = 0, 1, 2, 3
DIR_NAME = {WEST: "west", SOUTH: "south", EAST: "east", NORTH: "north"}
DIR_STEP = {WEST: (-1, 0), SOUTH: (0, 1), EAST: (1, 0), NORTH: (0, -1)}
N4 = list(DIR_STEP.values())
N8 = [(dx, dy) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dx or dy]

STEEL, WOOD, STONE, GATE = "zoo.wall.fence_steel", "zoo.wall.fence_wood", "zoo.wall.fence_stone", "zoo.wall.fence_gate"
SAND = "rct2.terrain_surface.sand"


def A(species):
    return "zoo.animal." + species


def display_species(entry):
    """The (species id, count) pairs of a house display entry: (kind, id, count) or (kind, [(id, count), ...], 0)."""
    _, species, count = entry
    if species is None:
        return []
    return list(species) if isinstance(species, list) else [(species, count)]


# ---- tables transcribed from REFERENCE.md ------------------------------------------------------------------------------
# Water. level is in metres (REFERENCE section 5); shapes are ("line", points, half width) or ("oval", cx, cy, rx, ry).
WATER = [
    ("Bronx River above the twin dams", 10.1, [("line", [(50, 1), (51, 7), (54, 20), (58, 27), (63, 31), (66, 31)], 1.0),
                                               ("oval", 59, 25.5, 5.5, 4.0)]),
    ("Bronx River below the dams", 7.0, [("line", [(68, 31), (71, 34), (76, 45), (80, 59), (79, 83), (74, 99), (67, 128),
                                                   (63, 146)], 1.0)]),
    ("Cope Lake", 16.0, [("oval", 31.5, 21.5, 6.2, 2.0)]),
    ("Northern Ponds", 14.5, [("oval", 48.5, 54.5, 2.2, 2.0), ("oval", 47.5, 65.0, 2.2, 2.2), ("oval", 48.5, 72.0, 2.4, 4.4)]),
]
M_PER_STEP = 1.5
M_AT_HEIGHT_4 = 2.3

# Main visitor paths (REFERENCE section 6), as waypoints. The router joins them with straight runs around pens.
SPINES = [
    ("Fordham approach", [(47, 19), (47, 27)]),
    ("Fountain to Tiger spine", [(47, 34), (47, 45), (47, 61), (44, 66), (44, 78), (48, 81), (55, 89), (52, 100), (48, 126)]),
    ("Zoo Center Path", [(40, 36), (29, 62), (30, 83), (27, 95), (34, 101), (40, 99)]),
    ("West perimeter", [(8, 49), (16, 51), (23, 63), (12, 78), (4, 94)]),
    ("Astor links", [(32, 50), (36, 54), (44, 63)]),
    ("Africa loop", [(48, 126), (36, 122), (15, 122), (15, 104), (15, 95), (14, 87), (24, 73)]),
    ("Bear connector", [(60, 106), (40, 100), (40, 83)]),
    ("River gate approach", [(54, 43), (60, 41), (63, 36)]),
    ("Wild Asia road", [(55, 50), (68, 52), (70, 68), (70, 95), (68, 110)]),
    ("Asia Gate", [(48, 126), (49, 134)]),
]
FIXED_RUNS = [  # Fountain Circle ring
    ((42, 28), (47, 28)), ((47, 28), (47, 33)), ((42, 33), (47, 33)), ((42, 28), (42, 33)),
]

# OSM building boxes (sources/osm-exhibit-tiles.tsv) kept as flat, path-connected footprints with no building.
RESERVED = [
    # (osm name, id, zone, what it will be)
    ("Madagascar!", "madagascar", 5, "indoor house: lemurs (HAVE ring-tailed lemur), Nile crocodile, fosa, sifaka"),
    ("Monkey House", "monkey-house", 6, "indoor house, closed in the real zoo"),
    ("World of Birds", "world-of-birds", 10, "two-floor indoor bird house: cock-of-the-rock, Nicobar pigeon, aracari, bee-eater, maleo"),
    ("Aquatic Bird House", "aquatic-bird-house", 3, "indoor bird house: puffins, terns, ibis, spoonbills (penguins: no Magellanic object)"),
    ("Sea Bird Aviary", "sea-bird-aviary", 3, "walk-through aviary: kookaburra (HAVE), terns, ibis"),
    ("World of Reptiles", "world-of-reptiles", 15, "indoor terrarium hall: anaconda, cobra, iguana, turtle, hellbender, dart frogs (Cuban crocodile: no object)"),
    ("Mouse House", "mouse-house", 16, "indoor small-mammal house"),
    ("World of Darkness", "world-of-darkness", 21, "nocturnal house: aye-aye, bats, sand cat"),
    ("Jungle World", "jungleworld", 27, "indoor jungle house: gibbons, langurs, tapir, gharial"),
    ("Carter Giraffe Building", "giraffe-house", 25, "giraffe house (indoor winter quarters); the yard is the Z25 giraffe pen"),
    ("Congo Gorilla Forest", "gorilla-hall", 24, "indoor gorilla hall and trail; the outdoor yard is the Z24 gorilla pen"),
    ("Amazing Amphibians", "zoo-center", 9, "indoor house (ex Elephant House): Komodo dragon; the rhino yard is the Z9 pen"),
    ("Wildlife Health Center", "health-center", 32, "back of house: vet hospital"),
    ("Classrooms", "classrooms", 32, "back of house"),
    ("Administration South", "admin-south", 32, "back of house"),
    ("Administration West", "admin-west", 32, "back of house"),
    ("Administration East", "admin-east", 32, "back of house"),
    ("Budgie Landing", "budgie-landing", 18, "walk-through aviary: budgerigars"),
    ("Bug Carousel", "bug-carousel", 13, "ride: Bug Carousel (rides have no declarative form yet, D-3708)"),
]
# Footprints OSM does not map as buildings (REFERENCE section 4, guess boxes): id, zone, tile box, what it will be.
RESERVED_BOXES = [
    ("butterfly-garden", 17, (31, 86, 35, 88), "butterfly conservatory (seasonal)"),
    ("nature-trek", 26, (43, 119, 45, 122), "kids' play trail"),
    ("treetop", 30, (71, 55, 74, 57), "Treetop Adventure ropes course"),
    ("monorail-station", 28, (71, 65, 73, 66), "Wild Asia Monorail station (the route is not published)"),
]
# Pens. rects[0] holds the gate; troughs, enrichment, foliage, ponds follow the loader's PenSpec. species None = fenced, empty.
# id, zone, rects, species, count, barrier, surface, habitat (t, e, f, p), pool rect or None, note
PENS = [
    ("rhino-yard", 9, [(29, 61, 36, 66)], A("white_rhino"), 2, STEEL, None, (1, 1, 8, 0), None, ""),
    ("tortoise-yard", 9, [(37, 55, 41, 59)], A("giant_tortoise"), 2, STEEL, None, (1, 1, 3, 0), None, "Aldabra tortoise"),
    ("otter-pool", 8, [(15, 49, 21, 55)], A("otter"), 4, WOOD, None, (1, 1, 4, 0), (17, 51, 19, 53), "Asian small-clawed otter"),
    ("farmyard", 8, [(15, 58, 21, 64)], None, 0, WOOD, None, (1, 0, 6, 0), None, "goats, sheep, donkey, zebu (petting zoo)"),
    ("anteater-yard", 8, [(23, 49, 26, 53)], None, 0, WOOD, None, (1, 0, 2, 0), None, "prairie dog, giant anteater, fennec fox"),
    ("sloth-monkey-yard", 8, [(23, 57, 26, 62)], None, 0, WOOD, None, (1, 0, 3, 0), None, "sloth, squirrel monkey, coatimundi"),
    ("birds-of-prey", 7, [(23, 37, 27, 40)], None, 0, STEEL, None, (1, 0, 0, 0), None, "bald eagle, snowy owl, condor (aviary)"),
    ("sea-lion-pool", 4, [(36, 39, 41, 43)], None, 0, STEEL, None, (0, 0, 0, 0), (37, 40, 40, 42), "California sea lion"),
    ("flamingo-pond", 14, [(16, 80, 21, 87)], A("flamingo"), 6, WOOD, SAND, (1, 0, 4, 3), None, "American and Chilean flamingo"),
    ("tiger-mountain", 11, [(55, 61, 63, 71)], A("tiger"), 2, STEEL, None, (1, 1, 18, 2), None, "Amur tiger (HAVE†)"),
    ("pere-davids-deer", 11, [(55, 54, 63, 58)], None, 0, STEEL, None, (1, 0, 8, 0), None, "Pere David's deer"),
    ("pheasant-cranes", 12, [(39, 70, 42, 76)], None, 0, WOOD, None, (1, 0, 3, 0), None, "white-naped and grey crowned cranes, pheasants"),
    ("big-bears", 22, [(43, 84, 47, 90)], None, 0, STEEL, None, (1, 1, 0, 0), None, "brown bear"),
    ("dholes", 22, [(48, 80, 49, 83)], None, 0, STEEL, None, (0, 0, 0, 0), None, "dhole"),
    ("snow-leopard", 23, [(52, 82, 57, 87)], None, 0, STEEL, None, (1, 1, 6, 0), None, "snow leopard"),
    ("red-panda", 23, [(52, 89, 57, 93)], A("red_panda"), 2, STEEL, None, (1, 2, 12, 0), None, "red panda"),
    ("gelada-reserve", 19, [(33, 90, 39, 97)], None, 0, STEEL, None, (1, 1, 6, 0), None, "gelada, Nubian ibex, rock hyrax"),
    ("gorilla-yard", 24, [(5, 84, 12, 92)], A("gorilla"), 4, STEEL, None, (1, 1, 44, 0), None, "western lowland gorilla"),
    ("mandrill-yard", 24, [(5, 107, 12, 112)], None, 0, STEEL, None, (1, 1, 10, 0), None, "mandrill"),
    ("okapi-yard", 24, [(17, 96, 21, 101)], None, 0, STEEL, None, (1, 0, 6, 0), None, "okapi"),
    ("river-hog-yard", 24, [(17, 106, 19, 111)], None, 0, STEEL, None, (1, 0, 4, 0), None, "red river hog"),
    ("wild-dogs", 25, [(22, 98, 28, 103)], None, 0, STEEL, None, (1, 1, 4, 0), None, "African painted dog"),
    ("hyena", 25, [(30, 102, 38, 108)], None, 0, STEEL, None, (1, 1, 4, 0), None, "spotted hyena"),
    ("lions", 25, [(43, 103, 49, 109)], A("lion"), 3, STEEL, None, (1, 1, 10, 0), None, "African lion"),
    ("nyala", 25, [(44, 111, 50, 116)], None, 0, STEEL, None, (1, 0, 6, 0), None, "nyala, ostrich"),
    ("giraffe-yard", 25, [(21, 112, 30, 119)], A("giraffe"), 3, STEEL, None, (1, 1, 10, 0), None, "reticulated giraffe"),
    ("zebra-yard", 25, [(33, 112, 42, 120)], A("zebra"), 4, STEEL, None, (1, 1, 10, 0), None, "Grevy's zebra (HAVE†)"),
    ("wild-asia-elephants", 28, [(60, 76, 67, 87)], A("elephant"), 2, STEEL, None, (1, 1, 14, 0), None,
     "Asian elephant: optional, one left in the real zoo"),
    ("wild-asia-rhino", 28, [(60, 89, 67, 98)], None, 0, STEEL, None, (1, 0, 8, 0), None, "one-horned rhino"),
    ("wild-asia-horse-gaur", 28, [(58, 101, 66, 108)], None, 0, STEEL, None, (1, 0, 8, 0), None, "Przewalski's horse, gaur"),
    ("bison-range", 29, [(65, 40, 68, 49)], None, 0, STEEL, None, (1, 0, 8, 0), None, "American bison"),
]
# Exhibit houses (M26): reserved footprint id -> (house object, ride name, displays). A display is (kind, species or None,
# count). A house is a 3x3 ride on the footprint's flat ground with its two doors on the side that is cheapest to reach by
# path. Species marked HAVE† in the reserved list above are stand-ins; a display with no species stays an empty case. The
# ride name is the zone's name in ROSTER (M28, D-3763); the layout sets it through the game's rename action.
HOUSES = {
    # M28 (D-3761): Madagascar!, JungleWorld, the Mouse House and World of Darkness hold their real display-only species.
    # The ring-tailed lemur and the Nile crocodile are real Madagascar animals (ROSTER rows 5 and 9), so they stay; the two
    # lemurs share a case (a display may hold several species). JungleWorld's crocodile stand-in is gone.
    "madagascar": ("zoo.ride.house_jungle", "Madagascar!", [
        ("habitat_case", [(A("ring_tailed_lemur"), 3), (A("red_ruffed_lemur"), 2)], 0), ("habitat_case", A("coquerels_sifaka"), 2),
        ("terrarium", A("fosa"), 1), ("terrarium", A("radiated_tortoise"), 2),
        ("terrarium", A("panther_chameleon"), 1), ("terrarium", A("nile_crocodile"), 1)]),
    # M27 (D-3750): the reptile and bird houses hold their real display-only species; their stand-ins are gone.
    "world-of-birds": ("zoo.ride.house_bird", "World of Birds", [
        ("aviary_room", A("andean_cock_of_the_rock"), 3), ("aviary_room", A("nicobar_pigeon"), 2),
        ("aviary_room", A("lettered_aracari"), 2), ("aviary_room", A("white_throated_bee_eater"), 4),
        ("aviary_room", A("maleo"), 2)]),
    "aquatic-bird-house": ("zoo.ride.house_bird", "Aquatic Bird House", [
        ("habitat_case", A("tufted_puffin"), 6), ("habitat_case", A("inca_tern"), 4),
        ("aviary_room", A("scarlet_ibis"), 3), ("aviary_room", A("roseate_spoonbill"), 2)]),
    "world-of-reptiles": ("zoo.ride.house_reptile", "World of Reptiles", [
        ("terrarium", A("green_anaconda"), 1), ("terrarium", A("king_cobra"), 1),
        ("terrarium", A("poison_dart_frog"), 6), ("terrarium", A("fly_river_turtle"), 2),
        ("habitat_case", A("eastern_hellbender"), 2), ("habitat_case", A("blue_iguana"), 2)]),
    "zoo-center": ("zoo.ride.house_reptile", "Amazing Amphibians", [("terrarium", A("komodo_dragon"), 2)]),
    "gorilla-hall": ("zoo.ride.house_jungle", "Congo Gorilla Forest", [("habitat_case", A("gorilla"), 1)]),
    "jungleworld": ("zoo.ride.house_jungle", "JungleWorld", [
        ("terrarium", A("white_cheeked_gibbon"), 2), ("terrarium", A("ebony_langur"), 2),
        ("terrarium", A("malayan_tapir"), 1), ("terrarium", A("indian_gharial"), 1),
        ("terrarium", A("matschies_tree_kangaroo"), 1), ("aviary_room", A("rodrigues_fruit_bat"), 6)]),
    "mouse-house": ("zoo.ride.house_small_mammal", "Mouse House", [
        ("habitat_case", A("chinchilla"), 4), ("habitat_case", A("giant_elephant_shrew"), 2),
        ("nocturnal_case", A("giant_cloud_rat"), 2), ("nocturnal_case", A("naked_mole_rat"), 8)]),
    "world-of-darkness": ("zoo.ride.house_nocturnal", "World of Darkness", [
        ("nocturnal_case", A("aye_aye"), 1), ("nocturnal_case", A("slow_loris"), 1),
        ("nocturnal_case", A("common_vampire_bat"), 6), ("nocturnal_case", A("egyptian_fruit_bat"), 6),
        ("nocturnal_case", A("sand_cat"), 1), ("nocturnal_case", A("two_toed_sloth"), 1)]),
}
# Pens whose guest side is a moat instead of a fence (M26): pen id -> moat kind. The moat is one tile wide, outside the pen.
MOATS = {"tiger-mountain": "dry", "lions": "dry", "giraffe-yard": "water", "zebra-yard": "water"}
MOAT_DEPTH = 2  # land steps below the surrounding ground (dry) or below the water surface (water)
# The Sea Bird Aviary is a walk-through net pen: reserved footprint id, species, count, foliage.
AVIARY = ("sea-bird-aviary", A("kookaburra"), 3, 4)
NET, NET_DOOR = "zoo.wall.net", "zoo.wall.net_door"
STAND_INS = {A("scarlet_macaw"), A("humboldt_penguin"), A("giant_tortoise")}  # HAVE† in the reserved notes
# Kiosks: (object, zone, wanted tile). Each goes to the nearest free tile beside the path network.
SHOPS = [
    ("zoo.ride.info_kiosk", 1, (49, 21)),
    ("zoo.ride.food_stall", 1, (41, 31)),
    ("zoo.ride.toilets", 1, (49, 31)),
    ("zoo.ride.gift_shop", 13, (24, 71)),
    ("zoo.ride.food_stall", 13, (20, 76)),
    ("zoo.ride.drink_stall", 13, (22, 77)),
    ("zoo.ride.toilets", 9, (30, 68)),
    ("zoo.ride.first_aid", 8, (24, 65)),
    ("zoo.ride.food_stall", 11, (46, 62)),
    ("zoo.ride.gift_shop", 1, (42, 64)),
    ("zoo.ride.drink_stall", 12, (46, 77)),
    ("zoo.ride.food_stall", 20, (37, 100)),
    ("zoo.ride.drink_stall", 20, (39, 100)),
    ("zoo.ride.toilets", 19, (41, 93)),
    ("zoo.ride.drink_stall", 25, (48, 121)),
    ("zoo.ride.gift_shop", 27, (50, 133)),
    ("zoo.ride.food_stall", 27, (47, 134)),
]
STAFF = {"zookeepers": 10, "vets": 2}


# ---- geometry ---------------------------------------------------------------------------------------------------------
def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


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


def in_bounds(t, margin=1):
    return margin <= t[0] <= SIZE - 1 - margin and margin <= t[1] <= SIZE - 1 - margin


def cheb(a, b):
    return max(abs(a[0] - b[0]), abs(a[1] - b[1]))


def add(t, d):
    return (t[0] + d[0], t[1] + d[1])


def ring(tiles, radius=1):
    """Tiles within Chebyshev `radius` of `tiles`, the tiles themselves excluded."""
    out = set()
    for t in tiles:
        for dy in range(-radius, radius + 1):
            for dx in range(-radius, radius + 1):
                out.add((t[0] + dx, t[1] + dy))
    return out - set(tiles)


def seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    t = 0.0 if dx == dy == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def shape_distance(shape, x, y):
    """Distance from a tile centre to the shape's edge: negative inside. Tile (x, y) has its centre at (x+.5, y+.5)."""
    px, py = x + 0.5, y + 0.5
    if shape[0] == "line":
        pts, half = shape[1], shape[2]
        return min(seg_dist(px, py, a[0] + .5, a[1] + .5, b[0] + .5, b[1] + .5) for a, b in zip(pts, pts[1:])) - half
    _, cx, cy, rx, ry = shape
    ux, uy = px - (cx + .5), py - (cy + .5)
    f = (ux / rx) ** 2 + (uy / ry) ** 2 - 1.0
    g = 2.0 * math.hypot(ux / (rx * rx), uy / (ry * ry))
    return f / g if g > 1e-9 else -min(rx, ry)


def height_of(metres):
    return 4 + STEP * round((metres - M_AT_HEIGHT_4) / M_PER_STEP)


# ---- terrain from the elevation grid ----------------------------------------------------------------------------------
def load_elevation():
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


def carve_water():
    """Returns (target heights, fixed tiles {tile: height}, wet {tile}, bodies {name: core tiles}, levels {tile: level})."""
    sample = load_elevation()
    target = {}
    fixed, wet, bodies, level_near = {}, set(), {}, {}
    bodies_h = [(name, height_of(m), shapes) for name, m, shapes in WATER]
    for y in range(1, SIZE - 1):
        for x in range(1, SIZE - 1):
            t = height_of(sample(x + 0.5, y + 0.5)) & ~1
            best = None
            for name, level, shapes in bodies_h:
                d = min(shape_distance(s, x, y) for s in shapes)
                if best is None or d < best[0]:
                    best = (d, name, level)
            d, name, level = best
            if d <= 0.6:
                fixed[(x, y)] = level - STEP
                bodies.setdefault(name, []).append((x, y))
            elif d <= 1.6:
                fixed[(x, y)] = level
            elif d <= 12:
                t = max(level, min(t, level + STEP * int(d - 0.6)))
            if d <= 2.6:
                wet.add((x, y))
            if d <= 5.0:
                level_near[(x, y)] = level
            target[(x, y)] = max(t, WALL_FLOOR)
    return target, fixed, wet, bodies, level_near, {n: l for n, l, _ in bodies_h}


# ---- the pieces --------------------------------------------------------------------------------------------------------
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


def door_geometry(nw, facing):
    """The two door tiles of a house (3x3 from `nw`, front towards `facing`) and the path tile in front of each. The same
    arithmetic as the loader's LayoutExhibits DoorsOf."""
    out, along = DIR_STEP[facing], DIR_STEP[(facing + 1) % 4]
    front_centre = (nw[0] + 1 + 2 * out[0], nw[1] + 1 + 2 * out[1])
    entrance = add(front_centre, along)
    exit_ = (front_centre[0] - along[0], front_centre[1] - along[1])
    return [entrance, exit_], [add(entrance, out), add(exit_, out)]


class Park:
    def __init__(self):
        self.target, self.fixed, self.wet, self.bodies, self.level_near, self.levels = carve_water()
        self.reserved = [{"id": i, "zone": z, "rect": r, "what": w, "tiles": rect_tiles(r)} for i, z, r, w in reserved_footprints()]
        self.pens = [{"id": p[0], "zone": p[1], "rects": p[2], "species": p[3], "count": p[4], "barrier": p[5], "surface": p[6],
                      "habitat": p[7], "pool": p[8], "note": p[9], "tiles": sorted({t for r in p[2] for t in rect_tiles(r)})}
                     for p in PENS]
        ex, ey = ENTRANCE
        self.entrance_tiles = [(ex - 1, ey), (ex, ey), (ex + 1, ey)]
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
        for piece in self.reserved:
            for t in piece["tiles"]:
                self.flat_of[t] = piece["id"]
        for piece in self.pens + self.reserved:
            for t in piece["tiles"]:
                if t in self.fixed or (t in self.wet and "rects" in piece):
                    problems.append(f"{piece['id']} touches the water margin at {t}")
                    break
        if problems:
            sys.exit("\n".join(problems))
        self.paths = set()
        self.failures = []
        self.spur_tile = {}
        self.gates = {}
        self.shops = []
        self.houses = []  # {"piece", "nw", "facing", "doors", "fronts"}
        self.moats = []  # {"pen", "kind", "rect", "key"}
        self.aviary = None  # {"piece", "rect", "line"}
        self.unplaced = {}  # reserved id -> why it stayed a plain footprint

    # -- routing --
    def buffer(self):
        return ring(list(self.anchor_of), GAP)

    def is_free(self, t, blocked):
        return in_bounds(t, 2) and t not in blocked and t not in self.wet and t not in self.fixed and t not in self.anchor_of

    def snap(self, t, blocked):
        for r in range(0, 9):
            best = None
            for dy in range(-r, r + 1):
                for dx in range(-r, r + 1):
                    c = (t[0] + dx, t[1] + dy)
                    if max(abs(dx), abs(dy)) == r and self.is_free(c, blocked):
                        d = dx * dx + dy * dy
                        if best is None or (d, c) < best:
                            best = (d, c)
            if best:
                return best[1]
        sys.exit(f"nothing free near {t}")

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

    def route(self, a, b, blocked, label):
        path = self.astar([a], lambda t: t == b, lambda t: abs(t[0] - b[0]) + abs(t[1] - b[1]), blocked)
        if path is None:
            self.failures.append(f"no route for {label}: {a} -> {b}")
            return
        self.paths.update(path)

    def distance_to_network(self):
        field = {t: 0 for t in self.paths}
        todo = list(self.paths)
        while todo:
            nxt = []
            for t in todo:
                for s in N4:
                    n = add(t, s)
                    if n not in field and in_bounds(n, 1):
                        field[n] = field[t] + 1
                        nxt.append(n)
            todo = nxt
        return field

    def lay_paths(self):
        blocked = self.buffer()
        self.paths.update(STUB)
        self.paths.add((ENTRANCE[0], ENTRANCE[1] + 1))  # the tile in front of the entrance
        for a, b in FIXED_RUNS:
            sx, sy = (b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1])
            n = max(abs(b[0] - a[0]), abs(b[1] - a[1]))
            self.paths.update((a[0] + sx * i, a[1] + sy * i) for i in range(n + 1))
        for name, pts in SPINES:
            snapped = [self.snap(p, blocked) if p not in self.paths else p for p in pts]
            if self.paths and snapped[0] not in self.paths:
                field = self.distance_to_network()
                path = self.astar([snapped[0]], lambda t: t in self.paths, lambda t: field.get(t, 0), blocked)
                if path is None:
                    self.failures.append(f"{name}: no way to join the network from {snapped[0]}")
                else:
                    self.paths.update(path)
            elif not self.paths:
                self.paths.add(snapped[0])
            for a, b in zip(snapped, snapped[1:]):
                self.route(a, b, blocked, name)
        self.place_aviary()
        self.place_houses()
        self.place_moats()
        blocked = self.buffer()
        for piece in self.pens + self.reserved:
            if piece["id"] in self.house_ids or piece["id"] == AVIARY[0]:
                continue
            self.add_spur(piece, blocked)

    @property
    def house_ids(self):
        return {h["piece"]["id"] for h in self.houses}

    def piece(self, ident):
        return next(p for p in self.pens + self.reserved if p["id"] == ident)

    def free_tile(self, t, owner=None):
        """Free ground for a new piece: inside the map margin, dry, not fixed and unclaimed (or claimed by `owner`)."""
        return (in_bounds(t, 2) and t not in self.wet and t not in self.fixed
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
                        if any(not (self.free_tile(t) or t in self.paths) for t in fronts):
                            continue
                        candidates.append((min(field.get(t, 99) for t in fronts), (nx, ny), facing, doors, fronts))
            candidates.sort(key=lambda c: (c[0], c[1], c[2]))
            best = None
            for _, nw, facing, doors, fronts in candidates[:8]:
                trial = blocked | ring(doors, 1)
                paths = [self.route_out([f], trial) for f in fronts]
                if any(p is None for p in paths):
                    continue
                cost = sum(len(p) for p in paths)
                if best is None or cost < best[0]:
                    best = (cost, nw, facing, doors, fronts, paths)
            if best is None:
                self.unplaced[ident] = "no door side could be joined to the path network"
                continue
            _, nw, facing, doors, fronts, paths = best
            for p in paths:
                self.paths.update(p)
            self.paths.update(fronts)
            for t in doors:
                self.anchor_of[t] = ident
                self.flat_of[t] = ident
                piece["tiles"].append(t)
            self.houses.append({"piece": piece, "nw": nw, "facing": facing, "doors": doors, "fronts": fronts})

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
                if any(t in self.fixed or (t in self.anchor_of and self.anchor_of[t] != pid) for t in around - {view}):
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

    def add_spur(self, piece, blocked):
        """A one-tile spur beside the piece (its gate or door), joined to the network by a route."""
        own = set(piece["tiles"])
        first = set(rect_tiles(piece["rects"][0] if "rects" in piece else piece["rect"]))
        others = {t for t, k in self.anchor_of.items() if k != piece["id"]}
        candidates = []
        for inside in sorted(first):
            for direction, step in DIR_STEP.items():
                s = add(inside, step)
                if s in own or not in_bounds(s, 2) or s in self.wet or s in self.fixed or s in others:
                    continue
                if any(cheb(s, o) <= GAP for o in ring([s], GAP) & others) or (ring([s], GAP) & others):
                    continue
                candidates.append((s, inside, direction))
        field = self.distance_to_network()
        candidates.sort(key=lambda c: (field.get(c[0], 99), c[0]))
        best = None
        for s, inside, direction in candidates[:40]:
            if s in self.paths:
                best = (0, [s], s, inside, direction)
                break
            path = self.astar([s], lambda t: t in self.paths, lambda t: field.get(t, 0),
                              blocked - {s} | set())
            if path is not None:
                cost = len(path)
                if best is None or cost < best[0]:
                    best = (cost, path, s, inside, direction)
        if best is None:
            self.failures.append(f"no spur for {piece['id']}")
            return
        _, path, s, inside, direction = best
        self.paths.update(path)
        self.spur_tile[piece["id"]] = s
        self.gates[piece["id"]] = (inside, direction)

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

    # -- heights --
    def fit_foliage(self, slopes):
        """Cuts each pen's foliage to what the loader can place: small scenery needs flat ground (D-3713), and keeps off
        the pool, the fixtures and the gate tile. Pens that stay level keep their count."""
        self.foliage_cut = []
        for pen in self.pens:
            troughs, enrichment, foliage, ponds = pen["habitat"]
            taken = set(fixture_tiles(pen["rects"][0], pen["habitat"])) | {self.gates[pen["id"]][0]}
            if pen["pool"]:
                taken |= set(rect_tiles(pen["pool"]))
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
        find, keys, ramps = self.height_classes()
        members = {}
        for t, k in keys.items():
            members.setdefault(find(k), []).append(t)
        height, floor = {}, {}
        for root, tiles in members.items():
            mean = sum(self.target[t] for t in tiles) / len(tiles)
            floor[root] = max([MIN_FLAT] + [self.level_near.get(t, 0) + STEP for t in tiles if t in self.level_near])
            height[root] = max(floor[root], int(round(mean / STEP)) * STEP)
        # A path may only slope along its run: lower the higher class of a ramp edge to within one step.
        changed = True
        while changed:
            changed = False
            for a, b in ramps:
                ra, rb = find(keys[a]), find(keys[b])
                if ra == rb:
                    continue
                ha, hb = height[ra], height[rb]
                if abs(ha - hb) > STEP:
                    low = min(ha, hb) + STEP
                    hi_root = ra if ha > hb else rb
                    new = max(low, floor[hi_root])
                    if new < height[hi_root]:
                        height[hi_root] = new
                        changed = True
            for t in self.paths:  # a valley along a run would be raised by the settling: level the ridge to it
                nb = [add(t, s) for s in N4 if add(t, s) in self.paths]
                if len(nb) != 2 or (nb[0][0] - t[0]) != -(nb[1][0] - t[0]) or (nb[0][1] - t[1]) != -(nb[1][1] - t[1]):
                    continue
                r, r0, r1 = find(keys[t]), find(keys[nb[0]]), find(keys[nb[1]])
                if r not in (r0, r1) and height[r] < height[r0] and height[r] < height[r1]:
                    for other in (r0, r1):
                        new = max(height[r], floor[other])
                        if new < height[other]:
                            height[other] = new
                            changed = True
        flat = {t: height[find(keys[t])] for t in keys}
        return flat, find, keys

    def terrain(self):
        flat, self.find, self.keys = self.solve_heights()
        self.flat = flat
        fixed = dict(self.fixed)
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
        changed = True
        while changed:
            changed = False
            for t in sorted(heights):
                if t in fixed:
                    continue
                low = min(heights[add(t, o)] for o in N8 if add(t, o) in heights) + STEP
                if heights[t] > low:
                    heights[t] = low
                    changed = True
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


# ---- checks (a Python port of the loader's terrain settling) -----------------------------------------------------------
CORNERS = (("N", 1, 1), ("E", 1, 0), ("S", 0, 0), ("W", 0, 1))


def settle(heights):
    grid = [[heights.get((x, y), 0) for x in range(SIZE)] for y in range(SIZE)]
    for y in range(SIZE):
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


def diagonal_steep(grid, x, y, raised):
    if len(raised) != 3:
        return False
    down = ({"N", "E", "S", "W"} - raised).pop()
    cx, cy = {n: (cx, cy) for n, cx, cy in CORNERS}[down]
    dx, dy = (-1 if cx else 1), (-1 if cy else 1)
    return grid[y + dy][x + dx] - grid[y][x] >= 2 * STEP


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


def check(park, heights):
    grid, slopes = settle(heights)
    problems = []
    for a, b in park.runs:
        tiles = [(x, y) for y in range(a[1], b[1] + 1) for x in range(a[0], b[0] + 1)]
        along_x = a[1] == b[1]
        for (x, y) in tiles:
            kind = classify_path(slopes[(x, y)])
            if diagonal_steep(grid, x, y, slopes[(x, y)]):
                kind = "bad"
            if kind in ("flat", "corner-down"):
                continue
            if kind == "bad" or (len(tiles) > 1 and along_x != (kind == "alongX")):
                problems.append(f"path run {a}->{b} is on {kind} ground at {(x, y)}")
                break
    for t, key in park.flat_of.items():
        if slopes[t]:
            problems.append(f"{key} is not flat at {t}")
    # A fence may cross a slope (M25b) but only the one-step slope the sprites cover, and a gate stands on a flat edge.
    edge_corners = {WEST: ("S", "W"), EAST: ("E", "N"), SOUTH: ("N", "W"), NORTH: ("E", "S")}
    for pen in park.pens:
        inside = set(pen["tiles"])
        gate_tile, gate_edge = park.gates[pen["id"]]
        for (x, y) in pen["tiles"]:
            for edge, (dx, dy) in DIR_STEP.items():
                if (x + dx, y + dy) in inside:
                    continue
                if edge_rise(grid, slopes, (x, y), edge) > STEP:
                    problems.append(f"{pen['id']}: fence at {(x, y)} edge {DIR_NAME[edge]} climbs more than one step")
                if (x, y) == gate_tile and edge == gate_edge and edge_rise(grid, slopes, (x, y), edge) != 0:
                    problems.append(f"{pen['id']}: the gate edge at {(x, y)} is sloped")
    return grid, slopes, problems[:60]


def corner_heights(grid, slopes, tile):
    """Heights of a settled tile's four corners (N, E, S, W): its base plus a step for each raised corner (steep
    diagonals raise the opposite corner two steps, as the loader's slopes do)."""
    x, y = tile
    own = grid[y][x]
    heights = {}
    for name, _cx, _cy in CORNERS:
        heights[name] = own + (STEP if name in slopes[tile] else 0)
    if len(slopes[tile]) == 3:
        down = ({"N", "E", "S", "W"} - slopes[tile]).pop()
        opposite = {"N": "S", "S": "N", "E": "W", "W": "E"}[down]
        if diagonal_steep(grid, x, y, slopes[tile]):
            heights[opposite] += STEP
    return heights


def edge_rise(grid, slopes, tile, edge):
    """How much higher one end of a tile's edge is than the other (0 = a flat edge)."""
    a, b = {WEST: ("S", "W"), EAST: ("E", "N"), SOUTH: ("N", "W"), NORTH: ("E", "S")}[edge]
    h = corner_heights(grid, slopes, tile)
    return abs(h[a] - h[b])


# ---- writing ----------------------------------------------------------------------------------------------------------
def greyscale_for(height, low, high):
    k = height - low
    value = -(-k * 255 // (high - low))
    assert 0 <= value <= 255 and low + (value * (high - low)) // 255 == height, (height, low, high)
    return value


def png_bytes(rows):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def water_rects(tiles):
    rows = {}
    for (x, y) in tiles:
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


def layout_json(park, heights, low, high):
    water = []
    for name, level_m, _ in WATER:
        tiles = park.bodies.get(name, [])
        if tiles:
            water.append({"level": park.levels[name], "rects": water_rects(tiles)})
    pens = []
    for pen in park.pens:
        inside, direction = park.gates[pen["id"]]
        entry = {
            "rects": [list(r) for r in pen["rects"]],
            "barrier": pen["barrier"],
            "gate": {"tile": list(inside), "edge": DIR_NAME[direction], "object": GATE},
            "habitat": dict(zip(("troughs", "enrichment", "foliage", "ponds"), pen["habitat"])),
            "animals": [{"species": pen["species"], "count": pen["count"]}] if pen["species"] else [],
        }
        if pen["surface"]:
            entry["surface"] = pen["surface"]
        if pen["pool"]:
            glass = {WEST: EAST, EAST: WEST, SOUTH: NORTH, NORTH: SOUTH}[direction]
            entry["pool"] = {"rects": [list(pen["pool"])], "depth": 2, "glass": DIR_NAME[glass]}
        pens.append(entry)
    if park.aviary:
        pens.append({
            "rects": [list(park.aviary["rect"])],
            "barrier": NET,
            "door": {"object": NET_DOOR},
            "habitat": {"foliage": park.aviary["foliage"]},
            "animals": [{"species": AVIARY[1], "count": AVIARY[2]}],
        })
    houses, moats = [], []
    for h in park.houses:
        spec = HOUSES[h["piece"]["id"]]
        displays = []
        for entry in spec[2]:
            display = {"kind": entry[0]}
            if display_species(entry):
                display["species"] = [{"id": sid, "count": count} for sid, count in display_species(entry)]
            displays.append(display)
        houses.append({"object": spec[0], "name": spec[1], "tile": list(h["nw"]), "facing": DIR_NAME[h["facing"]],
                       "displays": displays})
    for m in park.moats:
        entry = {"kind": m["kind"], "rects": [list(m["rect"])], "depth": MOAT_DEPTH}
        if m["kind"] == "water":
            entry["level"] = heights[m["tile"]]
        moats.append(entry)
    stock = [(AVIARY[1], AVIARY[2])] if park.aviary else []
    stock += [(p["species"], p["count"]) for p in park.pens if p["species"]]
    shown = [pair for h in park.houses for entry in HOUSES[h["piece"]["id"]][2] for pair in display_species(entry)]
    # Animals in a house display are not animals for the goal (D-3416, D-3750): only the pens' count towards "animalsBy".
    animals = sum(c for _, c in stock)
    species = len({sid for sid, _ in stock + shown})
    return {
        "schemaVersion": 1,
        "seed": [1592590337, 1592590338],
        "map": {"width": SIZE, "height": SIZE},
        "terrain": {"baseHeight": 14, "heightmap": {"png": "bronx-v0-height.png", "origin": [1, 1], "low": low, "high": high}},
        "water": water,
        "ownership": {"ownAll": True, "unown": [[STUB[0][0], STUB[0][1], STUB[1][0], STUB[1][1]]]},
        "entrance": {"tile": list(ENTRANCE), "facing": "south"},
        "paths": [{"from": list(a), "to": list(b)} for a, b in park.runs],
        "peepSpawns": [{"tile": list(STUB[0]), "facing": "north"}],
        "scenario": {
            "name": "Bronx Zoo, replica v0",
            "details": (f"A first playable layout of the Bronx Zoo: {len(pens)} pens and {len(houses)} exhibit houses on the real ground, "
                        f"{species} species housed and the empty pens waiting for their animals. House {animals + 20} animals by the end of year 3."),
            "category": "challenging",
            "objective": {"kind": "animalsBy", "year": 3, "target": animals + 20},
        },
        "unloadSpecies": [],
        "objects": [],
        "sceneryGroups": ["rct2.scenery_group.scgpathx", "zoo.scenery_group.plants", "zoo.scenery_group.fences",
                          "rct2.scenery_group.scgwater"],
        "pens": pens,
        "houses": houses,
        "moats": moats,
        "shops": [{"object": s["object"], "tile": list(s["tile"]), "facing": DIR_NAME[s["facing"]]} for s in park.shops],
        "staff": STAFF,
        "finances": {"cash": 600000.00, "loan": 0.00, "maxLoan": 0.00},
        "entranceFee": 6.00,
        "open": True,
    }


def todo_text(park):
    lines = ["# Replica v0: what is not built yet", "",
             "Written by `tools/zoo-layout/make_replica.py`. Zone numbers are REFERENCE.md section 4.", "",
             "## Fenced and empty (every species missing, or its exhibit type not built)", ""]
    for pen in park.pens:
        if not pen["species"]:
            lines.append(f"- Z{pen['zone']} `{pen['id']}`: {pen['note']}")
    placed = park.house_ids | ({AVIARY[0]} if park.aviary else set())
    lines += ["", "## Exhibit houses placed (M26: a 3x3 house on the flat footprint, its doors on the cheapest side to reach)", ""]
    for h in park.houses:
        piece = h["piece"]
        shown = []
        for entry in HOUSES[piece["id"]][2]:
            pairs = display_species(entry)
            if not pairs:
                shown.append(f"{entry[0]} (empty)")
            else:
                shown.append(f"{entry[0]}: " + " + ".join(
                    f"{count} {sid.split('.')[-1]}" + ("†" if sid in STAND_INS else "") for sid, count in pairs))
        lines.append(f"- Z{piece['zone']} `{piece['id']}` at {h['nw']} facing {DIR_NAME[h['facing']]}, "
                     f"{HOUSES[piece['id']][0].split('.')[-1]}, named \"{HOUSES[piece['id']][1]}\": {'; '.join(shown)}")
    if park.aviary:
        lines.append(f"- Z3 `{AVIARY[0]}`: walk-through net pen, {AVIARY[2]} {AVIARY[1].split('.')[-1]}, a path through its centre")
    lines += ["", "Footprints larger than the 3x3 house stay flat and bare: the layout has no scenery-only element yet.", ""]
    lines += ["## Moats (M26)", ""]
    for m in park.moats:
        lines.append(f"- `{m['pen']}`: {m['kind']} moat on its guest side, with a path along it")
    left = {k: v for k, v in park.unplaced.items()}
    if left:
        lines += ["", "## Placed as plain footprints (no room)", ""] + [f"- `{k}`: {v}" for k, v in sorted(left.items())]
    lines += ["", "## Reserved, flat and path-connected, with no building", ""]
    for piece in park.reserved:
        if piece["id"] not in placed:
            lines.append(f"- Z{piece['zone']} `{piece['id']}` {piece['rect']}: {piece['what']}")
    cut = getattr(park, "foliage_cut", [])
    if cut:
        lines += ["", "## Pens on slopes: foliage cut to the flat ground free for it (small scenery needs flat tiles)", ""]
        lines += [f"- `{pid}`: {want} planned, {room} placed" for pid, want, room in cut]
    lines += ["", "## Species still missing from the houses", "",
              "- Z3 Aquatic Bird House: the Magellanic penguin (no object; the Humboldt penguin† is not in this house)",
              "- Z10 World of Birds: the parrots (no object; the macaw† is not in this house)",
              "- Z15 World of Reptiles: the Cuban crocodile (no object; the Nile crocodile† is not in this house)",
              "- Z9 Amazing Amphibians: the Aldabra tortoise (giant_tortoise† is not in this house)",
              "- Z24 Congo Gorilla Forest: the hall holds one gorilla; the outdoor yard holds the rest",
              "- Z21 World of Darkness: the naked mole-rat is in the Mouse House (six displays a house); the nocturnal case would take it too", ""]
    lines += ["", "## Not modelled", "",
              "- Z6 Monkey House, Z25 Carter Giraffe Building: houses kept as footprints (closed or indoor winter quarters only).",
              "- Z11 Tiger Valley Pavilion (50, 59): no room between the Northern Ponds and the Tiger Mountain pen.",
              "- Z31 Mitsubishi Riverwalk: it runs on the far bank of the Bronx River, outside the fence.",
              "- Bridges: the river has no crossing, so the east bank and the Bronx River Gate are not in the park.",
              "- The monorail route, rides and trees. Moats are on four pens only.", ""]
    return "\n".join(lines)


def main():
    out_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "data", "zoo", "replica"))
    park = Park()
    park.lay_paths()
    if park.failures:
        sys.exit("\n".join(park.failures))
    park.claim_pen_flats()
    park.lay_shops()
    if park.failures:
        if os.environ.get("REPLICA_DEBUG"):
            park.runs, heights = [], {t: 20 for t in park.target}
            with open(os.environ["REPLICA_DEBUG"], "wb") as f:
                f.write(debug_png(park, heights))
        sys.exit("\n".join(park.failures))
    park.runs = runs_of(park.paths)
    heights = park.terrain()
    _, slopes, problems = check(park, heights)
    if problems:
        sys.exit("replica design problems:\n  " + "\n  ".join(problems))
    park.fit_foliage(slopes)
    low = 2
    high = max(heights.values()) + (max(heights.values()) % 2)
    rows = [[greyscale_for(heights[(py + 1, px + 1)], low, high) for px in range(SIZE - 2)] for py in range(SIZE - 2)]
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "bronx-v0-height.png"), "wb") as f:
        f.write(png_bytes(rows))
    with open(os.path.join(out_dir, "bronx-v0.json"), "w") as f:
        json.dump(layout_json(park, heights, low, high), f, indent=1)
        f.write("\n")
    with open(os.path.join(out_dir, "bronx-v0.todo.md"), "w") as f:
        f.write(todo_text(park))
    populated = sum(1 for p in park.pens if p["species"])
    hilly = [p["id"] for p in park.pens if any(slopes[t] for t in p["tiles"])]
    print(f"{len(hilly)} pens stand on sloped ground: {', '.join(hilly)}")
    print(f"wrote {out_dir}: {len(park.pens)} pens ({populated} populated, {len(park.pens) - populated} empty), "
          f"{len(park.reserved)} reserved, {len(park.shops)} kiosks, {len(park.paths)} path tiles")
    if os.environ.get("REPLICA_DEBUG"):
        with open(os.environ["REPLICA_DEBUG"], "wb") as f:
            f.write(debug_png(park, heights))


def debug_png(park, heights):
    """A 6 px a tile preview: height shading, water, paths, pens, reserved footprints and kiosks. Not part of the layout."""
    scale = 6
    img = [[(0, 0, 0)] * (SIZE * scale) for _ in range(SIZE * scale)]
    hi = max(heights.values())
    shop_tiles = {s["tile"] for s in park.shops}
    for (x, y), h in heights.items():
        shade = 90 + int(120 * (h - 2) / max(hi - 2, 1))
        col = (shade, shade + 10 if shade < 245 else 255, shade - 40)
        if (x, y) in park.fixed and park.fixed[(x, y)] < park.levels_near_water(x, y):
            col = (40, 90, 200)
        if (x, y) in park.paths or (x, y) in STUB:
            col = (240, 240, 240)
        owner = park.anchor_of.get((x, y))
        if owner:
            col = (200, 60, 60) if any(p["id"] == owner and p["species"] for p in park.pens) else (
                (230, 150, 60) if any(p["id"] == owner for p in park.pens) else (150, 90, 200))
            if owner == "entrance" or owner.startswith("shop@"):
                col = (255, 230, 0)
        for dy in range(scale):
            for dx in range(scale):
                img[y * scale + dy][x * scale + dx] = col
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in img)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    w = SIZE * scale
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, w, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def _levels_near_water(self, x, y):
    return self.level_near.get((x, y), 0)


Park.levels_near_water = _levels_near_water

if __name__ == "__main__":
    main()
