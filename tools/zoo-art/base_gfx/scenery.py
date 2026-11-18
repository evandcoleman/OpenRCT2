"""Walls, the park boundary fence, the park entrance and the burger bar (M15 step 7, D-2515).

Every piece is placed from its paint call (see test_scenery_gfx.py for the ground truth each one is checked against):
  * walls (rct2.scenery_wall.wfw1 / .wpf, 6 images): 0 / 1 flat along x / y; 2 / 4 along x rising to the x = 0 /
    x = 32 end; 3 / 5 along y rising to y = 0 / y = 32. Height 2 (16 z).
  * the boundary fence (g1 22872..22877, SPR_TERRAIN_BOUNDARY_FENCES_1..6): 1 / 2 flat along x / y; 3 / 5 along x
    rising to x = 0 / 32; 4 / 6 along y rising to y = 0 / 32. Low, 10 z.
  * the park entrance (rct2.park_entrance.pkent1): direction * 3 + 0 the lintel and name board over the path
    (painted from z 32), + 1 / + 2 the gatehouses on the tiles either side.
  * the burger bar (rct2.ride.burgb): 0..2 the ride preview, 3..6 the stall by direction.
Materials stay with the M10 zoo look: timber in palette ramp 17, thatch in ramp 2, the player's colour (primary
remap) only where the object takes one.
"""
from . import palette, raster, solid

Z_STEP = 16
TIMBER = solid.WOOD
DARK_TIMBER = solid.shades(214, 0, 2, 4)
THATCH = solid.shades(34, 4, 6, 8)
REMAP = {"x": (245, 246), "y": (248, 249), "top": (250, 251)}       # primary remap 243..254
WIRE = {"x": (13, 13), "y": (15, 15), "top": (16, 16)}               # ramp 0 greys
BOARD = solid.shades(34, 8, 9, 10)
RED = solid.shades(58, 4, 6, 7)
BUN = solid.shades(34, 4, 6, 7)          # golden bun: ramp 2
PATTY = solid.shades(214, 0, 1, 2)
LETTUCE = solid.shades(70, 5, 7, 8)      # ramp 5 greens
CHEESE = solid.shades(34, 8, 9, 10)      # ramp 2, paler than the bun
OPENING = 10

# fence style -> (post spacing, post top, rail bands [(z0, z1, shades)], post shades, post half width, rail half)
STYLES = {
    "wfw1": (8.0, 15.0, [(3.0, 6.0, REMAP), (8.0, 11.0, REMAP), (12.5, 14.5, REMAP)], DARK_TIMBER, 0.75, 0.4),
    "wpf": (16.0, 15.0, [(4.0, 5.0, WIRE), (8.0, 9.0, WIRE), (12.0, 13.0, WIRE)], TIMBER, 0.6, 0.2),   # 1 z: a wire never breaks
    "boundary": (16.0, 9.5, [(4.0, 5.5, TIMBER), (7.5, 9.0, TIMBER)], DARK_TIMBER, 0.6, 0.45),
}


def _along(axis, u0, u1, v0, v1):
    return (v0, v1, u0, u1) if axis == "y" else (u0, u1, v0, v1)


def fence(axis, a, b, base, style):
    """Posts every `spacing` (and at both ends) with rails between, standing on base(u) along the line."""
    spacing, post_top, bands, post_shades, post_half, rail_half = STYLES[style]
    sprite = raster.Sprite()

    def on_line(dz):
        return lambda x, y: base(y if axis == "y" else x) + dz

    for z0, z1, shades in bands:
        solid.box(sprite, *_along(axis, a, b, -rail_half, rail_half), on_line(z0), on_line(z1), shades, seed=31)
    count = max(1, int(round((b - a) / spacing)))
    for k in range(count + 1):
        u = a + (b - a) * k / count
        u0, u1 = max(a, u - post_half), min(b, u + post_half)
        solid.box(sprite, *_along(axis, u0, u1, -post_half, post_half), on_line(0.0),   # the foot follows the slope
                  solid.flat(base(u) + post_top), post_shades, seed=33)
    return sprite.crop()


def rise(a, b, high):
    return lambda u: Z_STEP * (1 - abs(u - high) / float(b - a))


def _flat(_u):
    return 0.0


