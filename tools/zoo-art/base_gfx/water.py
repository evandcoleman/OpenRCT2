"""Water surface sprites: SPR_WATER_MASK (5048..5052) and SPR_WATER_OVERLAY (5053..5057), M15 (D-2512).

Paint.Surface.cpp paints the mask at {0, 0, waterHeight} with FilterPaletteID::paletteWater, blended: wherever the
mask has a pixel, the pixel already on screen becomes table[(mask index - 1) * 256 + screen index] of the engine's
water blend table (resources/palettes/map_base/palette_map_water.png, 5 rows): mask indices 1..5 pick the depth of
teal, darkest first. Any other index reads past the table.
The overlay is attached to the mask and drawn as is. Its pixels use the water-wave (230..234) and sparkle
(235..239) palette entries, which UpdatePaletteEffects rotates every frame from the water object's palettes: that
rotation is the water's motion. The image offset is Byte97B740[surface slope & 0xF]: 0 the full tile, 1..4 the
half of a three-corners-up tile toward its low corner, the only part not level with the water (left, right, top,
bottom low for slopes 13, 7, 11, 14).
"""
from . import raster

# image offset -> the three tile corners (world xy) of the water's shape
SHAPES = {
    0: None,
    1: ((0, 0), (32, 32), (32, 0)),    # left low: top, bottom, left
    2: ((0, 0), (32, 32), (0, 32)),    # right low: top, bottom, right
    3: ((0, 32), (32, 0), (0, 0)),     # top low: right, left, top
    4: ((0, 32), (32, 0), (32, 32)),   # bottom low: right, left, bottom
}
DIAMOND = ((0, 0), (0, 32), (32, 32), (32, 0))
MASK_ROWS = (2, 3, 4)     # rows of the water blend table: deeper, body, lighter (index = row)
WAVES = (230, 231, 232, 233, 234)
SPARKLES = (235, 236, 237, 238, 239)


def _shape_sprite(offset, colour):
    sprite = raster.Sprite()
    corners = SHAPES[offset]
    if corners is None:
        sprite.fill_quad([raster.project(x, y) for x, y in DIAMOND], colour)
    else:
        sprite.fill_tri([raster.project(x, y) for x, y in corners], colour)
    return sprite


def _depth(sx, sy, _bary):
    """Mostly the body row, with a sparse scatter of deeper and lighter patches so the surface is not flat."""
    noise = raster.hash2(sx // 2, sy, 173)
    return MASK_ROWS[0] if noise < 0.12 else MASK_ROWS[2] if noise > 0.88 else MASK_ROWS[1]


def render_mask(offset):
    return raster.align_x(_shape_sprite(offset, _depth).crop(), 0)


def _wave(sx, sy, _bary):
    """Short ripples laid along the view's diagonals: dashes 3 px long on every third row, offset per row, with a
    rare sparkle. Each dash runs through the wave entries so the rotation reads as a travelling glint."""
    row = sy % 3
    if row != 0:
        return SPARKLES[(sx + sy) % 5] if raster.hash2(sx, sy, 211) < 0.012 else None
    phase = (sx + 7 * (sy // 3)) % 11
    if phase < 3:
        return WAVES[(phase + sy // 3) % 5]
    return None


def render_overlay(offset):
    """The wave pattern clipped to the offset's shape; anchored like the mask (both at the tile origin)."""
    mask = _shape_sprite(offset, MASK_ROWS[1])
    sprite = raster.Sprite()
    for py in range(sprite.h):
        for px in range(sprite.w):
            if mask.px[py][px] is not None:
                sprite.px[py][px] = _wave(px - sprite.ox, py - sprite.oy, None)
    return raster.align_x(sprite.crop(), 0)
