"""Replica tables: constants and the v0 pen, footprint, house and kiosk tables transcribed from REFERENCE.md sections 3 to 6.
(Moved out of make_replica.py in M29 S8b; the content is the v0 tables.) Zone numbers are REFERENCE section 4.
"""
from types import MappingProxyType
from typing import List, NamedTuple, Tuple

SIZE = 160
STEP = 2
MIN_FLAT = 8  # no terrace below this: pools dig up to two steps under it
WALL_FLOOR = 2
GAP = 1  # Chebyshev distance 1 means touching; two flat pieces must be at least this far apart or share a height

WEST, SOUTH, EAST, NORTH = 0, 1, 2, 3
DIR_NAME = {WEST: "west", SOUTH: "south", EAST: "east", NORTH: "north"}
DIR_STEP = {WEST: (-1, 0), SOUTH: (0, 1), EAST: (1, 0), NORTH: (0, -1)}
REVERSE = {WEST: EAST, EAST: WEST, NORTH: SOUTH, SOUTH: NORTH}


class Gate(NamedTuple):
    """A park entrance (REFERENCE section 3) with the two-tile unowned approach outside it, where guests spawn."""
    name: str
    tile: Tuple[int, int]  # the middle of the three-tile entrance building
    facing: int  # the way guests walk in

    def _at(self, k: int) -> Tuple[int, int]:
        dx, dy = DIR_STEP[self.facing]
        return (self.tile[0] + k * dx, self.tile[1] + k * dy)

    @property
    def front(self) -> Tuple[int, int]:
        """The path tile inside the gate, where guests step into the park."""
        return self._at(1)

    @property
    def building(self) -> List[Tuple[int, int]]:
        """The entrance's three tiles, across the way guests walk."""
        dx, dy = DIR_STEP[self.facing]
        return [(self.tile[0] - dy, self.tile[1] - dx), self.tile, (self.tile[0] + dy, self.tile[1] + dx)]

    @property
    def approach(self) -> List[Tuple[int, int]]:
        """The unowned path outside the gate, outer tile first: guests spawn on the outer tile and walk in."""
        return [self._at(-2), self._at(-1)]


# The first gate is the main one: gate placement measures footpath walks from it (M29b). D-3790 added the Asia Gate so guests
# also arrive at the Wild Asia end, beside the monorail station.
GATES = (Gate("Fordham Road Gate", (47, 18), SOUTH), Gate("Asia Gate", (49, 135), NORTH))
MAIN_GATE = GATES[0]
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
    ("tiger-mountain", 11, [(54, 60, 58, 70)], A("tiger"), 2, STEEL, None, (1, 1, 18, 2), None, "Amur tiger (HAVE†)"),
    ("pere-davids-deer", 11, [(53, 54, 58, 58)], None, 0, STEEL, None, (1, 0, 8, 0), None, "Pere David's deer"),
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
# Pens whose first rect moved off the frozen bronx-v0 one in M29b: pen id -> why. Everything else keeps its v0 rect.
MOVED_FROM_V0 = {
    "tiger-mountain": "v0 rect (55,61)-(63,71) stood mostly in the Wild Asia box, beside the elephants; REFERENCE row 11 puts "
                      "Tiger Mountain at x44-58",
    "pere-davids-deer": "same: v0 rect (55,54)-(63,58) ran to x63; the deer face the tiger entrance inside x44-58 (row 11)",
}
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
# Kiosks: (object, zone, wanted tile). Each goes to the nearest free tile beside the path network. Every stall is RCT2's own
# (D-3459: the open-art zoo.ride.* stalls show OpenRCT2's graphics in RCT2 mode; the starters already use these ids).
SHOPS = [
    ("rct2.ride.infok", 1, (49, 21)),
    ("rct2.ride.burgb", 1, (41, 31)),
    ("rct2.ride.tlt1", 1, (49, 31)),
    ("rct2.ride.souvs", 13, (24, 71)),
    ("rct2.ride.burgb", 13, (20, 76)),
    ("rct2.ride.drnks", 13, (22, 77)),
    ("rct2.ride.tlt1", 9, (30, 68)),
    ("rct2.ride.faid1", 8, (24, 65)),
    ("rct2.ride.burgb", 11, (46, 62)),
    ("rct2.ride.souvs", 1, (42, 64)),
    ("rct2.ride.drnks", 12, (46, 77)),
    ("rct2.ride.burgb", 20, (37, 100)),
    ("rct2.ride.drnks", 20, (39, 100)),
    ("rct2.ride.tlt1", 19, (41, 93)),
    ("rct2.ride.drnks", 25, (48, 121)),
    ("rct2.ride.souvs", 27, (50, 133)),
    ("rct2.ride.burgb", 27, (47, 134)),
]
# The species each zone shows (REFERENCE section 4 "Key species"), by species id without the "zoo.animal." prefix. A pen or a
# house display may only hold what its zone's row names (M29b); a stand-in is still its real zone's species.
ZONE_ROSTER = {
    3: {"tufted_puffin", "inca_tern", "scarlet_ibis", "roseate_spoonbill", "kookaburra", "humboldt_penguin"},
    5: {"ring_tailed_lemur", "red_ruffed_lemur", "coquerels_sifaka", "fosa", "nile_crocodile", "radiated_tortoise", "panther_chameleon"},
    8: {"otter"},
    9: {"white_rhino", "giant_tortoise", "komodo_dragon"},
    10: {"andean_cock_of_the_rock", "nicobar_pigeon", "lettered_aracari", "white_throated_bee_eater", "maleo"},
    11: {"tiger"},
    14: {"flamingo"},
    15: {"green_anaconda", "king_cobra", "poison_dart_frog", "fly_river_turtle", "eastern_hellbender", "blue_iguana"},
    16: {"chinchilla", "giant_elephant_shrew", "giant_cloud_rat", "naked_mole_rat"},
    21: {"aye_aye", "slow_loris", "common_vampire_bat", "egyptian_fruit_bat", "sand_cat", "two_toed_sloth", "naked_mole_rat"},
    23: {"red_panda"},
    24: {"gorilla"},
    25: {"lion", "giraffe", "zebra"},
    27: {"white_cheeked_gibbon", "ebony_langur", "malayan_tapir", "indian_gharial", "matschies_tree_kangaroo", "rodrigues_fruit_bat"},
    28: {"elephant"},
}
STAFF = {"zookeepers": 10, "vets": 2, "mechanics": 1}  # D-3789: a mechanic fixes the monorail's breakdowns
# D-3792: the park opens with this many guests on its paths. The game lets in only about 5.7 guests a day (the per-tick
# ceiling in Park.cpp, whatever the rating), so a 160x160 zoo would be empty for weeks. No opening marketing (D-3793).
STARTING_GUESTS = 300