# image -> (axis, span, high end index or None)
WALL_X, WALL_Y = (-1.5, 30.5), (0.0, 32.0)
WALL_IMAGES = {0: ("x", WALL_X, None), 1: ("y", WALL_Y, None), 2: ("x", WALL_X, 0), 3: ("y", WALL_Y, 0),
               4: ("x", WALL_X, 1), 5: ("y", WALL_Y, 1)}
FENCE_X, FENCE_Y = (-1.0, 31.0), (-0.5, 31.5)
BOUNDARY_IMAGES = {0: ("x", FENCE_X, None), 1: ("y", FENCE_Y, None), 2: ("x", FENCE_X, 0), 3: ("y", FENCE_Y, 0),
                   4: ("x", FENCE_X, 1), 5: ("y", FENCE_Y, 1)}


def _runs(images, style):
    out = {}
    for index, (axis, (a, b), high) in images.items():
        base = _flat if high is None else rise(a, b, (a, b)[high])
        out[index] = fence(axis, a, b, base, style)
    return out


def walls(style):
    return _runs(WALL_IMAGES, style)


def boundary_fences():
    return _runs(BOUNDARY_IMAGES, "boundary")


# --- park entrance ---------------------------------------------------------------------------------------------------
SIDE_LO, SIDE_HI = 3.0, 29.0
BODY_TOP, ROOF_TOP = 60.0, 100.0
LINTEL_SPAN, LINTEL_DEPTH = (-3.0, 35.0), (13.0, 19.0)


def gatehouse():
    """A timber gatehouse filling its tile (3..29) on a plinth, corner posts, windows on the faces in view and a
    thatched roof. Left and right are the same building."""
    sprite = raster.Sprite()
    solid.box(sprite, SIDE_LO, SIDE_HI, SIDE_LO, SIDE_HI, solid.flat(0), solid.flat(4), DARK_TIMBER, seed=41)
    solid.box(sprite, SIDE_LO + 1, SIDE_HI - 1, SIDE_LO + 1, SIDE_HI - 1, solid.flat(4), solid.flat(BODY_TOP),
              TIMBER, seed=43)
    for cx, cy in ((SIDE_HI - 2, SIDE_LO + 2), (SIDE_HI - 2, SIDE_HI - 2), (SIDE_LO + 2, SIDE_HI - 2)):
        solid.box(sprite, cx - 1.5, cx + 1.5, cy - 1.5, cy + 1.5, solid.flat(4), solid.flat(BODY_TOP), DARK_TIMBER,
                  seed=45)
    # windows on the two visible faces
    for z in (20.0, 42.0):
        solid.box(sprite, SIDE_HI - 1, SIDE_HI - 0.9, 12, 20, solid.flat(z), solid.flat(z + 8),
                  {"x": (OPENING, OPENING), "y": (OPENING, OPENING), "top": (OPENING, OPENING)})
        solid.box(sprite, 12, 20, SIDE_HI - 1, SIDE_HI - 0.9, solid.flat(z), solid.flat(z + 8),
                  {"x": (OPENING, OPENING), "y": (OPENING, OPENING), "top": (OPENING, OPENING)})
    solid.box(sprite, SIDE_LO, SIDE_HI, SIDE_LO, SIDE_HI, solid.flat(BODY_TOP), solid.flat(BODY_TOP + 3), DARK_TIMBER,
              seed=47)
    solid.pyramid(sprite, SIDE_LO, SIDE_HI, SIDE_LO, SIDE_HI, BODY_TOP + 3, ROOF_TOP, THATCH, seed=49)
    return sprite.crop()


def lintel(cross_axis):
    """The beam from gatehouse face to gatehouse face and the name board above it, where the park name scrolls
    (text height 81). Painted at the entrance's own z (its bbox starts 32 higher), so all of it sits above z 32."""
    sprite = raster.Sprite()

    def span(u0, u1, v0, v1, z0, z1, shades, seed):
        x0, x1, y0, y1 = (v0, v1, u0, u1) if cross_axis == "y" else (u0, u1, v0, v1)
        solid.box(sprite, x0, x1, y0, y1, solid.flat(z0), solid.flat(z1), shades, seed=seed)

    lo, hi = LINTEL_SPAN
    d0, d1 = LINTEL_DEPTH
    span(lo, hi, d0, d1, 62.0, 70.0, DARK_TIMBER, 51)
    span(2.0, 30.0, 15.0, 17.0, 70.0, 96.0, BOARD, 53)
    span(2.0, 30.0, 14.5, 17.5, 96.0, 99.0, DARK_TIMBER, 55)
    for u in (4.0, 28.0):
        span(u - 1, u + 1, 14.5, 17.5, 70.0, 96.0, DARK_TIMBER, 57)
    return sprite.crop()


