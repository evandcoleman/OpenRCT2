"""UI sprite tables: which g1 index gets which icon (indices from src/openrct2/SpriteIds.h)."""
from . import highlight, icons, tiny

TOOLBAR_W, TOOLBAR_H = 30, 27
FLAT_W = FLAT_H = 24
TAB_W, TAB_H = 31, 27
SELECTION_CORNER, SELECTION_EDGE, SELECTION_QUARTER = 3043, 3062, 3081
RESIZE = 5058

# (g1 start, glyph, images): toolbar buttons are a normal + pressed pair; zoom has a disabled third.
TOOLBAR = (
    (5597, icons.pause), (5599, icons.floppy), (5601, icons.zoom_out), (5604, icons.zoom_in), (5607, icons.rotate),
    (5609, icons.land), (5611, icons.map_fold), (5613, icons.guests), (5615, icons.tree), (5617, icons.water),
    (5619, icons.paw), (5621, icons.eye), (5623, icons.path_tile), (5625, icons.park_gate), (5627, icons.staff),
    (5629, icons.park_gate), (5631, icons.construct), (5633, icons.clear_scenery),
)
TOOLBAR_DISABLED = {5601: 5603, 5604: 5606}

FLAT = {
    5160: icons.prev_arrow, 5161: icons.next_arrow, 5162: icons.demolish_section, 5163: icons.chain,
    5164: icons.construct, 5165: icons.demolish, 5166: icons.eye, 5167: icons.locate, 5168: icons.pencil,
    5169: icons.rotate, 5170: icons.mirror, 5171: icons.tree, 5172: icons.tree_cluster, 5173: icons.paintbrush,
    5174: icons.pickup, 5175: icons.flag, 5176: icons.buy_land, 5177: icons.buy_land, 5178: icons.no_entry,
    5179: icons.dot("red"), 5180: icons.dot("green"), 5181: icons.dot("yellow"), 5182: icons.toggle,
    5183: icons.floppy, 5184: icons.thoughts, 5185: icons.guests, 5186: icons.guests, 5187: icons.paw,
    5188: icons.eye, 5189: icons.paw, 5190: icons.finance, 5191: icons.tree, 5192: icons.map_fold,
    5193: icons.guests, 5194: icons.award, 5195: icons.graph, 5196: icons.wrench, 5197: icons.park_gate,
}

# The title menu's 82 x 82 buttons (TitleMenu.cpp; the multiplayer one is G2 and already open): new game, load
# game, and the toolbox. M13 (D-2307).
MENU_W = MENU_H = 82
MENU_SCALE = 3
MENU = {23207: icons.park_gate, 23208: icons.floppy, 23211: icons.hammer}
# The title screen's exit button (TitleExit.cpp, a 40 x 64 window): its glyph enlarged twice.
EXIT_W, EXIT_H, EXIT_SCALE = 40, 64, 2
EXIT = {23210: icons.exit_door}

# Small art that panels and strings draw at their own origin (M13 step 7): index -> (glyph, width, height).
# 5130/5131 are the guest count's trend arrows (an inline sprite in "N guests"; 5130 up, 5131 down), 23189 the arrow
# between the current and next weather, 23190/23191 the weather, 23197/23198 the park rating's two ends.
SMALL = {
    5130: (icons.arrow_up, 10, 12), 5131: (icons.arrow_down, 10, 12), 23189: (icons.arrow_right, 11, 11),
    23190: (icons.sun, 26, 26), 23191: (icons.sun_cloud, 26, 26), 23197: (icons.frown, 13, 13),
    23198: (icons.smile, 13, 13),
}
PALETTE_BTN, PALETTE_BTN_SIZE = 5059, 12
NEW_RIDE_MASK, NEW_RIDE_MASK_SIZE = 29013, 112

