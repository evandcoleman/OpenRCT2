"""Scatter regions from OSM landuse, pen cover and footprints (M29 D-3777, D-3778, D-3779).

Landuse classes: woods (landuse=forest, natural=wood|scrub), lawn (landuse=grass, natural=grassland, leisure=garden) and plaza
(place=square, area:highway, pedestrian polygons; `osm.plaza_tiles`). `leisure=park` is the zoo's own polygon and is left out.
Where classes overlap plaza wins, then woods, then lawn. Tiles are clipped to the zoo box. Each 8-connected piece is one
scatter, written as a polygon when it has no holes and as rects otherwise.
"""
import zlib

from . import osm, palette, paths as netpaths, regions, water
from .pens import components

WOODS_TAGS = (("landuse", "forest"), ("natural", "wood"), ("natural", "scrub"))
LAWN_TAGS = (("landuse", "grass"), ("natural", "grassland"), ("leisure", "garden"))
DENSITY = {"woods": 0.30, "lawn": 0.05, "plaza": 0.12}
PEN_DENSITY = {"pen-woods": 0.30, "pen-scrub": 0.12}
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
    return {"woods": frozenset(woods), "lawn": frozenset(lawn), "plaza": frozenset(plaza)}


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
    for cls in ("woods", "lawn", "plaza"):
        for k, comp in enumerate(components8(classes[cls]), 1):
            if len(comp) < MIN_PIECE:
                continue
            label = f"{cls}-{k}"
            out.append({
                "region": region_of(comp),
                "objects": [{"id": o, "weight": w} for o, w in palette.SCATTER[cls]],
                "density": DENSITY[cls],
                "seed": seed_for(label),
                "avoid": {"paths": True, "pens": True, "houses": True, "footprints": True, "water": True, "shops": True,
                          "margin": 0 if cls == "woods" else 1},
            })
    return out


def pen_scatter(pen):
    """The pen's own cover: woodland for wooded exhibits, scrub for open range."""
    wooded = pen["id"] in WOODED_PENS or pen.get("wooded", False)
    cls = "pen-woods" if wooded else "pen-scrub"
    return {"objects": [{"id": o, "weight": w} for o, w in palette.SCATTER[cls]], "density": PEN_DENSITY[cls],
            "seed": seed_for("pen:" + pen["id"])}


# One triple serves a footprint's pieces and its wall. The pieces are the red-brick buildings, so the footprint takes brick;
# the wall follows (palette.COLOURS names the limestone triple for layouts that colour a wall on its own).
FOOTPRINT_COLOURS = palette.COLOURS[palette.FOOTPRINT_PIECES[0]]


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
                    "facing": ["west", "south", "east", "north"][facing], "colours": list(FOOTPRINT_COLOURS)})
    return out
