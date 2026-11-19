"""The procedural `track` kind (M22b, D-3224): g1 slot art drawn from the engine's own paint truth.

The C++ coverage harness records, for every g1 slot the monorail paints (track, supports, station, entrance), each
distinct use of it with the screen position of the image anchor and the piece's rail, tile-edge ends and land corners
relative to that anchor (docs/plans/2026-11-19-zoo-m22b-truth.md). This module loads that file and, for every id,
calls the draw function registered for the id's kind with its `Use`s. The function draws in anchor-relative screen
points on a `raster.Sprite`, whose origin is the anchor, so the cropped sprite's offsets are exactly the g1 x/y offsets
and the geometry lands where the truth says by construction.

    drawers = track_kind.Drawers()

    @drawers.register("track")
    def draw_track(uses):          # uses: every use of one g1 id; they agree on anchor-relative geometry
        sprite = raster.Sprite()
        ...                        # uses[0].rail, .ends, .surface, .bbox, .anchor, .kind, .piece, ...
        return sprite

    named, ranges = track_kind.build(track_kind.load_truth(path), drawers)

An id whose uses disagree (different anchor-relative geometry) cannot be one image and is refused. The projection
helpers below are the engine's arithmetic (Viewport.cpp Translate3DTo2DWithZ, Paint.cpp CreateNormalPaintStruct) for a
point in a tile's own coordinates, so a drawer or a guard can rebuild the truth's anchor-relative points from world
coordinates for each view rotation.
"""
import json
from typing import Callable, NamedTuple

TILE = 32
SPRITE_PREFIX = "track."


class TruthError(ValueError):
    """The truth file, or a drawer's answer for it, cannot make a slot image."""


# ---- the engine's arithmetic ---------------------------------------------------------------------------------------

def rotate_xy(x, y, rotation):
    """CoordsXY::rotate: quarter turns of the view."""
    return ((x, y), (y, -x), (-x, -y), (-y, x))[rotation & 3]


def flip_x_axis(rotation):
    """DirectionFlipXAxis: 1 and 3 swap, 0 and 2 stay."""
    return (rotation * 3) % 4


def tile_screen(rotation, x, y, z):
    """Screen offset of the point (x, y, z), in the tile's own units, from the screen position of the tile's origin at
    the track base: Translate3DTo2DWithZ (rotate, then (ry - rx, (rx + ry) >> 1 - z)). The tile origin is a multiple
    of 32, so its own x + y is even and the floor only ever acts on the point's part."""
    rx, ry = rotate_xy(x, y, rotation)
    return (ry - rx, ((rx + ry) >> 1) - z)


def anchor_of(use, rotation):
    """The image anchor of a use's paint point, relative to the tile origin at the track base (z relative to the
    base). CreateNormalPaintStruct rotates the offset by DirectionFlipXAxis and Translate3DTo2DWithZ rotates it back,
    so the result does not depend on the view rotation."""
    x, y, z = use["paint"]
    fx, fy = rotate_xy(x, y, flip_x_axis(rotation))
    return tile_screen(rotation, fx, fy, z)


def project_points(points, rotation, anchor, tile_offset=(0, 0)):
    """World points (x, y, z) of a piece, as screen points relative to `anchor`. `tile_offset` is the origin of the
    tile in the piece's coordinates (a multiple of 32; (0, 0) for the origin tile)."""
    ox, oy = tile_offset
    out = []
    for x, y, z in points:
        sx, sy = tile_screen(rotation, x - ox, y - oy, z)
        out.append((sx - anchor[0], sy - anchor[1]))
    return out


def points_on_tile(path, tile_offset):
    """The path points inside the tile at `tile_offset`, in path order, as (x, y, z) in the tile's own units."""
    ox, oy = tile_offset
    return [(x - ox, y - oy, z) for x, y, z, *_ in path if 0 <= x - ox < TILE and 0 <= y - oy < TILE]


def edge_crossings(path, tile_offset):
    """Where the path crosses the edges of the tile at `tile_offset`, in path order, as (x, y, z) in the tile's own
    units (z interpolated along the segment, rounded to the nearest unit)."""
    ox, oy = tile_offset
    crossings = []
    for (x0, y0, z0, *_), (x1, y1, z1, *_) in zip(path, path[1:]):
        (ax, ay), (bx, by) = (x0 - ox, y0 - oy), (x1 - ox, y1 - oy)
        for axis, edge in ((0, 0), (0, TILE), (1, 0), (1, TILE)):
            a, b = (ax, bx) if axis == 0 else (ay, by)
            if (a - edge) * (b - edge) > 0 or a == b:
                continue
            t = (edge - a) / (b - a)
            x, y = ax + t * (bx - ax), ay + t * (by - ay)
            if 0 <= (y if axis == 0 else x) <= TILE:
                crossings.append((round(x), round(y), int(z0 + t * (z1 - z0) + 0.5)))
    return crossings


# world corners of a tile in the order (0,0), (32,0), (32,32), (0,32)
_CORNERS = ((0, 0), (TILE, 0), (TILE, TILE), (0, TILE))


