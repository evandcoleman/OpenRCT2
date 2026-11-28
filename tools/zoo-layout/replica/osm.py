"""OSM GeoJSON loading, tile projection and rasterising (M29 D-3770/D-3781). Stdlib only, deterministic.

Projection is REFERENCE section 1: tile (0, 0) is lat 40.8566, lon -73.8830; 1 tile = 10 m; x east, y south. A tile is
named by its centre, so the tile of a point is its rounded coordinate.
"""
import json
import math
import os
from functools import lru_cache

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
SOURCES = os.path.join(ROOT, "docs", "zoo", "replica", "sources")
GRID = 160
ORIGIN_LON, ORIGIN_LAT = -73.8830, 40.8566
LON_PER_TILE, LAT_PER_TILE = 0.0001186, 0.00008983


def project(lon, lat):
    return ((lon - ORIGIN_LON) / LON_PER_TILE, (ORIGIN_LAT - lat) / LAT_PER_TILE)


def tile_of(point):
    return (math.floor(point[0] + 0.5), math.floor(point[1] + 0.5))


def in_grid(tile):
    return 0 <= tile[0] < GRID and 0 <= tile[1] < GRID


@lru_cache(maxsize=None)
def load_features(name):
    """Features of docs/zoo/replica/sources/osm-<name>.geojson, in file (id) order."""
    with open(os.path.join(SOURCES, f"osm-{name}.geojson"), encoding="utf-8") as fh:
        return tuple(json.load(fh)["features"])


def _ring(coords):
    return [project(lon, lat) for lon, lat in coords]


def lines(feature):
    """Projected polylines of a LineString / MultiLineString feature."""
    geom = feature["geometry"]
    if geom["type"] == "LineString":
        return [_ring(geom["coordinates"])]
    if geom["type"] == "MultiLineString":
        return [_ring(part) for part in geom["coordinates"]]
    return []


def polygons(feature):
    """Projected polygons, each [outer, *holes], of a Polygon / MultiPolygon feature."""
    geom = feature["geometry"]
    if geom["type"] == "Polygon":
        return [[_ring(r) for r in geom["coordinates"]]]
    if geom["type"] == "MultiPolygon":
        return [[_ring(r) for r in poly] for poly in geom["coordinates"]]
    return []


def line_tiles(a, b):
    """Tiles on the straight tile line a..b inclusive (Bresenham)."""
    (x0, y0), (x1, y1) = a, b
    dx, dy = abs(x1 - x0), -abs(y1 - y0)
    sx, sy = (1 if x0 < x1 else -1), (1 if y0 < y1 else -1)
    err, out = dx + dy, []
    while True:
        out.append((x0, y0))
        if (x0, y0) == (x1, y1):
            return out
        e2 = 2 * err
        if e2 >= dy:
            err, x0 = err + dy, x0 + sx
        if e2 <= dx:
            err, y0 = err + dx, y0 + sy


def fill_polygon(rings):
    """Tiles whose centre is inside the polygon (even-odd over outer ring and holes), clipped to the grid."""
    edges = [(a, b) for ring in rings for a, b in zip(ring, ring[1:] + ring[:1])]
    ys = [p[1] for e in edges for p in e]
    out = set()
    for y in range(max(0, math.ceil(min(ys))), min(GRID - 1, math.floor(max(ys))) + 1):
        xs = sorted(a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1])
                    for a, b in edges if (a[1] <= y < b[1]) or (b[1] <= y < a[1]))
        for lo, hi in zip(xs[::2], xs[1::2]):
            out.update((x, y) for x in range(max(0, math.ceil(lo)), min(GRID - 1, math.floor(hi)) + 1))
    return out


@lru_cache(maxsize=None)
def river_tiles():
    """Centreline tiles of waterway=river ways (the Bronx River). Streams are left out: most run in culverts."""
    out = set()
    for f in load_features("water"):
        if f["properties"].get("waterway") == "river":
            for line in lines(f):
                pts = [tile_of(p) for p in line]
                for a, b in zip(pts, pts[1:]):
                    out.update(line_tiles(a, b))
    return frozenset(t for t in out if in_grid(t))


@lru_cache(maxsize=None)
def water_tiles():
    """Wet tiles: every natural=water / water=* polygon plus the river centreline."""
    wet = set(river_tiles())
    for f in load_features("water"):
        for poly in polygons(f):
            wet |= fill_polygon(poly)
    return frozenset(wet)


@lru_cache(maxsize=None)
def plaza_tiles():
    """Paved open areas: place=square, area:highway and highway=pedestrian polygons (thinning skips them)."""
    out = set()
    sources = [f for f in load_features("landuse") if f["properties"].get("place") == "square" or "area:highway" in f["properties"]]
    sources += [f for f in load_features("footways") if f["geometry"]["type"] == "Polygon"]
    for f in sources:
        for poly in polygons(f):
            out |= fill_polygon(poly)
    return frozenset(out)
