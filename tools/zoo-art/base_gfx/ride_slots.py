"""The carousel's ground slots (M22a, D-3211, D-3217): the mulch floor (g1 22134..22137), the rope fences
(22138..22141) and the plain station's entrance and exit (22664..22679, rct2.station.plain).

TrackPaint.h kFloorSpritesMulch {SE_SW, SW, SE, none}: a mulch bed over the tile at the ride's base, painted at
{0, 0, height}; the flagged screen-relative edges (SW is x = 32, SE is y = 32) get a timber edging board.
kFenceSpritesRope {NE, SE, SW, NW}: a rope fence on that tile edge (NE x = 0, SE y = 32, SW x = 32, NW y = 0), posts
and two ropes inside the box the paint code gives it (z 2..9 above the base, here from the ground up).

Paint.Entrance.cpp draws a station entrance or exit in two images per screen direction d: the back (+d) in the box
{2, 2, h} {28, 8, 30} rotated with d, which is always the tile's screen-far edge (y 2..10 for even d, x 2..10 for odd),
and the front (+d) from h + 30 over the whole tile, so a guest walking through sorts between them. The building is a
timber gateway: the back image is the far wall, the front image the near wall, the roof and, on the entrance, the
sign. The engine writes the ride's name over the front in yellow (ScrollingText kScrollPos2, a V around the tile's
near corner 32 above the base), so the sign is a dark green board block wrapped around that corner. The slots run
{preview, entrance back x4, entrance front x4, exit back x4, exit front x4} (StationObject.cpp): rct2.station.plain is
$LGX:images.dat[0] then $G1[22664..22679], so g1 22664 is entrance back 0 and the station has no glass or shelter.
"""
from . import palette, raster, solid

TILE = 32
FLOOR_SLOTS = (22134, 22135, 22136, 22137)
FLOOR_EDGES = (("SE", "SW"), ("SW",), ("SE",), ())
FENCE_SLOTS = (22138, 22139, 22140, 22141)
STATION_FIRST = 22664

FLOOR_DEPTH = 2.0          # the edging board reaches this far under the bed's top (z 0), as the stall planks
EDGING_TOP = 2.0           # the edging board stands this far above the bed
FLOOR_EDGING = {"SW": (30.5, 32, 0, 32), "SE": (0, 32, 30.5, 32)}   # world (x0, x1, y0, y1)

FENCE_EDGES = {"NE": ("y", 2.0), "SE": ("x", 30.0), "SW": ("y", 30.0), "NW": ("x", 2.0)}  # run axis, the other coord
FENCE_POST_TOP = 9.0
FENCE_ROPES = (4.0, 7.5)
FENCE_POSTS = (0.0, 15.5, 31.0)    # post starts along the edge, each 1 unit square

MULCH = palette.ramp((58, 36, 20), (78, 50, 28), (100, 64, 34), (124, 84, 44))
BOARD = palette.nearest_world((24, 64, 32))
BOARD_DARK = palette.nearest_world((16, 44, 22))
SIGN_BOARD = (BOARD, BOARD_DARK)
TRIM = solid.shades(10 + 12 * 2, 6, 8, 10)        # cream ramp 2 (sand) for trims and ropes
ROOF = solid.shades(10 + 12 * 5, 3, 5, 7)          # green ramp 5
ROPE = TRIM["y"][1]

WALL_NEAR, WALL_FAR = (22.0, 30.0), (2.0, 10.0)   # the wall's band across the passage
POST = 4.0
PANEL_TOP, BEAM = 13.0, (26.0, 30.0)
ROOF_Z = (30.0, 33.0)
SIGN_BOX = (5.0, 27.0)
SIGN_TOP = 52.0
SIGN_BASE = 33.0
EXIT_APEX = 41.0


def _floor(edges):
    sprite = raster.Sprite()

    def chips(sx, sy, _bary):
        return MULCH[min(len(MULCH) - 1, int(raster.hash2(sx, sy, 71) * len(MULCH) * 0.999))]

    top = [raster.project(x, y, 0) for x, y in ((0, 0), (TILE, 0), (TILE, TILE), (0, TILE))]
    sprite.fill_quad(top, chips)
    for edge in ("SE", "SW"):     # either order: the two boards meet at the near corner and share it
        if edge in edges:
            x0, x1, y0, y1 = FLOOR_EDGING[edge]
            solid.box(sprite, x0, x1, y0, y1, solid.flat(-FLOOR_DEPTH), solid.flat(EDGING_TOP), seed=73)
    return raster.align_x(sprite.crop(), 0)


