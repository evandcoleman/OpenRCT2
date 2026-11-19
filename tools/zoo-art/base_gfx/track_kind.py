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
import math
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


# The tile corner session.SpritePosition names in each view rotation (Paint.TileElement.cpp): the corner at the top of
# the screen. Every image offset is projected from it, so it is the origin of every anchor-relative point.
VIEW_TOP_CORNER = ((0, 0), (TILE, 0), (TILE, TILE), (0, TILE))


def tile_screen(rotation, x, y, z):
    """Screen offset of the point (x, y, z), in the tile's own units, from the screen position of the tile's origin at
    the track base: Translate3DTo2DWithZ (rotate, then (ry - rx, (rx + ry) >> 1 - z)). The tile origin is a multiple
    of 32, so its own x + y is even and the floor only ever acts on the point's part."""
    rx, ry = rotate_xy(x, y, rotation)
    return (ry - rx, ((rx + ry) >> 1) - z)


def sprite_screen(rotation, x, y, z):
    """Screen offset of the point (x, y, z), in the tile's own world units, from the screen position of the tile's
    view-top corner (session.SpritePosition) at the track base."""
    cx, cy = VIEW_TOP_CORNER[rotation & 3]
    px, py = tile_screen(rotation, x, y, z)
    ox, oy = tile_screen(rotation, cx, cy, 0)
    return (px - ox, py - oy)


def to_view(rotation, x, y):
    """A point in the tile's own world units, in the view frame: the frame paint offsets are given in (x and y as in
    view rotation 0, from the view-top corner), so the tile is [0, 32] x [0, 32] and raster.project draws it."""
    cx, cy = VIEW_TOP_CORNER[rotation & 3]
    return rotate_xy(x - cx, y - cy, rotation)


def anchor_of(use, rotation):
    """The image anchor of a use's paint point, relative to the tile's view-top corner (session.SpritePosition) at the
    track base. CreateNormalPaintStruct rotates the offset by DirectionFlipXAxis and Translate3DTo2DWithZ rotates it
    back, so the result does not depend on the view rotation: the paint offset is a view-frame point."""
    x, y, z = use["paint"]
    fx, fy = rotate_xy(x, y, flip_x_axis(rotation))
    return tile_screen(rotation, fx, fy, z)


def project_points(points, rotation, anchor, tile_offset=(0, 0)):
    """World points (x, y, z) of a piece, as screen points relative to `anchor`. `tile_offset` is the origin of the
    tile in the piece's coordinates (a multiple of 32; (0, 0) for the origin tile)."""
    ox, oy = tile_offset
    out = []
    for x, y, z in points:
        sx, sy = sprite_screen(rotation, x - ox, y - oy, z)
        out.append((sx - anchor[0], sy - anchor[1]))
    return out


def points_on_tile(path, tile_offset):
    """The path points inside the tile at `tile_offset`, in path order, as (x, y, z) in the tile's own units."""
    ox, oy = tile_offset
    return [(x - ox, y - oy, z) for x, y, z, *_ in path if 0 <= x - ox < TILE and 0 <= y - oy < TILE]


EDGE_REACH = 3          # ZooOpenTrackCoverageTests kEdgeReach
EDGE_MIDPOINTS = ((16, 0), (32, 16), (16, 32), (0, 16))


def _half_up(v):
    return math.floor(v + 0.5)


def edge_crossings(path, tile_offset):
    """Where the path meets the edges of the tile at `tile_offset`, as (x, y, z) in the tile's own units, by the
    harness's rule: first each edge midpoint some path point stands within EDGE_REACH of (at the nearest point's z; a
    piece starts and ends on midpoints), then every other crossing, interpolated between the two path points either
    side and rounded half up (a turn's joins between its own tiles)."""
    ox, oy = tile_offset
    ends, mids, seen = [], [], []
    for mx, my in EDGE_MIDPOINTS:
        best, nearest = EDGE_REACH * EDGE_REACH + 1, None
        for x, y, z, *_ in path:
            d = (x - ox - mx) ** 2 + (y - oy - my) ** 2
            if d < best:
                best, nearest = d, z
        if nearest is not None:
            ends.append((mx, my, nearest))
            mids.append((mx, my))
    for (x0, y0, z0, *_), (x1, y1, z1, *_) in zip(path, path[1:]):
        (ax, ay), (bx, by) = (x0 - ox, y0 - oy), (x1 - ox, y1 - oy)
        for axis, edge in ((0, 0), (0, TILE), (1, 0), (1, TILE)):
            ea, eb = ((ax, bx) if axis == 0 else (ay, by))
            ea, eb = ea - edge, eb - edge
            if ea * eb > 0 or ea == eb:
                continue
            t = ea / (ea - eb)
            x, y = ax + t * (bx - ax), ay + t * (by - ay)
            if not 0 <= (y if axis == 0 else x) <= TILE:
                continue
            ix, iy = _half_up(x), _half_up(y)
            if any((ix - mx) ** 2 + (iy - my) ** 2 <= EDGE_REACH * EDGE_REACH for mx, my in mids) or (ix, iy) in seen:
                continue
            seen.append((ix, iy))
            ends.append((ix, iy, _half_up(z0 + t * (z1 - z0))))
    return ends


# world corners of a tile in the order (0,0), (32,0), (32,32), (0,32)
_CORNERS = ((0, 0), (TILE, 0), (TILE, TILE), (0, TILE))


