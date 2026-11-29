"""Scatter regions from OSM landuse, pen cover and footprints (M29 D-3777, D-3778, D-3779).

Landuse classes: woods (landuse=forest, natural=wood|scrub), lawn (landuse=grass, natural=grassland, leisure=garden) and plaza
(place=square, area:highway, pedestrian polygons; `osm.plaza_tiles`). Inside the zoo box `leisure=park` is left out: it is the
zoo's own polygon. Where classes overlap plaza wins, then woods, then lawn. Each 8-connected piece is one scatter, written as a
polygon when it has no holes and as rects otherwise.

Outside the zoo box (M29b) the Bronx Park woods and lawns round the zoo are scattered too: outer-woods from the same wood
tags, outer-lawn from the lawn tags plus the Bronx Park polygon (what is not wood). No path or fence goes there, so guests stay
in, and every scatter avoids paths, pens, houses, footprints, water and shops like the ones inside.
"""
import zlib

from . import osm, palette, paths as netpaths, regions, terrain, water
from .pens import components

WOODS_TAGS = (("landuse", "forest"), ("natural", "wood"), ("natural", "scrub"))
LAWN_TAGS = (("landuse", "grass"), ("natural", "grassland"), ("leisure", "garden"))
PARK_TAGS = (("leisure", "park"),)  # Bronx Park: lawn outside the zoo box only (inside, the zoo's own tags decide)
DENSITY = {"woods": 0.30, "lawn": 0.05, "plaza": 0.12, "outer-woods": 0.30, "outer-lawn": 0.05}
PALETTE_OF = {"outer-woods": "woods", "outer-lawn": "lawn"}  # an outside class draws from the inside class's trees
PEN_DENSITY = {"pen-woods": 0.30, "pen-scrub": 0.12}
# A density is a chance per tile, so a small pen can come up bare. The seed of a pen's scatter is the first of its salted seeds
# that plants at least this many items on the pen's free tiles (the loader's own draw, scatter_chosen below).
MIN_PEN_ITEMS = 2
MAX_SEED_SALT = 64


class ScatterProblem(Exception):
    """No seed gives a pen the cover it needs: the design (its free tiles or density) has to change."""


MASK64 = (1 << 64) - 1
MIN_PIECE = 6
MIN_FOOTPRINT_SIDE = 2
# Pens whose real exhibit is woodland; everything else outdoors is open range.
WOODED_PENS = {"tiger-mountain", "gorilla-yard", "mandrill-yard", "okapi-yard", "river-hog-yard", "red-panda", "snow-leopard",
               "sloth-monkey-yard", "wild-asia-rhino", "pere-davids-deer"}
WOODED_LEFTOVER_ZONES = {28, 24, 11}


def seed_for(label):
    return zlib.crc32(label.encode()) & 0xFFFFFFFF


def _tiles_with(tags):
    out = set()
    for f in osm.load_features("landuse"):
        p = f["properties"]
        if any(p.get(k) == v for k, v in tags) and "area:highway" not in p:
            for poly in osm.polygons(f):
                out |= osm.fill_polygon(poly)
    return out


def landuse_classes():
    """{class: frozenset of tiles in the zoo box}, with the overlap order above."""
    box = netpaths.ZOO_BOX
    inside = lambda t: box[0] <= t[0] <= box[2] and box[1] <= t[1] <= box[3]  # noqa: E731
    plaza = {t for t in osm.plaza_tiles() if inside(t)}
    woods = {t for t in _tiles_with(WOODS_TAGS) if inside(t)} - plaza
    lawn = {t for t in _tiles_with(LAWN_TAGS) if inside(t)} - plaza - woods
    outside = lambda t: terrain.is_interior(t) and not inside(t)  # noqa: E731
    outer_woods = {t for t in _tiles_with(WOODS_TAGS) if outside(t)}
    outer_lawn = {t for t in _tiles_with(LAWN_TAGS + PARK_TAGS) if outside(t)} - outer_woods
    return {"woods": frozenset(woods), "lawn": frozenset(lawn), "plaza": frozenset(plaza),
            "outer-woods": frozenset(outer_woods), "outer-lawn": frozenset(outer_lawn)}


def components8(tiles):
    left, out = set(tiles), []
    while left:
        start = min(left)
        comp, stack = set(), [start]
        while stack:
            t = stack.pop()
            if t in comp:
                continue
            comp.add(t)
            stack.extend(n for n in water.neighbours8(t) if n in left and n not in comp)
        left -= comp
        out.append(frozenset(comp))
    return sorted(out, key=lambda c: (-len(c), min(c)))


