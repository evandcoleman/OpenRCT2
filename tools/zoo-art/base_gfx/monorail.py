"""The monorail's g1 slots (M22b, D-3224, D-3225): a box beam, steel columns on sloped feet, and station base b.

Every image is drawn from the paint truth (docs/plans/2026-11-19-zoo-m22b-truth.md) in its view frame: the paint
offset is a view-frame point (track_kind.anchor_of), so each sprite's origin is the paint point and raster.project
draws it as the engine shows it. Fixed colours, no remap ranges (D-3208).

Track (Monorail.cpp 23231..23340, the D-3202 pieces): a concrete box beam BEAM_WIDTH wide whose top is the running
surface, zoo_common.RAIL_TOP_BELOW_PATH under the car's engine path, and BEAM_DEPTH deep, so on flat track its underside
is the track base. The beam follows the piece's own path (truth "paths") on the image's tile through the truth's
`ends`, runs on past them and is clipped at the tile's edges, so the images either side of a join stop on the same
line; a cut face on a near edge (facing the viewer) closes an unfinished line. Left and right quarter turns share
images (the left turn reuses the right turn's tables) but the engine's car paths for them differ by up to 4 px; the
beam follows the first piece of truth["pieces"] that uses the image (the left turn), and both cars run on its top
face. Up and down slopes share images too and their paths end a unit apart; each end takes the lower top.

Boxed supports (MetalSupports.cpp kSupportBasesAndBeams[boxed] = {3334, 3317}): g1 slots every ride with boxed metal
supports shares, drawn as generic green steel: 3317 + n - 1 is a column n units tall (3333 is the 16-unit column with
a joint collar, drawn every fourth segment), standing on its paint point; 3334 + k is the 6-unit foot for surface slope
offset k (kMetalSupportsSlopeImageOffsetMap), its sole on the land the truth records under the paint point.

Station base b (TrackPaint.cpp TrackPaintUtilDrawStationImpl): the concrete slab the beam rests on (SPR_STATION_BASE_
MEDIUM), timber platforms beside it (SPR_STATION_PLATFORM), the end platform's red signal (SPR_STATION_PLATFORM_END_
RED_LIGHT) and the back of that signal seen from the far end (SPR_STATION_LIGHT_BACK).
"""
import math
import os
import sys

from . import palette, raster, solid, track_kind

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import zoo_common  # noqa: E402

TILE = track_kind.TILE

# ---- dimensions (world units) --------------------------------------------------------------------------------------
BEAM_HALF = 4.0            # half the beam's width
BEAM_DEPTH = 8.0           # top (running surface) to underside
COLUMN_HALF = 2.0          # half a steel column's side
COLLAR_HALF = 2.75         # the joint collar on a 16-unit jointed column
COLLAR_DEPTH = 2.0
FOOT_HALF = 4.0            # half the foot's side
FOOT_HEIGHT = 6            # MetalSupports.cpp kMetalSupportBaseHeight: the column starts this far over the foot's paint z
PLATFORM_DEPTH = 2.0       # the deck's thickness under its top (the engine box's top, z + 1)
PLATFORM_LEG = 1.0         # side of a platform leg
SLAB_DEPTH = 2.0           # the station slab's thickness under the track base

# ---- engine tables --------------------------------------------------------------------------------------------------
COLUMN_FIRST = 3317        # kSupportBasesAndBeams[boxed].beamUncapped: 3317 + n - 1 is n units tall
COLUMN_JOINTED = 3333      # 3317 + 16: the 16-unit column with a joint (kMetalSupportJointInterval)
FOOT_FIRST, FOOT_COUNT = 3334, 19
PLATFORM = {22362: "x", 22363: "y"}                  # SPR_STATION_PLATFORM_SW_NE / _NW_SE: the deck's long axis
PLATFORM_RED_LIGHT = {22388: "x", 22389: "y"}        # SPR_STATION_PLATFORM_END_RED_LIGHT_*
LIGHT_BACK = {22384: "x", 22385: "y"}                # SPR_STATION_LIGHT_BACK_NE_SW / _NW_SE
STATION_BASE = {22428: "x", 22429: "y"}              # SPR_STATION_BASE_MEDIUM_SW_NE / _NW_SE

