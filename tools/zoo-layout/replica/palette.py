"""Stock RCT2 object palette for the Bronx Zoo replica (M29 S7, D-3779).

Constants only. Every id was checked in the installed RCT2 object set and viewed on an
RCT2-mode contact sheet (flat and sloped tiles) before it was picked.

Scatter classes map OSM landuse to weighted (object id, weight) picks:
- woods: Bronx River forest is NE deciduous woodland with hemlock. The common oak (tco)
  leads. The Caucasian fir (tcf) stands in for hemlock, with larch (tel) and the broad
  Monterey cypress (tmc) for canopy variety. The small trees (ts0, ts2) fill the understorey.
  The monkey-puzzle (tmp) and Arizona cypress (tac) read as exotic or desert, so they are left out.
- lawn: open parkland with a few specimen trees. Broad crowns (tco, tmc) and small round
  trees (ts1, ts3) keep sightlines open, plus a few low shrubs.
- plaza: Astor Court style formal beds. The brick-edged flowering planters (tg5..tg12)
  lead, the green planters (tg1..tg4) are lighter, and the columnar Lawson cypress (tlc)
  is a sparse formal accent. Every tg* is requiresFlatSurface and full-tile (4/4).
  The quarter-tile clumps (tg15..tg21) are left out because the scatter places whole tiles.
- pen-woods: forest-exhibit cover. The same oak, fir and larch mix as woods, with more
  understorey so animals stay visible.
- pen-scrub: open-range cover from bushes and shrubs (tsh*), with a few small trees.
  tbr (bulrushes) is wetland cover, kept for a shore or marsh class and not used here.

Every tree and shrub here is slope-safe: none sets requiresFlatSurface, and each one
rendered cleanly on both slope rows of the contact sheet. Only the plaza beds are flat-only.

Footprints (Beaux-Arts, Astor Court style). The Town Hall (sth, 2x2) has a green copper
dome over a buff body, the closest stock match to the Astor Court pavilions. The brick
terraces (shs2 4x2, shs1 3x2) are the red-brick infill. Rejected: the Roman Colosseum (scol)
is Roman, not Beaux-Arts; the office block (sob) is modern; the petrol station (sps) and
Martian building (smb) are off-theme; the pink Victorian house (sah) is off-palette.
FOOTPRINT_PIECES is listed largest first, matching the fill rule.

Walls. Limestone is the cream-faced wall set (wallcf*), coloured light brown (22): plain
white renders flat, and light brown reads as buff Indiana limestone. Brick is wallbrwn in
saturated brown (23), a terracotta red-brown; bright red (27) and bordeaux (26) read as
paint. wallcbwn is a fixed cream with round windows, an uncoloured limestone alternative.
The candidate wallbr32/wallcb32 plain panels render as flat colour, not masonry, so they
are left out.
"""

# --- scatter classes: (object id, weight) ---------------------------------------------

WOODS = (
    ("rct2.scenery_small.tco", 5),
    ("rct2.scenery_small.tcf", 3),
    ("rct2.scenery_small.tel", 2),
    ("rct2.scenery_small.tmc", 1),
    ("rct2.scenery_small.ts0", 2),
    ("rct2.scenery_small.ts2", 1),
)

LAWN = (
    ("rct2.scenery_small.tco", 3),
    ("rct2.scenery_small.tmc", 2),
    ("rct2.scenery_small.ts1", 2),
    ("rct2.scenery_small.ts3", 2),
    ("rct2.scenery_small.tsh0", 1),
    ("rct2.scenery_small.tsh2", 1),
)

PLAZA = (
    *((f"rct2.scenery_small.tg{i}", 2) for i in range(5, 13)),
    *((f"rct2.scenery_small.tg{i}", 1) for i in range(1, 5)),
    ("rct2.scenery_small.tlc", 1),
)

PEN_WOODS = (
    ("rct2.scenery_small.tco", 3),
    ("rct2.scenery_small.tcf", 2),
    ("rct2.scenery_small.tel", 2),
    ("rct2.scenery_small.ts0", 2),
    ("rct2.scenery_small.ts2", 1),
    ("rct2.scenery_small.tsh3", 1),
)

PEN_SCRUB = (
    ("rct2.scenery_small.tsh0", 2),
    ("rct2.scenery_small.tsh1", 2),
    ("rct2.scenery_small.tsh3", 2),
    ("rct2.scenery_small.tsh4", 1),
    ("rct2.scenery_small.tsh5", 1),
    ("rct2.scenery_small.ts1", 1),
    ("rct2.scenery_small.ts3", 1),
)

SCATTER = {
    "woods": WOODS,
    "lawn": LAWN,
    "plaza": PLAZA,
    "pen-woods": PEN_WOODS,
    "pen-scrub": PEN_SCRUB,
}

# Objects that need a flat tile (requiresFlatSurface). Scatter skips non-flat tiles for these.
FLAT_ONLY = frozenset(obj for obj, _ in PLAZA if ".tg" in obj)

# --- footprints ------------------------------------------------------------------------

FOOTPRINT_PIECES = (
    "rct2.scenery_large.shs2",  # 4x2 red-brick house
    "rct2.scenery_large.shs1",  # 3x2 red-brick terrace
    "rct2.scenery_large.sth",  # 2x2 domed Town Hall: the Beaux-Arts pavilion
)

# RCT2 colour indices.
COLOUR_WHITE = 2
COLOUR_LIGHT_BROWN = 22  # buff limestone
COLOUR_SATURATED_BROWN = 23  # terracotta brick

WALL_LIMESTONE = "rct2.scenery_wall.wallcf32"  # default footprint boundary wall
WALL_LIMESTONE_ARCADE = "rct2.scenery_wall.wallcfar"
WALL_LIMESTONE_WINDOW = "rct2.scenery_wall.wallcfwn"
WALL_LIMESTONE_WINDOW_FIXED = "rct2.scenery_wall.wallcbwn"  # fixed cream, no primary colour
WALL_BRICK_WINDOW = "rct2.scenery_wall.wallbrwn"

FOOTPRINT_WALLS = (
    WALL_LIMESTONE,
    WALL_LIMESTONE_ARCADE,
    WALL_LIMESTONE_WINDOW,
    WALL_LIMESTONE_WINDOW_FIXED,
    WALL_BRICK_WINDOW,
)

# (primary, secondary, tertiary) per wall or piece; objects without colour flags ignore it.
COLOURS = {
    WALL_LIMESTONE: (COLOUR_LIGHT_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    WALL_LIMESTONE_ARCADE: (COLOUR_LIGHT_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    WALL_LIMESTONE_WINDOW: (COLOUR_LIGHT_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    WALL_LIMESTONE_WINDOW_FIXED: (COLOUR_LIGHT_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    WALL_BRICK_WINDOW: (COLOUR_SATURATED_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    "rct2.scenery_large.shs2": (COLOUR_SATURATED_BROWN, COLOUR_WHITE, COLOUR_WHITE),
    "rct2.scenery_large.shs1": (COLOUR_SATURATED_BROWN, COLOUR_WHITE, COLOUR_WHITE),
}

# Scenery groups the replica layout loads so every object above is available.
SCENERY_GROUPS = (
    "rct2.scenery_group.scgtrees",
    "rct2.scenery_group.scgshrub",
    "rct2.scenery_group.scggardn",
    "rct2.scenery_group.scgurban",
    "rct2.scenery_group.scgwalls",
)