def entrance_images():
    """{image 0..11: sprite}: per direction the lintel and both gatehouses."""
    out = {}
    for direction in range(4):
        cross = "y" if direction % 2 == 0 else "x"
        out[direction * 3] = lintel(cross)
        out[direction * 3 + 1] = gatehouse()
        out[direction * 3 + 2] = gatehouse()
    return out


# --- burger bar ------------------------------------------------------------------------------------------------------
SHOP_LO, SHOP_HI = 2.0, 30.0
COUNTER_FACE = {0: ("x", SHOP_LO + 2), 1: ("y", SHOP_HI - 2), 2: ("x", SHOP_HI - 2), 3: ("y", SHOP_LO + 2)}


def stall(direction):
    """A timber kiosk on a plank deck, a serving hatch and striped awning on the side that faces `direction`
    (-x, +y, +x, -y), and a burger on the roof."""
    sprite = raster.Sprite()
    lo, hi = SHOP_LO, SHOP_HI
    solid.box(sprite, lo, hi, lo, hi, solid.flat(0), solid.flat(3), DARK_TIMBER, seed=61)
    solid.box(sprite, lo + 3, hi - 2, lo + 3, hi - 2, solid.flat(3), solid.flat(24), TIMBER, seed=63)
    axis, at = COUNTER_FACE[direction]
    if (axis == "x" and at > 16) or (axis == "y" and at > 16):      # the hatch is on a face the view shows
        hatch = {"x": (OPENING, OPENING), "y": (OPENING, OPENING), "top": (OPENING, OPENING)}
        if axis == "x":
            solid.box(sprite, hi - 2.1, hi - 2, 8, 24, solid.flat(10), solid.flat(19), hatch)
            solid.box(sprite, hi - 2, hi + 0.0, 7, 25, solid.flat(9), solid.flat(10), RED, seed=65)
        else:
            solid.box(sprite, 8, 24, hi - 2.1, hi - 2, solid.flat(10), solid.flat(19), hatch)
            solid.box(sprite, 7, 25, hi - 2, hi + 0.0, solid.flat(9), solid.flat(10), RED, seed=65)
    solid.box(sprite, lo + 1, hi, lo + 1, hi, solid.flat(24), solid.flat(27), RED, seed=67)
    cx = cy = (lo + hi) / 2.0
    for z0, z1, shades, radius in ((27, 31, BUN, 9.0), (31, 33, LETTUCE, 9.6), (33, 35, CHEESE, 9.2),
                                   (35, 38, PATTY, 9.0), (38, 42, BUN, 8.6), (42, 44, BUN, 7.0), (44, 45.5, BUN, 4.5)):
        solid.prism(sprite, cx, cy, radius, z0, z1, shades, seed=69)
    return sprite.crop()


PREVIEW = 112
SKY, GROUND = palette.nearest((150, 190, 225)), 75


def preview():
    """The New Ride button picture: the stall facing the viewer at 2x on a grass-and-sky backdrop, 112 x 112."""
    rows, w, h, xo, yo = stall(2)
    canvas = [[SKY if y < 70 else GROUND for _ in range(PREVIEW)] for y in range(PREVIEW)]
    scale = 2 if max(w, h) * 2 <= PREVIEW - 12 else 1
    left, top = (PREVIEW - w * scale) // 2, PREVIEW - 8 - h * scale
    for y, row in enumerate(rows):
        for x, value in enumerate(row):
            if value is None:
                continue
            for dy in range(scale):
                for dx in range(scale):
                    canvas[top + y * scale + dy][left + x * scale + dx] = value
    return canvas, PREVIEW, PREVIEW, 0, 0


def shop_images():
    out = {i: preview() for i in range(3)}
    out.update({3 + d: stall(d) for d in range(4)})
    return out