# ---- colours (fixed, D-3208) ---------------------------------------------------------------------------------------
CONCRETE = solid.shades(10 + 12 * 0, 5, 7, 9)        # cool grey ramp 0
SLAB = solid.shades(10 + 12 * 0, 3, 5, 7)
STEEL = solid.shades(10 + 12 * 5, 3, 5, 7)           # the carousel roof's green ramp 5
TRIM = solid.shades(10 + 12 * 2, 6, 8, 10)           # cream ramp 2, the carousel's trim
WOOD = solid.WOOD
LAMP_RED = palette.nearest((227, 7, 0))
HOUSING = 10 + 12 * 0 + 1

TOP_COLOURS = frozenset(CONCRETE["top"])             # the beam's running surface: what the track guards look for
DECK_COLOURS = frozenset(WOOD["top"])
SLAB_TOP_COLOURS = frozenset(SLAB["top"])


def column_height(gid):
    """Units tall of boxed column slot `gid`, or None when it is not one."""
    if gid == COLUMN_JOINTED:
        return 16
    return gid - COLUMN_FIRST + 1 if COLUMN_FIRST <= gid < COLUMN_JOINTED else None


def is_foot(gid):
    return FOOT_FIRST <= gid < FOOT_FIRST + FOOT_COUNT


# ---- the land under a support ---------------------------------------------------------------------------------------
VIEW_CORNERS = ((0, 0), (0, TILE), (TILE, TILE), (TILE, 0))   # the truth's surface order: top, right, bottom, left