def _fence(edge):
    axis, at = FENCE_EDGES[edge]
    sprite = raster.Sprite()

    def piece(u0, u1, z0, z1, shades, seed):
        if axis == "x":
            solid.box(sprite, u0, u1, at, at + 1, solid.flat(z0), solid.flat(z1), shades, seed)
        else:
            solid.box(sprite, at, at + 1, u0, u1, solid.flat(z0), solid.flat(z1), shades, seed)

    rope = {"x": (ROPE, ROPE), "y": (ROPE, ROPE), "top": (ROPE, ROPE)}
    for i, u in enumerate(FENCE_POSTS):
        piece(u, u + 1, 0, FENCE_POST_TOP, solid.WOOD, 80 + i)
        if i + 1 < len(FENCE_POSTS):
            for z in FENCE_ROPES:
                piece(u + 1, FENCE_POSTS[i + 1], z, z + 0.7, rope, 90)
    return sprite.crop()


def _wall(sprite, odd, band):
    """One side wall of the passage: posts at both ends, a low panel between them and a beam on top."""
    lo, hi = band

    def box(u0, u1, v0, v1, z0, z1, shades=solid.WOOD, seed=0):
        if odd:   # the passage runs along y, the walls along y at x in the band
            solid.box(sprite, v0, v1, u0, u1, solid.flat(z0), solid.flat(z1), shades, seed)
        else:
            solid.box(sprite, u0, u1, v0, v1, solid.flat(z0), solid.flat(z1), shades, seed)

    mid0, mid1 = lo + 2.0, hi - 2.0
    box(3.0, 3.0 + POST, lo + 1, hi - 1, 0, BEAM[0], seed=101)
    box(3.0 + POST, 29.0 - POST, mid0, mid1, 0, PANEL_TOP, seed=102)
    box(3.0 + POST, 29.0 - POST, mid0 - 0.5, mid1 + 0.5, PANEL_TOP, PANEL_TOP + 1.5, TRIM, seed=103)
    box(29.0 - POST, 29.0, lo + 1, hi - 1, 0, BEAM[0], seed=104)
    box(2.0, 30.0, lo, hi, BEAM[0], BEAM[1], seed=105)


def _back(direction):
    sprite = raster.Sprite()
    _wall(sprite, direction % 2 == 1, WALL_FAR)
    return sprite.crop()


def _front(direction, entrance):
    sprite = raster.Sprite()
    _wall(sprite, direction % 2 == 1, WALL_NEAR)
    solid.box(sprite, 1.0, 31.0, 1.0, 31.0, solid.flat(ROOF_Z[0]), solid.flat(ROOF_Z[1]), ROOF, seed=110)
    if entrance:
        lo, hi = SIGN_BOX
        board = {"x": (BOARD, BOARD), "y": (BOARD, BOARD), "top": TRIM["top"]}
        solid.box(sprite, lo, hi, lo, hi, solid.flat(SIGN_BASE), solid.flat(SIGN_TOP), board, seed=111)
        solid.box(sprite, lo - 1, hi + 1, lo - 1, hi + 1, solid.flat(SIGN_TOP), solid.flat(SIGN_TOP + 2), TRIM, seed=112)
    else:
        solid.pyramid(sprite, 4.0, 28.0, 4.0, 28.0, ROOF_Z[1], EXIT_APEX, ROOF, seed=113)
    return sprite.crop()


def images():
    """{sprite name: cropped sprite} for every slot."""
    out = {f"ride.floor.mulch.{i}": _floor(edges) for i, edges in enumerate(FLOOR_EDGES)}
    out.update({f"ride.fence.rope.{edge}": _fence(edge) for edge in FENCE_EDGES})
    for kind, entrance in (("entrance", True), ("exit", False)):
        for d in range(4):
            out[f"ride.station.{kind}.back.{d}"] = _back(d)
            out[f"ride.station.{kind}.front.{d}"] = _front(d, entrance)
    return out


def g1_ranges():
    """Manifest blocks: the floor and fences (22134..22141) and the plain station's 16 slots (22664..22679)."""
    station = [f"ride.station.{kind}.{part}.{d}" for kind in ("entrance", "exit") for part in ("back", "front")
               for d in range(4)]
    return [{"start": FLOOR_SLOTS[0],
             "sprites": [f"ride.floor.mulch.{i}" for i in range(4)] + [f"ride.fence.rope.{e}" for e in FENCE_EDGES]},
            {"start": STATION_FIRST, "sprites": station}]