def bronx_objective(counts):
    """House 20 more animals than the pens hold at the start by the end of year 3 (house displays do not count: D-3416,
    D-3750)."""
    return {"kind": "animalsBy", "year": 3, "target": counts["animals"] + 20}


# M31 S3: what emit.layout_json writes that is the replica's own and not its ground (see emit.layout_json for the keys).
BRONX_META = MappingProxyType({
    "stem": "bronx-v1",
    "name": "Bronx Zoo",
    "details": ("The Bronx Zoo on its real ground: {pens} pens and {houses} exhibit houses along the zoo's own footways, the "
                "river crossed by bridges, {species} species housed and the empty pens waiting for their animals. House "
                "{target} animals by the end of year {year}."),
    "category": "challenging",
    "objective": bronx_objective,
    "finances": MappingProxyType({"cash": 600000.00, "loan": 0.00, "maxLoan": 0.00}),
    "entranceFee": 6.00,
    "startingGuests": STARTING_GUESTS,
    "staff": STAFF,
    "credits": ("Outlines, water, footways, landuse and the monorail line: map data (c) OpenStreetMap contributors, ODbL "
                "(https://www.openstreetmap.org/copyright), fetched 2026-11-28 (the railway layer 2026-11-29); see "
                "docs/zoo/replica/REFERENCE.md section Sources. "
                "Elevation, gates and acreages: the Bronx Zoo's published map and pages, as transcribed in REFERENCE.md."),
    "seed": (1592590337, 1592590338),
})

# M30 (D-3786): the Wild Asia Monorail. OSM maps it (docs/zoo/replica/sources/osm-railway.geojson, fetched 2026-11-29): one
# loop from Asia Plaza by JungleWorld, along the Bronx River's west bank (way 129147026: (71, 96) west to (64, 97), then south
# at x 61-64 to y 131), over the river twice (bridge ways 129147027 at (61, 130)-(64, 133) and 129147028 at (71, 96)-(77, 97))
# and round the east bank (way 129147029, x 56-95, y 72-156; sidings 232723897-99 at x 69-81, y 146-153). The
# replica's river is 3 to 6 tiles wide there, and a straight over 2 or more wet tiles puts a support in the water (D-3787),
# so the replica keeps the west-bank part only:
# - the east leg follows way 129147026 at x 62 (H, OSM, snapped to one column) from the Bronx River bend at y 126 north to the
#   elephants at y 77;
# - the station sits at its south end beside the Asia Gate spine (the x 53 path to Asia Plaza), where the zoo's map puts the
#   boarding area (M: map.bronxzoo.com lists the monorail by Asia Plaza);
# - the return leg (x 59, then x 55 into the station) and the northern turn over the elephants are a guess (L), closing the
#   loop on the west bank between the spine and the Asia pens.
# `route` lists the loop's corners; route[0] begins the six-tile station and the station heads to the next corner.
MONORAIL = {
    "object": "rct2.ride.mono1",
    "name": "Wild Asia Monorail",
    "route": ((55, 118), (55, 126), (62, 126), (62, 77), (59, 77), (59, 110), (55, 110)),
    "entrance": (54, 119),
    "exit": (54, 122),
    "price": 0,  # D-3786 plan: free, so guests passing on the spine take it
}