def corner_heights(use):
    """The land height at each view-frame tile corner (top, right, bottom, left), relative to the paint point's z.
    From the truth's screen points: sy = (x + y) / 2 - z relative to the anchor, floored as the engine does."""
    px, py, _pz = use.paint
    return tuple((cx + cy) // 2 - (px + py) // 2 - sy for (cx, cy), (_sx, sy) in zip(VIEW_CORNERS, use.surface))


def _plane(a, b, c):
    """z(x, y) of the plane through three (x, y, z) points."""
    (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) = a, b, c
    det = (x2 - x1) * (y3 - y1) - (x3 - x1) * (y2 - y1)
    gx = ((z2 - z1) * (y3 - y1) - (z3 - z1) * (y2 - y1)) / det
    gy = ((x2 - x1) * (z3 - z1) - (x3 - x1) * (z2 - z1)) / det
    return lambda x, y: z1 + gx * (x - x1) + gy * (y - y1)


def land(heights):
    """z(x, y) over the tile in the view frame from the corner heights (top, right, bottom, left). A tile whose
    corners are not coplanar folds along the diagonal whose two corners are level (the lower one for a valley)."""
    top, right, bottom, left = heights
    t, r, b, lf = ((0, 0, top), (0, TILE, right), (TILE, TILE, bottom), (TILE, 0, left))
    if top + bottom == left + right:
        return _plane(t, lf, r)
    across = right == left                     # the right-left diagonal (x + y = 32) is level
    along = top == bottom                      # the top-bottom diagonal (x = y) is level
    if across and (not along or right <= top):
        near, far = _plane(t, r, lf), _plane(b, r, lf)
        return lambda x, y: near(x, y) if x + y < TILE else far(x, y)
    if along:
        upper, lower = _plane(t, b, lf), _plane(t, b, r)
        return lambda x, y: upper(x, y) if x > y else lower(x, y)
    raise track_kind.TruthError(f"land corners {heights} are no surface slope")


def land_under(use):
    """z(x, y) of the land relative to the paint point, x and y relative to it in the view frame."""
    px, py, _pz = use.paint
    z = land(corner_heights(use))
    return lambda x, y: z(px + x, py + y)


FOOTPRINT_SAMPLES = tuple((x, y) for x in (-FOOT_HALF, 0.0, FOOT_HALF) for y in (-FOOT_HALF, 0.0, FOOT_HALF))


def foot_agreement(use):
    """What every use of one foot slot must share: the land under its footprint, relative to the paint point."""
    z = land_under(use)
    return ("foot",) + tuple(round(z(x, y) * 2) for x, y in FOOTPRINT_SAMPLES)


# ---- the beam's path on a tile --------------------------------------------------------------------------------------

def canonical_use(truth, uses):
    """The use an image's beam follows: the first piece in truth["pieces"] order (then direction, rotation)."""
    order = {name: i for i, name in enumerate(truth["pieces"])}
    return min(uses, key=lambda u: (order.get(u.piece, len(order)), u.direction, u.rotation, u.sequence))


def _param(path, ox, oy, point):
    """Where a tile-local point sits along the path, as a fractional point index (negative before the first point,
    past the last after it): the nearest segment, extrapolated at the path's ends."""
    best = None
    for i in range(len(path) - 1):
        (x0, y0), (x1, y1) = (path[i][0] - ox, path[i][1] - oy), (path[i + 1][0] - ox, path[i + 1][1] - oy)
        dx, dy = x1 - x0, y1 - y0
        length2 = dx * dx + dy * dy or 1
        t = ((point[0] - x0) * dx + (point[1] - y0) * dy) / length2
        low = -math.inf if i == 0 else 0.0                  # extrapolate before the first point
        high = math.inf if i == len(path) - 2 else 1.0      # and after the last
        t = min(max(t, low), high)
        cx, cy = x0 + t * dx, y0 + t * dy
        d = (cx - point[0]) ** 2 + (cy - point[1]) ** 2
        if best is None or d < best[0]:
            best = (d, i + t)
    return best[1]


def _direction(path, s):
    """The path's xy direction at fractional index s, smoothed over the points either side (unit vector)."""
    n = len(path)
    i = min(max(int(math.floor(s)), 0), n - 1)
    a, b = path[max(i - 1, 0)], path[min(i + 2, n - 1)]
    dx, dy = b[0] - a[0], b[1] - a[1]
    length = math.hypot(dx, dy) or 1.0
    return dx / length, dy / length


def beam_sections(truth, use):
    """The beam's centreline on the use's tile, end to end, as (x, y, z_top, nx, ny) in the view frame relative to the
    paint point: the path points on the tile and the truth's ends, in path order; (nx, ny) is the unit normal."""
    placed = track_kind.locate(truth, use)
    if placed is None:
        raise track_kind.TruthError(f"{use.piece}/{use.direction}/{use.sequence}@{use.rotation}: no tile of the path "
                                    "projects onto the use's rail")
    path, (ox, oy) = placed
    points = [(i, (x - ox, y - oy, z)) for i, (x, y, z, *_) in enumerate(path)
              if 0 <= x - ox < TILE and 0 <= y - oy < TILE]
    ends = [(_param(path, ox, oy, e), e) for e in track_kind.edge_crossings(path, (ox, oy))]
    px, py, pz = use.paint
    out = []
    ordered = []
    for s, point in sorted(points + ends, key=lambda item: item[0]):
        if ordered and ordered[-1][1][:2] == point[:2]:
            # an end on a path point (a piece's last point lies on its tile edge): keep one section, the end's
            if (s, point) in ends:
                ordered[-1] = (s, point)
            continue
        ordered.append((s, point))
    for s, (x, y, z) in ordered:
        dx, dy = _direction(path, s)
        vx, vy = track_kind.to_view(use.rotation, x, y)
        nx, ny = track_kind.rotate_xy(-dy, dx, use.rotation)
        out.append((vx - px, vy - py, z - zoo_common.RAIL_TOP_BELOW_PATH - pz, nx, ny))
    return out


def view_ends(truth, use):
    """The use's tile ends in the view frame relative to its paint point, as (x, y, z_top)."""
    path, (ox, oy) = track_kind.locate(truth, use)
    px, py, pz = use.paint
    out = []
    for x, y, z in track_kind.edge_crossings(path, (ox, oy)):
        vx, vy = track_kind.to_view(use.rotation, x, y)
        out.append((vx - px, vy - py, z - zoo_common.RAIL_TOP_BELOW_PATH - pz))
    return out


def image_sections(truth, uses):
    """The beam of an image: the canonical use's sections, each end lowered to the lowest top any use of the image
    has at that end (up and down slopes share images and their paths end a unit apart; the higher end then lies on
    the top face instead of over its edge)."""
    use = canonical_use(truth, uses)
    sections = beam_sections(truth, use)
    others = [e for u in uses for e in view_ends(truth, u)]
    x0, x1, y0, y1 = tile_box(use)
    out = []
    for x, y, z, nx, ny in sections:
        on_edge = min(abs(x - x0), abs(x - x1), abs(y - y0), abs(y - y1)) < 1e-6
        if on_edge:
            z = min([z] + [ez for ex, ey, ez in others if math.hypot(ex - x, ey - y) <= BEAM_HALF])
        out.append((x, y, z, nx, ny))
    return use, out


def _visible_side(nx, ny):
    """The shade pair of a side face with outward normal (nx, ny), or None when it faces away (raster.project's view
    looks along -x -y)."""
    if nx + ny <= 1e-9:
        return None
    return "x" if nx > ny else "y"


EXTEND = BEAM_HALF + 2.0    # how far the beam runs past each end before the tile clips it


def tile_box(use):
    """The use's tile in the view frame relative to the paint point: (x0, x1, y0, y1)."""
    px, py, _pz = use.paint
    return (-px, TILE - px, -py, TILE - py)


def extended(sections):
    """`sections` with one more past each end, EXTEND along the path's direction there, so the clip at the tile edge
    (not a cut square to the path) ends the beam: both images either side of a join stop on the same edge line."""
    def past(end, inner):
        x, y, z, nx, ny = end
        tx, ty = ny, -nx                                       # the path direction, either way round
        if tx * (x - inner[0]) + ty * (y - inner[1]) < 0:
            tx, ty = -tx, -ty
        run = math.hypot(x - inner[0], y - inner[1]) or 1.0
        slope = (z - inner[2]) / run
        return (x + EXTEND * tx, y + EXTEND * ty, z + EXTEND * slope, nx, ny)
    return [past(sections[0], sections[1])] + list(sections) + [past(sections[-1], sections[-2])]


def clip(polygon, box):
    """A 3D polygon [(x, y, z)] clipped to the box x0 <= x <= x1, y0 <= y <= y1 (z interpolated)."""
    x0, x1, y0, y1 = box
    for axis, bound, keep_above in ((0, x0, True), (0, x1, False), (1, y0, True), (1, y1, False)):
        if not polygon:
            break
        out = []
        for i, a in enumerate(polygon):
            b = polygon[(i + 1) % len(polygon)]
            a_in = a[axis] >= bound if keep_above else a[axis] <= bound
            b_in = b[axis] >= bound if keep_above else b[axis] <= bound
            if a_in:
                out.append(a)
            if a_in != b_in:
                t = (bound - a[axis]) / (b[axis] - a[axis])
                out.append(tuple(a[k] + t * (b[k] - a[k]) for k in range(3)))
        polygon = out
    return polygon


def fill(sprite, polygon, colour):
    points = [raster.project(*p) for p in polygon]
    for k in range(1, len(points) - 1):
        sprite.fill_tri([points[0], points[k], points[k + 1]], colour)


def beam_faces(sections, box):
    """[(depth, kind, shade, polygon)] of the beam through `sections` clipped to `box`: the visible sides, the top
    (kind "top") and the cut faces on the box's near edges (x1 and y1), which face the viewer."""
    faces = []
    tops = []
    sections = extended(sections)
    for (ax, ay, az, anx, any_), (bx, by, bz, bnx, bny) in zip(sections, sections[1:]):
        depth = (ax + bx + ay + by) / 4.0
        edge = {sign: ((ax + sign * BEAM_HALF * anx, ay + sign * BEAM_HALF * any_),
                       (bx + sign * BEAM_HALF * bnx, by + sign * BEAM_HALF * bny)) for sign in (1.0, -1.0)}
        for sign in (1.0, -1.0):
            shade = _visible_side(sign * (anx + bnx), sign * (any_ + bny))
            if shade is None:
                continue
            p, q = edge[sign]
            side = clip([(p[0], p[1], az - BEAM_DEPTH), (q[0], q[1], bz - BEAM_DEPTH), (q[0], q[1], bz),
                         (p[0], p[1], az)], box)
            if side:
                faces.append((depth, "side", shade, side))
        (lp, lq), (rp, rq) = edge[1.0], edge[-1.0]
        top = clip([(lp[0], lp[1], az), (lq[0], lq[1], bz), (rq[0], rq[1], bz), (rp[0], rp[1], az)], box)
        if top:
            faces.append((depth, "top", "top", top))
            tops.extend(top)
    x0, x1, y0, y1 = box
    for axis, bound, shade in ((0, x1, "x"), (1, y1, "y")):
        on_edge = sorted((p[1 - axis], p[2]) for p in tops if abs(p[axis] - bound) < 1e-6)
        if len(on_edge) < 2 or on_edge[-1][0] - on_edge[0][0] < 1e-6:
            continue
        (a, za), (b, zb) = on_edge[0], on_edge[-1]
        point = (lambda along, z: (bound, along, z)) if axis == 0 else (lambda along, z: (along, bound, z))
        cap = [point(a, za - BEAM_DEPTH), point(b, zb - BEAM_DEPTH), point(b, zb), point(a, za)]
        faces.append((x1 + y1, "cap", shade, cap))
    return sorted(faces, key=lambda f: f[0])


def draw_beam(sprite, sections, box, shades=CONCRETE):
    """The box beam through `sections`, clipped to the tile `box`, far faces first."""
    for _depth, kind, shade, polygon in beam_faces(sections, box):
        fill(sprite, polygon, shades[shade][0 if kind == "cap" else 1])


# ---- drawers --------------------------------------------------------------------------------------------------------

def draw_column(height):
    sprite = raster.Sprite()
    solid.box(sprite, -COLUMN_HALF, COLUMN_HALF, -COLUMN_HALF, COLUMN_HALF, solid.flat(0), solid.flat(height),
              STEEL, seed=41)
    if height == 16:
        solid.box(sprite, -COLLAR_HALF, COLLAR_HALF, -COLLAR_HALF, COLLAR_HALF, solid.flat(height - COLLAR_DEPTH),
                  solid.flat(height), STEEL, seed=43)
    return sprite


def draw_foot(use):
    """A square foot from the land up to FOOT_HEIGHT, its sole following the land (split at any fold)."""
    sprite = raster.Sprite()
    z = land_under(use)
    steps = 16
    h = FOOT_HALF
    faces = (("x", [(h, -h + 2 * h * i / steps) for i in range(steps + 1)]),      # the +x face, along y
             ("y", [(-h + 2 * h * i / steps, h) for i in range(steps + 1)]))      # the +y face, along x
    for shade, edge in faces:
        for (x0, y0), (x1, y1) in zip(edge, edge[1:]):
            sprite.fill_quad([raster.project(x0, y0, z(x0, y0)), raster.project(x1, y1, z(x1, y1)),
                              raster.project(x1, y1, FOOT_HEIGHT), raster.project(x0, y0, FOOT_HEIGHT)],
                             STEEL[shade][0])
    top = [raster.project(x, y, FOOT_HEIGHT) for x, y in ((-h, -h), (h, -h), (h, h), (-h, h))]
    sprite.fill_quad(top, STEEL["top"][0])
    solid.box(sprite, -COLUMN_HALF, COLUMN_HALF, -COLUMN_HALF, COLUMN_HALF, solid.flat(FOOT_HEIGHT - 2),
              solid.flat(FOOT_HEIGHT), STEEL, seed=47)
    return sprite


def _deck(sprite, axis):
    """A timber deck over the engine box {32, 8, 1} (or {8, 32, 1}) from the paint point, top at z + 1, on legs down
    to the station slab (the track base, 5 under the paint point)."""
    lx, ly = (TILE, 8.0) if axis == "x" else (8.0, TILE)
    top = 1.0
    for along in (1.0, TILE / 2.0, TILE - 2.0):
        for across in (1.0, 6.0):
            x, y = (along, across) if axis == "x" else (across, along)
            solid.box(sprite, x, x + PLATFORM_LEG, y, y + PLATFORM_LEG, solid.flat(-5.0), solid.flat(top - PLATFORM_DEPTH),
                      STEEL, seed=51)
    solid.box(sprite, 0, lx, 0, ly, solid.flat(top - PLATFORM_DEPTH), solid.flat(top), WOOD, seed=53)
    return top


def _signal(sprite, x, y, z0, lamp):
    """A signal post at (x, y) from z0: a green steel post and a dark housing, its lamp red when seen from the front."""
    solid.box(sprite, x - 0.5, x + 0.5, y - 0.5, y + 0.5, solid.flat(z0), solid.flat(z0 + 9.0), STEEL, seed=55)
    solid.box(sprite, x - 1.0, x + 1.0, y - 1.0, y + 1.0, solid.flat(z0 + 9.0), solid.flat(z0 + 13.0),
              {"x": (HOUSING, HOUSING), "y": (HOUSING, HOUSING), "top": (HOUSING + 1, HOUSING + 1)})
    if lamp:
        sprite.fill_quad([raster.project(x + 1.0, y - 0.6, z0 + 10.0), raster.project(x + 1.0, y + 0.6, z0 + 10.0),
                          raster.project(x + 1.0, y + 0.6, z0 + 12.0), raster.project(x + 1.0, y - 0.6, z0 + 12.0)],
                         LAMP_RED)


def draw_station(gid, use):
    sprite = raster.Sprite()
    if gid in STATION_BASE:
        axis = STATION_BASE[gid]
        x0, x1, y0, y1 = (0, TILE, 2, TILE - 2) if axis == "x" else (2, TILE - 2, 0, TILE)
        # the slab's top is the track base (the paint point is 2 under it), where the beam's underside rests
        solid.box(sprite, x0, x1, y0, y1, solid.flat(2.0 - SLAB_DEPTH), solid.flat(2.0), SLAB, seed=57)
    elif gid in PLATFORM:
        _deck(sprite, PLATFORM[gid])
    elif gid in PLATFORM_RED_LIGHT:
        axis = PLATFORM_RED_LIGHT[gid]
        top = _deck(sprite, axis)
        # the train leaves toward -x (or -y) in this view: the signal stands at that end of the platform
        x, y = (1.5, 4.0) if axis == "x" else (4.0, 1.5)
        _signal(sprite, x, y, top, lamp=True)
    elif gid in LIGHT_BACK:
        # the signal at the far (+x or +y) end, seen from behind: box {1, 8, 7} at (31, 0..23, deck top + 1)
        axis = LIGHT_BACK[gid]
        x, y = (0.5, 4.0) if axis == "x" else (4.0, 0.5)
        _signal(sprite, x, y, -1.0, lamp=False)
    else:
        raise track_kind.TruthError(f"g1 {gid}: no station image is drawn for this slot")
    return sprite


def drawers(truth):
    """The track, support and station drawers for the monorail's paint truth. Entrance slots are the plain station's,
    already drawn by ride_slots (D-3217), so no drawer is registered for them."""
    registry = track_kind.Drawers()

    @registry.register("track", agree=lambda u: u.kind)
    def track(uses):
        sprite = raster.Sprite()
        use, sections = image_sections(truth, uses)
        draw_beam(sprite, sections, tile_box(use))
        return sprite

    @registry.register("support", agree=lambda u: u.kind)
    def support(uses):
        gid = uses[0].slot
        height = column_height(gid)
        if height is not None:
            return draw_column(height)
        if is_foot(gid):
            keys = {foot_agreement(u) for u in uses}
            if len(keys) != 1:
                raise track_kind.TruthError(f"g1 {gid}: the foot's uses stand on different land")
            return draw_foot(uses[0])
        raise track_kind.TruthError(f"g1 {gid}: not a boxed support slot")

    @registry.register("station", agree=lambda u: u.kind)
    def station(uses):
        return draw_station(uses[0].slot, uses[0])

    return registry
