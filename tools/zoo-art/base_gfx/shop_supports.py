"""Supports and plank floors under shops and facilities: g1 3390..3396 and 3514..3557 (M15 review, D-2520).

Shop.cpp and Facility.cpp draw DrawSupportForSequenceA<flatTrack1x1A> with the default wooden support type, truss,
in its two straight orientations (WoodenSupportImageIds[truss]: neSw {3392, 3393, 3394, 3536}, nwSe {3390, 3391,
3394, 3514} as {Full, Half, Flat, Slope}). WoodenSupportsPaintSetupCommon stacks them exactly as PathBoxSupportsPaintSetup
stacks the path box supports (the same anchors: slope piece at the ground's base height, steep upper half + 4 one step
higher, full 32 z / half 16 z pieces, flat sill 2 z), so each slot takes the matching timber bent of bridge.py: one
material and one geometry under paths and stalls. Only the floor is new: SPR_FLOOR_PLANKS (3395, direction 0 and 2)
and SPR_FLOOR_PLANKS_90_DEG (3396, 1 and 3), a board floor over the whole tile at the stall's base, painted at
{0, 0, height} under the stall when it has supports.
"""
from . import bridge, raster, solid

TILE = 32
PLANK_DEPTH = 2.0        # z: the floor board's thickness under the stall's base
BOARD = 4.0              # world units across one board
SEAM = 0.75              # world units of dark gap between boards
SEAM_SHADE = solid.WOOD["y"][0]
BOARD_SHADES = solid.WOOD["top"]
# WoodenSupportImageIds[truss]: orientation -> (Full, Half, Flat, Slope)
TRUSS = {"neSw": (3392, 3393, 3394, 3536), "nwSe": (3390, 3391, 3394, 3514)}
PLANKS = {"x": 3395, "y": 3396}    # SPR_FLOOR_PLANKS (boards along x), SPR_FLOOR_PLANKS_90_DEG (along y)
SURFACE_SLOPES = list(range(1, 15)) + [23, 27, 29, 30]


def support_slots():
    """{g1 slot: bridge sprite offset}: the shop's support pieces are the path box supports' timber bents."""
    out = {}
    for name, (full, half, flat, slope_base) in TRUSS.items():
        base = bridge.ORIENTATION[name]
        out[full], out[half], out[flat] = base + 22, base + 23, 48
        for slope in SURFACE_SLOPES:
            idx = bridge.WORD_97B3C4[slope]
            out[slope_base + idx] = base + idx
            if idx in bridge.STEEP:
                out[slope_base + idx + 4] = base + idx + 4
    return out


def _world(sx, sy):
    """World (x, y) on the plane z = 0 under the centre of screen pixel (sx, sy) (raster.project inverted)."""
    cx, cy = sx + 0.5, sy + 0.5
    return cy - cx / 2.0, cy + cx / 2.0


def render_planks(axis):
    """The tile plate at z 0 laid with boards along `axis`, its two visible edges PLANK_DEPTH deep."""
    sprite = raster.Sprite()
    solid.box(sprite, 0, TILE, 0, TILE, solid.flat(-PLANK_DEPTH), solid.flat(0), seed=31)

    def board(sx, sy, _bary):
        x, y = _world(sx, sy)
        across = y if axis == "x" else x
        if across % BOARD < SEAM:
            return SEAM_SHADE
        return BOARD_SHADES[int(raster.hash2(int(across // BOARD), 0, 33) < 0.5)]

    top = [raster.project(x, y, 0) for x, y in ((0, 0), (TILE, 0), (TILE, TILE), (0, TILE))]
    sprite.fill_quad(top, board)
    return raster.align_x(sprite.crop(), 0)


def images():
    """{sprite name: sprite} for the floors (the support pieces are bridge sprites)."""
    return {f"floor.planks.{axis}": render_planks(axis) for axis in PLANKS}


def g1_ranges():
    """Manifest ranges: every shop support slot points at its bridge sprite, the floors at their own."""
    names = {slot: f"bridge.wood.{offset}" for slot, offset in support_slots().items()}
    names.update({slot: f"floor.planks.{axis}" for axis, slot in PLANKS.items()})
    ranges, start, run = [], None, []
    for slot in sorted(names):
        if start is not None and slot != start + len(run):
            ranges.append({"start": start, "sprites": run})
            start, run = None, []
        if start is None:
            start = slot
        run.append(names[slot])
    ranges.append({"start": start, "sprites": run})
    return ranges