def surface_corners(rotation, heights, anchor):
    """The four land corners of a tile in screen order (top, right, bottom, left), relative to `anchor`.
    `heights` are the corner z values in world order (0,0), (32,0), (32,32), (0,32)."""
    flat = [rotate_xy(x, y, rotation) for x, y in _CORNERS]
    sums = [rx + ry for rx, ry in flat]
    spans = [ry - rx for rx, ry in flat]
    order = (sums.index(min(sums)), spans.index(max(spans)), sums.index(max(sums)), spans.index(min(spans)))
    return [(sprite_screen(rotation, *_CORNERS[i], heights[i])[0] - anchor[0],
             sprite_screen(rotation, *_CORNERS[i], heights[i])[1] - anchor[1]) for i in order]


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
    paint: tuple
    anchor: tuple
    rail: tuple
    ends: tuple
    surface: tuple
    bbox: tuple
    land_steps: int
    slope: int
    slot: int = None           # the g1 id the use paints (set by uses_of)
    bbox_offset: tuple = ()    # the paint box as the painter gave it (tile-relative, z relative to the track base)
    bbox_length: tuple = ()

    @property
    def geometry(self):
        """What a drawing depends on: two uses of one id must agree on this."""
        return (self.kind, self.rail, self.ends, self.surface, self.bbox, self.land_steps, self.slope)


def _points(raw):
    return tuple((int(p[0]), int(p[1])) for p in raw)


def _use(raw):
    try:
        return Use(kind=raw["kind"], piece=raw["piece"], direction=raw["direction"], sequence=raw["sequence"],
                   rotation=raw["rotation"], paint=tuple(raw["paint"]), anchor=tuple(raw["anchor"]), rail=_points(raw["rail"]),
                   ends=_points(raw["ends"]), surface=_points(raw["surface"]), bbox=_paint_box_screen(raw),
                   land_steps=raw.get("landSteps", 0), slope=raw.get("slope", 0),
                   bbox_offset=tuple(raw["boundOffset"]), bbox_length=tuple(raw["boundLength"]))
    except (KeyError, TypeError, IndexError) as error:
        raise TruthError(f"a use lacks or garbles {error}") from error


use_of = _use


def locate(truth, use):
    """(path, tile offset) of a use: the piece's engine path and the offset of the use's tile in it, found as the tile
    whose path points project exactly onto the use's rail; None when no tile does (or the use has no rail)."""
    path = truth["paths"].get(f"{use.piece}/{use.direction}")
    if not path or not use.rail:
        return None
    tiles = sorted({(math.floor(x / TILE) * TILE, math.floor(y / TILE) * TILE) for x, y, *_ in path})
    for offset in tiles:
        if tuple(project_points(points_on_tile(path, offset), use.rotation, use.anchor)) == use.rail:
            return path, offset
    return None


def load_truth(path):
    with open(path, encoding="utf-8") as handle:
        truth = json.load(handle)
    if "g1" not in truth:
        raise TruthError(f"{path}: no g1 table")
    return truth


def strict_geometry(use):
    """The default agreement key: every anchor-relative point the truth records."""
    return use.geometry


def uses_of(truth, gid, agree=strict_geometry):
    """Every use of g1 id `gid`, as `Use`s. They must agree on `agree(use)` (by default every anchor-relative point),
    or TruthError: an id whose uses need different pixels cannot be one image."""
    raw = truth["g1"].get(str(gid), [])
    if not raw:
        raise TruthError(f"g1 {gid}: the truth records no use")
    uses = tuple(_use(r)._replace(slot=int(gid)) for r in raw)
    first = agree(uses[0])
    for other in uses[1:]:
        if agree(other) != first:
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
        self._agree = {}

    def register(self, kind, agree=strict_geometry) -> Callable:
        """`agree(use)` is what the uses of one id must share for one image to serve them all."""
        def add(fn):
            self._by_kind[kind] = fn
            self._agree[kind] = agree
            return fn
        return add

    def get(self, kind):
        return self._by_kind.get(kind)

    def agreement(self, kind):
        return self._agree.get(kind, strict_geometry)

    def kinds(self):
        return frozenset(self._by_kind)

    def __bool__(self):
        return bool(self._by_kind)


def draw_id(truth, gid, drawers):
    """The cropped sprite (rows, w, h, xo, yo) for g1 id `gid`; (xo, yo) are the g1 offsets from the truth anchor."""
    raws = truth["g1"].get(str(gid)) or [{}]
    kind = raws[0].get("kind")
    drawer = drawers.get(kind)
    if drawer is None:
        raise TruthError(f"g1 {gid}: no drawer registered for kind {kind!r}")
    uses = uses_of(truth, gid, drawers.agreement(kind))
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


def build(truth, drawers, drawn_elsewhere=frozenset()):
    """({sprite name: cropped sprite}, g1 manifest blocks) for every id of the truth: one image per id, and one block
    per run of consecutive ids, so the merged manifest keeps each slot where the paint code reads it. Ids of a kind in
    `drawn_elsewhere` are left out (another generator owns those slots); any other id without a drawer is refused."""
    ids = [int(gid) for gid, raws in truth["g1"].items() if not (raws and raws[0].get("kind") in drawn_elsewhere)]
    named = {sprite_name(gid): draw_id(truth, gid, drawers) for gid in sorted(ids)}
    ranges = [{"start": run[0], "sprites": [sprite_name(gid) for gid in run]} for run in runs(ids)]
    return named, ranges
