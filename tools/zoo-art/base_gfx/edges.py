"""Terrain edge sprites for rct2.terrain_edge.rock (image offsets 0..83) and the smoothing masks (M15, D-2511).

Paint.Surface.cpp paints, per image offset:
  0..9   bottom sides (ViewportSurfaceDrawTileSideBottom): +0..4 EDGE_BOTTOMLEFT, +5..9 EDGE_BOTTOMRIGHT, painted at
         (30,0) / (0,30) and z = curHeight * 16, one 16-z segment on the tile edge x = 32 / y = 32;
  10..19 water far sides (ViewportSurfaceDrawTileSideTop, isWater): +0..4 EDGE_TOPRIGHT on x = 0, +5..9 EDGE_TOPLEFT
         on y = 0, painted at (0,0);
  20..29 underground sides: as 0..9 (and the top sides from (-2,0) / (0,-2), the same face relative to the origin);
  30..35 the far-edge lines attached to a surface: +0..2 EDGE_TOPRIGHT, +3..5 EDGE_TOPLEFT, by incline
         (corner 2 lower, level, higher);
  36..83 tunnels (kTunnels imageOffset): +0/+1 back and front on EDGE_BOTTOMLEFT, +2/+3 on EDGE_BOTTOMRIGHT.
Within a group, +0 is a full segment; +1 / +2 a top filler (corner 1 / corner 2 the higher); +3 / +4 a bottom
filler where the neighbour in front is higher at corner 1 / corner 2 (image_offset 3 unless nCH2 >= nCH1).
Offsets 44..47, 76 and 78 are OpenRCT2's own LGX images; the object keeps them.
"""
import math

from . import palette, raster, terrain

Z_STEP = 16
# Palette ramp 17 (214..225), the warm grey-brown: faces turned left (lit less) sit two shades below faces turned
# right. Indices are picked from one ramp so no tinted neighbour (the green and teal ramps) creeps in (D-2511).
ROCK_LEFT = (215, 216, 217, 218, 219)
ROCK_RIGHT = (217, 218, 219, 220, 221)
UNDER = (214, 215, 216)
HOLE = (10, 214, 215)
LINE = 215

# face line -> (corner 1, corner 2) relative to the paint origin (see the module docstring)
LINES = {"x2": ((2, 0), (2, 32)), "y2": ((0, 2), (32, 2)), "x0": ((0, 0), (0, 32)), "y0": ((0, 0), (32, 0))}
# kind -> (bottom z at corner 1, at corner 2, top z at corner 1, at corner 2)
KINDS = {0: (0, 0, 16, 16), 1: (0, 0, 16, 0), 2: (0, 0, 0, 16), 3: (16, 0, 16, 16), 4: (0, 16, 16, 16)}
# group base offset -> (face line for +0..4, for +5..9, look)
GROUPS = {0: ("x2", "y2", "rock"), 10: ("x0", "y0", "rock"), 20: ("x2", "y2", "under")}
# kTunnels (Paint.Surface.cpp): image offset -> (height in z, opening shape). Doors (84+) are not in this object.
TUNNELS = {36: (32, "arch"), 40: (48, "arch"), 48: (48, "tall_arch"), 52: (64, "tall_arch"), 56: (64, "tall_arch"),
           60: (32, "square"), 64: (48, "square"), 68: (48, "square"), 72: (48, "tall_square"), 76: (32, "arch"),
           80: (32, "arch")}
LGX_OFFSETS = (44, 45, 46, 47, 76, 78)


def _uz(line, sx, sy):
    """Face-local (u along the edge from corner 1, z above the paint origin) of a pixel centre on `line`."""
    (x1, y1), _ = LINES[line]
    cx, cy = sx + 0.5, sy + 0.5
    if line[0] == "x":
        x, y = x1, cx + x1
        return y - y1, (x + y) / 2.0 - cy
    x, y = y1 - cx, y1
    return x - x1, (x + y) / 2.0 - cy


def _ramp(line, look):
    if look == "under":
        return UNDER
    return ROCK_LEFT if line[0] == "x" else ROCK_RIGHT


def _rock(line, look, z_base=0):
    """Rock strata: bands 4 z high that line up across stacked segments, broken by noise and a few dark cracks."""
    ramp = _ramp(line, look)

    def colour(sx, sy, _bary):
        u, z = _uz(line, sx, sy)
        return _strata(ramp, u, z + z_base)
    return colour


def _strata(ramp, u, z):
    band = int(math.floor(z / 4.0)) % 4
    noise = raster.hash2(int(math.floor(u)), int(math.floor(z)), 31 + band)
    level = (1, 2, 3, 2)[band]
    if noise < 0.06:
        level = 0
    elif noise > 0.9:
        level += 1
    return ramp[max(0, min(len(ramp) - 1, level))]


def _quad(line, b1, b2, t1, t2):
    (x1, y1), (x2, y2) = LINES[line]
    return [raster.project(x1, y1, b1), raster.project(x2, y2, b2), raster.project(x2, y2, t2),
            raster.project(x1, y1, t1)]


# face line -> screen x of its paint origin within the tile ((30,0), (0,30) or (0,0)); faces also painted from
# (-2,0) / (0,-2) land on the same residue modulo 8, so one alignment serves both (D-1817).
ANCHOR_X = {"x2": -30, "y2": 30, "x0": 0, "y0": 0}


def _finish(sprite, line=None):
    return raster.align_x(sprite.crop(), ANCHOR_X.get(line, 0))


def render_face(line, kind, look):
    sprite = raster.Sprite()
    sprite.fill_quad(_quad(line, *KINDS[kind]), _rock(line, look))
    return _finish(sprite, line)