# (first g1 index, frames, glyph): window tab icons. The frames of an animation repeat one drawing.
TABS = (
    (5200, 1, icons.park_gate), (5201, 4, icons.gears), (5205, 16, icons.wrench), (5221, 8, icons.paint_can),
    (5229, 8, icons.timer), (5237, 8, icons.line_graph), (5245, 8, icons.graph), (5253, 8, icons.admission),
    (5261, 8, icons.finance), (5269, 8, icons.thoughts), (5277, 7, icons.stats), (5319, 7, icons.staff),
    (5326, 1, icons.thoughts), (5327, 8, icons.question), (5335, 16, icons.music), (5351, 16, icons.paw),
    (5367, 8, icons.coin), (5375, 16, icons.line_graph), (5391, 16, icons.line_graph), (5407, 16, icons.line_graph),
    (5423, 19, icons.flag), (5442, 17, icons.paw), (5459, 1, icons.tree), (5460, 1, icons.map_fold),
    (5461, 1, icons.fence), (5462, 1, icons.flag), (5463, 1, icons.path_tile), (5464, 1, icons.pencil),
    (5465, 1, icons.person), (5466, 1, icons.park_gate), (5467, 1, icons.water), (5468, 1, icons.stats),
    (5511, 16, icons.flag), (5527, 1, icons.ribbon), (5528, 2, icons.question), (5530, 34, icons.paw),
    (5568, 8, icons.guests),
)


def build():
    """Returns (named sprites {id: tuple}, g1 ranges [{'start': n, 'sprites': [ids]}])."""
    named, ranges = {}, []

    def add(start, items):
        ranges.append({"start": start, "sprites": [i for i, _ in items]})
        for ident, sprite in items:
            named[ident] = sprite

    for name, sprite in highlight.render_all().items():
        named[name] = sprite
    for base, family in ((SELECTION_CORNER, "corner"), (SELECTION_EDGE, "edge"), (SELECTION_QUARTER, "quarter")):
        ranges.append({"start": base, "sprites": [f"sel.{family}.{i}" for i in range(highlight.IMAGES)]})

    for start, draw in TOOLBAR:
        n = f"tb.{start}"
        named[n] = icons.place(draw, TOOLBAR_W, TOOLBAR_H)
        named[n + "p"] = icons.place(draw, TOOLBAR_W, TOOLBAR_H, shift=1)
        ranges.append({"start": start, "sprites": [n, n + "p"]})
        if start in TOOLBAR_DISABLED:
            named[n + "d"] = icons.place(draw, TOOLBAR_W, TOOLBAR_H, disabled=True)
            ranges.append({"start": TOOLBAR_DISABLED[start], "sprites": [n + "d"]})

    for start, draw in FLAT.items():
        n = f"btn.{start}"
        named[n] = icons.place(draw, FLAT_W, FLAT_H)
        ranges.append({"start": start, "sprites": [n]})

    for start, draw in MENU.items():
        n = f"menu.{start}"
        named[n] = icons.place_scaled(draw, MENU_W, MENU_H, MENU_SCALE)
        ranges.append({"start": start, "sprites": [n]})

    for start, draw in EXIT.items():
        named[f"exit.{start}"] = icons.place_scaled(draw, EXIT_W, EXIT_H, EXIT_SCALE)
        ranges.append({"start": start, "sprites": [f"exit.{start}"]})

    for start, (draw, w, h) in SMALL.items():
        named[f"small.{start}"] = icons.small(draw, w, h)
        ranges.append({"start": start, "sprites": [f"small.{start}"]})
    named["palette.btn"] = icons.palette_swatch(PALETTE_BTN_SIZE, PALETTE_BTN_SIZE)
    ranges.append({"start": PALETTE_BTN, "sprites": ["palette.btn"]})
    named["ride.mask"] = icons.ride_mask(NEW_RIDE_MASK_SIZE)
    ranges.append({"start": NEW_RIDE_MASK, "sprites": ["ride.mask"]})

    named["tab.frame"], named["tab.active"] = icons.tab_frame(False), icons.tab_frame(True)
    ranges.append({"start": 5198, "sprites": ["tab.frame", "tab.active"]})
    for start, frames, draw in TABS:
        n = f"tab.{start}"
        named[n] = icons.place(draw, TAB_W, TAB_H)
        ranges.append({"start": start, "sprites": [n] * frames})

    named["resize"] = icons.place(icons.resize_grip, 16, 16)
    ranges.append({"start": RESIZE, "sprites": ["resize"]})
    tiny_named, tiny_ranges = tiny.build()
    named.update(tiny_named)
    ranges.extend(tiny_ranges)
    return named, ranges