def region_of(tiles):
    """{'polygon': ring} for a piece without holes, else {'rects': [...]}."""
    if water.fill_holes(tiles) == frozenset(tiles):
        rings = water.polygon_rings(tiles)
        if len(rings) == 1:
            return {"polygon": [list(v) for v in rings[0]]}
    return {"rects": [list(r) for r in regions.cover_rects(tiles)]}


def scatter_entries(classes=None):
    classes = classes or landuse_classes()
    out = []
    for cls in ("woods", "lawn", "plaza", "outer-woods", "outer-lawn"):
        for k, comp in enumerate(components8(classes[cls]), 1):
            if len(comp) < MIN_PIECE:
                continue
            label = f"{cls}-{k}"
            out.append({
                "region": region_of(comp),
                "objects": [{"id": o, "weight": w} for o, w in palette.SCATTER[PALETTE_OF.get(cls, cls)]],
                "density": DENSITY[cls],
                "seed": seed_for(label),
                "avoid": {"paths": True, "pens": True, "houses": True, "footprints": True, "water": True, "shops": True,
                          "margin": 0 if cls.endswith("woods") else 1},
            })
    return out


def scatter_chosen(tiles, density, seed):
    """The tiles the loader's scatter plan picks (Scatter.cpp PlanScatter): a splitmix64 stream, four draws a tile in row-major
    order, a tile chosen when its first draw lies under the density. Blocked tiles are dropped by the caller."""
    state, chosen = seed, []
    for tile in sorted(tiles, key=lambda t: (t[1], t[0])):
        draws = []
        for _ in range(4):
            state = (state + 0x9E3779B97F4A7C15) & MASK64
            z = ((state ^ (state >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
            z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
            draws.append(z ^ (z >> 31))
        if (draws[0] >> 11) * 2.0 ** -53 < density:
            chosen.append(tile)
    return chosen


def pen_scatter(pen, free):
    """The pen's own cover: woodland for wooded exhibits, scrub for open range. `free` are the pen tiles nothing else claims
    (gate, fixtures, pool); the seed is salted until at least MIN_PEN_ITEMS of them get an item."""
    wooded = pen["id"] in WOODED_PENS or pen.get("wooded", False)
    cls = "pen-woods" if wooded else "pen-scrub"
    density = PEN_DENSITY[cls]
    want = min(MIN_PEN_ITEMS, len(free))
    free = set(free)
    for salt in range(MAX_SEED_SALT):
        seed = seed_for("pen:" + pen["id"] + (f":{salt}" if salt else ""))
        if len(set(scatter_chosen(pen["tiles"], density, seed)) & free) >= want:
            break
    else:
        raise ScatterProblem(f"{pen['id']}: none of {MAX_SEED_SALT} seeds plants {want} items on its {len(free)} free tiles")
    return {"objects": [{"id": o, "weight": w} for o, w in palette.SCATTER[cls]], "density": density, "seed": seed}


# The pieces are red-brick buildings; the boundary wall is buff limestone (wallColours), each from palette.COLOURS.
FOOTPRINT_COLOURS = palette.COLOURS[palette.FOOTPRINT_PIECES[0]]
WALL_COLOURS = palette.COLOURS[palette.WALL_LIMESTONE]


def footprint_entries(park):
    """One footprint per reserved piece that is not the aviary: the piece's flat rect with the house's door tiles and the
    tiles in front of them cut out (a house's doors must be outside), filled with palette pieces and walled on the rest."""
    out = []
    for piece in park.reserved:
        if piece["id"] == park.aviary_id():
            continue
        house = next((h for h in park.houses if h["piece"]["id"] == piece["id"]), None)
        avoid = set(park.paths)
        facing = 0
        if house:
            avoid |= set(house["doors"]) | set(house["fronts"])
            facing = house["facing"]
        from .park import clip_rect, rect_tiles  # noqa: WPS433 (park imports this package; import late to avoid a cycle)
        rect = piece["rect"]
        if any(t in avoid for t in rect_tiles(rect)):
            rect = clip_rect(rect, avoid)
        x0, y0, x1, y1 = rect
        if min(x1 - x0, y1 - y0) + 1 < MIN_FOOTPRINT_SIDE:
            continue
        out.append({"rect": list(rect), "pieces": list(palette.FOOTPRINT_PIECES), "wall": palette.WALL_LIMESTONE,
                    "facing": ["west", "south", "east", "north"][facing], "colours": list(FOOTPRINT_COLOURS),
                    "wallColours": list(WALL_COLOURS)})
    return out
