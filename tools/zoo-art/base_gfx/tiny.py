"""Pixel-map icons too small for the 20 x 20 glyph pipeline (M15 step 9, D-2516).

Staff order icons sit every 9 px along a 10 px staff-list row, guest faces every 8 px, so each is drawn pixel by
pixel from a character map: `.` empty, `o` the dark UI outline, other letters a named colour. Offsets are 0: the
UI draws them at the row's top-left.
"""
from . import icons

INK = icons.C["line"]
COLOURS = {
    "o": INK, "w": icons.C["white"], "g": icons.C["grey"], "d": icons.C["dgrey"], "G": icons.C["green"],
    "D": icons.C["dgreen"], "r": icons.C["red"], "b": icons.C["blue"], "B": icons.C["dblue"],
    "y": icons.C["yellow"], "n": icons.C["orange"], "k": icons.C["brown"], "s": icons.C["sand"],
}


def draw(rows, colours=COLOURS):
    """A sprite tuple from a character map, anchored at its top-left."""
    width = max(len(r) for r in rows)
    out = [[colours[ch] if ch != "." else None for ch in row.ljust(width, ".")] for row in rows]
    return out, width, len(rows), 0, 0


ORDERS = {
    5111: [  # sweeping: a broom
        "......oo",
        ".....oko",
        "....oko.",
        "...oko..",
        "..oyyo..",
        ".oyyyyo.",
        "oyyyyo..",
        ".oooo...",
    ],
    5112: [  # watering flowers: a can
        "..ooo...",
        ".o...o..",
        "oooooo.o",
        "obbbbbob",
        "obbbbbo.",
        "obBBBbo.",
        "obbbbbo.",
        "ooooooo.",
    ],
    5113: [  # emptying bins: a bin and lid
        "..ooo...",
        "oooooooo",
        "oggggggo",
        ".odgdgo.",
        ".odgdgo.",
        ".odgdgo.",
        ".odgdgo.",
        ".oooooo.",
    ],
    5114: [  # mowing: grass under a blade
        "........",
        ".oo.oo..",
        "oGooGoo.",
        "oGoGGoGo",
        "oGGGGGGo",
        "oDGDGDGo",
        "oDDDDDDo",
        "oooooooo",
    ],
    5115: [  # inspecting rides: a magnifier
        ".oooo...",
        "owwwwo..",
        "owbbwo..",
        "owbbwo..",
        "owwwwo..",
        ".ooooko.",
        ".....oko",
        "......oo",
    ],
    5116: [  # fixing rides: a wrench
        ".oo..oo.",
        ".ogoogo.",
        ".oggggo.",
        "..oggo..",
        "..oggo..",
        "..oggo..",
        "..oggo..",
        "..oooo..",
    ],
    5117: [  # patrol area: a dashed square
        "oonoonoo",
        "n......n",
        "o......o",
        "n......n",
        "n......n",
        "o......o",
        "n......n",
        "oonoonoo",
    ],
}

SUNGLASSES = [
    "oooooooooo",
    "oBBBooBBBo",
    "oBbBooBbBo",
    ".oBo..oBo.",
    "..o....o..",
]

# Guest faces, SPR_PEEP_SMALL_FACE_VERY_VERY_UNHAPPY (5486) .. ANGRY (5498): (fill, eyes, mouth) on a 7 x 7 disc.
FACE_FILL = {"vvu": "r", "vu": "n", "u": "y", "n": "y", "h": "y", "vh": "G", "vvh": "G",
             "t": "w", "vt": "g", "s": "G", "vs": "D", "vvs": "D", "a": "r"}
FACES = (("vvu", "dot", "frown_big"), ("vu", "dot", "frown"), ("u", "dot", "frown_small"), ("n", "dot", "flat"),
         ("h", "dot", "smile_small"), ("vh", "dot", "smile"), ("vvh", "dot", "smile_big"),
         ("t", "shut", "flat"), ("vt", "shut", "frown_small"), ("s", "dot", "wave"), ("vs", "shut", "wave"),
         ("vvs", "x", "wave"), ("a", "brow", "frown"))
EYES = {"dot": {(2, 2), (4, 2)}, "shut": {(1, 2), (2, 2), (4, 2), (5, 2)}, "x": {(1, 1), (2, 2), (5, 1), (4, 2)},
        "brow": {(1, 1), (2, 2), (5, 1), (4, 2)}}
MOUTHS = {"flat": {(2, 4), (3, 4), (4, 4)}, "smile_small": {(2, 4), (3, 5), (4, 4)},
          "smile": {(1, 4), (2, 5), (3, 5), (4, 5), (5, 4)}, "smile_big": {(1, 4), (2, 5), (3, 5), (4, 5), (5, 4), (3, 4)},
          "frown_small": {(2, 5), (3, 4), (4, 5)}, "frown": {(1, 5), (2, 4), (3, 4), (4, 4), (5, 5)},
          "frown_big": {(1, 5), (2, 4), (3, 4), (4, 4), (5, 5), (3, 5)}, "wave": {(1, 5), (2, 4), (3, 5), (4, 4), (5, 5)}}
DISC = ["..ooo..", ".offfo.", "offfffo", "offfffo", "offfffo", ".offfo.", "..ooo.."]


def face(fill, eyes, mouth):
    rows = [list(r) for r in DISC]
    for x, y in EYES[eyes] | MOUTHS[mouth]:
        rows[y][x] = "o"
    colours = dict(COLOURS, f=COLOURS[FACE_FILL[fill]])
    return draw(["".join(r) for r in rows], colours)


def build():
    """(named sprites, g1 ranges)."""
    named = {f"tiny.order.{i}": draw(rows) for i, rows in ORDERS.items()}
    named["tiny.sunglasses"] = draw(SUNGLASSES)
    named.update({f"tiny.face.{k}": face(*spec) for k, spec in enumerate(FACES)})
    ranges = [{"start": 5111, "sprites": [f"tiny.order.{i}" for i in sorted(ORDERS)]},
              {"start": 5096, "sprites": ["tiny.sunglasses"]},
              {"start": 5486, "sprites": [f"tiny.face.{k}" for k in range(len(FACES))]},
              # SPR_SCROLLING_TEXT_DEFAULT: what a banner shows zoomed out (ScrollingText::setup); intentionally
              # blank, so a zoomed-out name board reads as a plain board (D-2516)
              {"start": 1574, "sprites": [None]}]
    return named, ranges