def render_group(base, i):
    """Image offset base + i of a face group (0, 10, 20)."""
    first, second, look = GROUPS[base]
    return render_face(first if i < 5 else second, i % 5, look)


def render_line(half, incline):
    """30..35: the 1 px line under a far tile edge (TR: top -> right, TL: top -> left) at an incline."""
    dz = (incline - 1) * Z_STEP
    end = (0, 32) if half == 0 else (32, 0)
    (x0, y0), (x1, y1) = raster.project(0, 0, 0), raster.project(end[0], end[1], dz)
    sprite = raster.Sprite()
    for x in range(int(min(x0, x1)), int(max(x0, x1))):
        line_y = y0 + (y1 - y0) * (x + 0.5 + raster.SAMPLE_NUDGE[0] - x0) / (x1 - x0)
        y = math.floor(line_y - 0.5 - raster.SAMPLE_NUDGE[1]) + 1
        sprite.rect(x, y, x + 1, y + 1, LINE)
    return _finish(sprite)


def _opening(shape, height):
    """Is face-local (u, z) inside the tunnel mouth? The mouth is centred on the edge and leaves a rim of rock."""
    half_w = 9.0 if shape in ("arch", "square") else 10.0
    top = height - (7.0 if height <= 32 else 9.0)

    def inside(u, z):
        du = u - 16.0
        if abs(du) > half_w or z < 0 or z > top:
            return False
        if shape.endswith("square"):
            return True
        shoulder = top - half_w                    # a round head of radius half_w on straight jambs
        return z <= shoulder or du * du + (z - shoulder) ** 2 <= half_w * half_w
    return inside


def render_tunnel(image_offset, side, front):
    """A tunnel half: the dark mouth (back) or the rock around it (front), on EDGE_BOTTOMLEFT (side 0) or
    EDGE_BOTTOMRIGHT (side 2). The two halves of one side partition the face up to the tunnel's height."""
    height, shape = TUNNELS[image_offset]
    line = "x2" if side == 0 else "y2"
    inside = _opening(shape, height)
    rock = _rock(line, "rock")

    def colour(sx, sy, bary):
        u, z = _uz(line, sx, sy)
        if inside(u, z) == front:
            return None
        if not front:  # the mouth darkens toward its centre
            depth = abs(u - 16.0) < 5 and z < height - 14
            return HOLE[0 if depth else 1]
        if inside(u - 1.5, z) or inside(u + 1.5, z) or inside(u, z - 1.5):
            return ROCK_RIGHT[-1] if line[0] == "x" else ROCK_LEFT[-1]   # a pale rim around the mouth
        return rock(sx, sy, bary)

    sprite = raster.Sprite()
    sprite.fill_quad(_quad(line, 0, 0, height, height), colour)
    return _finish(sprite, line)


def rock_images():
    """{offset: sprite} for every rct2.terrain_edge.rock image offset this set fills (all but the LGX ones)."""
    out = {}
    for base in GROUPS:
        for i in range(10):
            out[base + i] = render_group(base, i)
    for half in range(2):
        for incline in range(3):
            out[30 + half * 3 + incline] = render_line(half, incline)
    for image_offset in TUNNELS:
        for side in (0, 2):
            out[image_offset + side] = render_tunnel(image_offset, side, front=False)
            out[image_offset + side + 1] = render_tunnel(image_offset, side, front=True)
    return {offset: sprite for offset, sprite in out.items() if offset not in LGX_OFFSETS}


def render_icon():
    """The edge object's dropdown icon (Land window, 47x36 flat button): a swatch of the rock face."""
    w, h = 45, 34
    rows = [[ROCK_LEFT[0] if x in (0, w - 1) or y in (0, h - 1) else _strata(ROCK_RIGHT, x, h - y) for x in range(w)]
            for y in range(h)]
    return rows, w, h, 1, 1


# --- smoothing masks: SPR_TERRAIN_EDGE_MASK_<edge> + slope image offset (Paint.Surface.h) ---------------------------
MASK_BASES = {"TR": 28883, "BR": 28902, "BL": 28921, "TL": 28940}
MASK_EDGES = {"TR": ("x", 0), "BR": ("y", 32), "BL": ("x", 32), "TL": ("y", 0)}
MASK_BAND = 8.0      # world units a neighbour's texture reaches into the tile
MASK_INDEX = 255     # the masked draw ANDs this with the pattern's index: 0xFF passes it unchanged


def render_mask(edge, offset):
    """A dithered band along `edge` of the tile at slope image `offset`, denser toward the edge (raw image)."""
    axis, at = MASK_EDGES[edge]
    corners = dict(zip(terrain.ORDER, terrain.SLOPE_HEIGHTS[terrain.OFFSET_TO_SLOPE[offset]]))
    vert = {n: (terrain.CORNERS[n][0], terrain.CORNERS[n][1], corners[n] * Z_STEP) for n in terrain.ORDER}
    sprite = raster.Sprite()
    for tri, _level in terrain.triangles(offset):
        v3 = [vert[n] for n in tri]

        def colour(sx, sy, bary, v3=v3):
            wx = sum(b * v[0] for b, v in zip(bary, v3))
            wy = sum(b * v[1] for b, v in zip(bary, v3))
            distance = abs((wx if axis == "x" else wy) - at)
            if distance >= MASK_BAND:
                return None
            keep = (1.0 - distance / MASK_BAND) ** 1.5
            return MASK_INDEX if raster.hash2(sx, sy, 97 + offset) < keep else None

        sprite.fill_tri([raster.project(*v) for v in v3], colour)
    rows, w, h, xo, yo = sprite.crop()
    return rows, w, h, xo, yo   # no x alignment: masks are only drawn at zoom 0