def surface_corners(rotation, heights, anchor):
    """The four land corners of a tile in screen order (north, east, south, west), relative to `anchor`.
    `heights` are the corner z values in world order (0,0), (32,0), (32,32), (0,32)."""
    flat = [rotate_xy(x, y, rotation) for x, y in _CORNERS]
    sums = [rx + ry for rx, ry in flat]
    spans = [ry - rx for rx, ry in flat]
    order = (sums.index(min(sums)), spans.index(max(spans)), sums.index(max(sums)), spans.index(min(spans)))
    return [(tile_screen(rotation, *_CORNERS[i], heights[i])[0] - anchor[0],
             tile_screen(rotation, *_CORNERS[i], heights[i])[1] - anchor[1]) for i in order]


def _paint_box_screen(use):
    """The screen extent of the paint box (boundOffset, boundLength) relative to the anchor, as (x0, y0, x1, y1). The
    engine's rotate-then-rotate-back leaves the box in the paint frame, so it projects as view rotation 0; the box's
    own upper edge is taken at offset + length."""
    (ox, oy, oz), (lx, ly, lz) = use["boundOffset"], use["boundLength"]
    corners = [tile_screen(0, ox + dx, oy + dy, oz + dz) for dx in (0, lx) for dy in (0, ly) for dz in (0, lz)]
    ax, ay = use["anchor"]
    return (min(c[0] for c in corners) - ax, min(c[1] for c in corners) - ay,
            max(c[0] for c in corners) - ax, max(c[1] for c in corners) - ay)


# ---- the truth ------------------------------------------------------------------------------------------------------

class Use(NamedTuple):
    """One use of a g1 slot, in anchor-relative screen points (the truth file's names)."""
    kind: str
    piece: str
    direction: int
    sequence: int
    rotation: int
    anchor: tuple
    rail: tuple
    ends: tuple
    surface: tuple
    bbox: tuple
    land_steps: int
    slope: int

    @property
    def geometry(self):
        """What a drawing depends on: two uses of one id must agree on this."""
        return (self.kind, self.rail, self.ends, self.surface, self.bbox, self.land_steps, self.slope)


def _points(raw):
    return tuple((int(p[0]), int(p[1])) for p in raw)


def _use(raw):
    try:
        return Use(kind=raw["kind"], piece=raw["piece"], direction=raw["direction"], sequence=raw["sequence"],
                   rotation=raw["rotation"], anchor=tuple(raw["anchor"]), rail=_points(raw["rail"]),
                   ends=_points(raw["ends"]), surface=_points(raw["surface"]), bbox=_paint_box_screen(raw),
                   land_steps=raw.get("landSteps", 0), slope=raw.get("slope", 0))
    except (KeyError, TypeError, IndexError) as error:
        raise TruthError(f"a use lacks or garbles {error}") from error


def load_truth(path):
    with open(path, encoding="utf-8") as handle:
        truth = json.load(handle)
    if "g1" not in truth:
        raise TruthError(f"{path}: no g1 table")
    return truth


def uses_of(truth, gid):
    """Every use of g1 id `gid`, as `Use`s. They must agree on anchor-relative geometry, or TruthError."""
    raw = truth["g1"].get(str(gid), [])
    if not raw:
        raise TruthError(f"g1 {gid}: the truth records no use")
    uses = tuple(_use(r) for r in raw)
    first = uses[0].geometry
    for other in uses[1:]:
        if other.geometry != first:
            raise TruthError(f"g1 {gid}: its uses disagree on anchor-relative geometry "
                             f"({uses[0].piece}/{uses[0].direction}/{uses[0].sequence}@{uses[0].rotation} vs "
                             f"{other.piece}/{other.direction}/{other.sequence}@{other.rotation})")
    return uses


# ---- drawing --------------------------------------------------------------------------------------------------------

class Drawers:
    """The draw functions by slot kind ("track", "support", "station", "entrance"). Each takes the uses of one g1 id and
    returns the `raster.Sprite` it drew, anchor-relative."""

    def __init__(self):
        self._by_kind = {}

    def register(self, kind) -> Callable:
        def add(fn):
            self._by_kind[kind] = fn
            return fn
        return add

    def get(self, kind):
        return self._by_kind.get(kind)

    def __bool__(self):
        return bool(self._by_kind)


def draw_id(truth, gid, drawers):
    """The cropped sprite (rows, w, h, xo, yo) for g1 id `gid`; (xo, yo) are the g1 offsets from the truth anchor."""
    uses = uses_of(truth, gid)
    drawer = drawers.get(uses[0].kind)
    if drawer is None:
        raise TruthError(f"g1 {gid}: no drawer registered for kind {uses[0].kind!r}")
    cropped = drawer(uses).crop()
    if cropped[1] == 0:
        raise TruthError(f"g1 {gid}: the {uses[0].kind} drawer returned an empty sprite")
    return cropped


def sprite_name(gid):
    return f"{SPRITE_PREFIX}{gid}"


def runs(ids):
    """Sorted ids split into runs of consecutive ids."""
    out = []
    for gid in sorted(ids):
        if out and out[-1][-1] + 1 == gid:
            out[-1].append(gid)
        else:
            out.append([gid])
    return out


def build(truth, drawers):
    """({sprite name: cropped sprite}, g1 manifest blocks) for every id of the truth: one image per id, and one block
    per run of consecutive ids, so the merged manifest keeps each slot where the paint code reads it."""
    ids = [int(gid) for gid in truth["g1"]]
    named = {sprite_name(gid): draw_id(truth, gid, drawers) for gid in sorted(ids)}
    ranges = [{"start": run[0], "sprites": [sprite_name(gid) for gid in run]} for run in runs(ids)]
    return named, ranges
