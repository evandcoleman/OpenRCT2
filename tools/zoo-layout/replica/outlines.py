"""Zone outlines as regions of rects (M29 D-3772).

OSM maps no exhibit outlines at the Bronx Zoo (0 `zoo=enclosure` features), so every zone starts from its REFERENCE
section 4 guess box. A box is scaled about its centre until its raster hits the target tile count: the published acreage
at 40.5 tiles per acre where there is one, otherwise the box's own area. The 18 OSM `barrier=fence|wall` ways are used
only as split lines for zones over 1,024 tiles. Guessed outlines stay marked L in REFERENCE. Boxes of different zones
overlap each other in places (they are guesses); resolving that is the emitter's job.
"""
import math
from dataclasses import dataclass
from functools import lru_cache
from typing import Optional

from . import osm, regions

TILES_PER_ACRE = 40.5
SCAN_STEPS = 80


@dataclass(frozen=True)
class Zone:
    id: int  # REFERENCE section 4 zone number
    name: str
    box: tuple  # x0, y0, x1, y1 in tiles (REFERENCE guess box)
    acres: Optional[float] = None  # published acreage; None keeps the box area
    tiles: Optional[int] = None  # explicit target when only a tile count is published


ZONES = (
    Zone(8, "Children's Zoo", (14, 46, 28, 68)),
    Zone(11, "Tiger Mountain", (44, 55, 58, 72)),
    Zone(19, "Gelada Reserve", (32, 88, 40, 100)),
    Zone(22, "Big Bears", (43, 83, 48, 90)),
    Zone(23, "Himalayan Highlands", (50, 82, 58, 92)),
    Zone(24, "Congo Gorilla Forest", (4, 85, 22, 110), acres=6.5),
    Zone(25, "African Plains", (15, 100, 52, 125)),
    Zone(28, "Wild Asia", (55, 49, 84, 140), acres=38),
    Zone(29, "Bison Range", (56, 22, 86, 50), tiles=800),  # spec: "about 800 tiles"
)


def source_tiles(zone):
    """Target tile count for a zone: explicit, acreage, or the guess box area."""
    if zone.tiles is not None:
        return zone.tiles
    if zone.acres is not None:
        return round(zone.acres * TILES_PER_ACRE)
    x0, y0, x1, y1 = zone.box
    return (x1 - x0) * (y1 - y0)


def _scaled_box(box, fx, fy):
    x0, y0, x1, y1 = box
    cx, cy, hw, hh = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 * fx, (y1 - y0) / 2 * fy
    return [(cx - hw, cy - hh), (cx + hw, cy - hh), (cx + hw, cy + hh), (cx - hw, cy + hh)]


def _box_tile_count(box, fx, fy):
    """Tiles osm.fill_polygon would find in the scaled box, without building them (a box is axis-aligned: columns whose
    centre lies in [left, right], rows in [top, bottom) as the polygon fill takes its edges)."""
    corners = _scaled_box(box, fx, fy)
    (left, top), (right, bottom) = corners[0], corners[2]
    rows = range(max(0, math.ceil(top)), min(osm.GRID - 1, math.ceil(bottom) - 1) + 1)
    cols = range(max(0, math.ceil(left)), min(osm.GRID - 1, math.floor(right)) + 1)
    return len(rows) * len(cols)


def zone_tiles(zone):
    """Raster of the guess box scaled about its centre to the tile count nearest the target. The count is a staircase in
    the scale, so the search is a fine scan of the uniform factor around the area ratio, then of each axis on its own
    (small zones cannot hit the target with one factor). Ties keep the factor nearest the area ratio."""
    want = source_tiles(zone)
    x0, y0, x1, y1 = zone.box
    centre = (want / ((x1 - x0) * (y1 - y0))) ** 0.5
    best = ((None, None), (centre, centre), None)

    def consider(fx, fy):
        nonlocal best
        score = (abs(_box_tile_count(zone.box, fx, fy) - want), abs(fx - centre) + abs(fy - centre))
        if best[2] is None or score < best[0]:
            best = (score, (fx, fy), (fx, fy))

    sweep = [centre * (0.75 + 0.5 * i / SCAN_STEPS) for i in range(SCAN_STEPS + 1)]
    for f in sweep:
        consider(f, f)
    for axis in (0, 1):
        base = best[1]
        for f in sweep:
            consider(*((f, base[1]) if axis == 0 else (base[0], f)))
    return frozenset(osm.fill_polygon([_scaled_box(zone.box, *best[2])]))


@lru_cache(maxsize=None)
def barrier_cuts():
    """(x cuts, y cuts): the centre coordinate of every OSM fence/wall way, to split big zones along."""
    xs, ys = set(), set()
    for f in osm.load_features("exhibits"):
        for line in osm.lines(f):
            px, py = [p[0] for p in line], [p[1] for p in line]
            xs.add(round((min(px) + max(px)) / 2))
            ys.add(round((min(py) + max(py)) / 2))
    return (tuple(sorted(xs)), tuple(sorted(ys)))


@dataclass(frozen=True)
class Region:
    tiles: frozenset
    rects: tuple


@lru_cache(maxsize=None)
def zone_regions():
    """{zone id: tuple of Region}, each region at most 1,024 tiles and covered by rects of at most 32 per side."""
    out = {}
    for zone in ZONES:
        parts = regions.split(zone_tiles(zone), barrier_cuts())
        out[zone.id] = tuple(Region(p, regions.cover_rects(p)) for p in parts)
    return out
