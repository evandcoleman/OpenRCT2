"""Open mouse cursors for ZOO_NO_RCT2 mode (M15 step 10, D-2517).

A cursor is a 32 x 32 one-bit image (src/openrct2-ui/CursorData.h): black, white or transparent. Each one is drawn
as a black silhouette with white details, then ringed with a one-pixel white outline so it reads on any ground.
Tool cursors ("...Down") show their object above a small pointer whose tip is the hotspot. `cpp_source()` writes
src/openrct2-ui/ZooCursorData.cpp (tools/zoo-art/make_cursors.py); CursorRepository uses it in open mode.
"""
from collections import namedtuple

from .icons import Canvas

SIZE = 32
K, W = "k", "w"
Cursor = namedtuple("Cursor", "name hotspot draw")
TOOL_DROP = 3                 # tool objects are drawn from y = 0 and dropped this far, clear of the border
POINTER_TIP = (9, 21 + TOOL_DROP)


def _pointer(c):
    """The tool pointer under an object: a small down triangle with its tip at POINTER_TIP."""
    x, y = POINTER_TIP
    c.poly([(x - 3.5, y - 4), (x + 4.5, y - 4), (x + 0.5, y + 1)], K)


def _tool(draw_object):
    def draw(c):
        obj = Canvas(SIZE, SIZE)
        draw_object(obj)
        for y in range(SIZE - TOOL_DROP):
            for x in range(SIZE):
                if obj.px[y][x] is not None:
                    c.set(x, y + TOOL_DROP, obj.px[y][x])
        _pointer(c)
    return draw


def arrow(c):
    c.poly([(1, 1), (1, 17), (5, 13), (8, 19.5), (10.5, 18.5), (7.5, 12), (13, 12)], K)
    c.poly([(2.5, 4), (2.5, 13.5), (5.5, 10.5), (8.5, 17), (9, 16.5), (6, 10.5), (9.5, 10.5)], W)
    c.set(1, 1, K)


def blank(_c):
    pass


def up_arrow(c):
    c.poly([(8.5, 1), (16, 9), (1, 9)], K)
    c.rect(6, 9, 11, 19, K)


def up_down_arrow(c):
    c.poly([(8.5, 1), (15, 7.5), (2, 7.5)], K)
    c.poly([(8.5, 23), (15, 16.5), (2, 16.5)], K)
    c.rect(7, 7, 10, 17, K)


def hand_point(c):
    c.rect(5, 1, 8, 10, K)                      # index finger
    c.rect(8, 6, 11, 10, K); c.rect(11, 7, 14, 11, K); c.rect(14, 8, 16, 12, K)
    c.rect(3, 9, 16, 17, K)                     # palm
    c.rect(1, 10, 3, 14, K)                     # thumb
    c.rect(6, 2, 7, 9, W)


def zzz(c):
    for x, y, s in ((2, 2, 8), (9, 9, 6), (14, 15, 4)):
        c.rect(x, y, x + s, y + 1.5, K)
        c.line(x + s - 1, y + 1, x + 0.5, y + s - 1, K, 1.6)
        c.rect(x, y + s - 1, x + s, y + s + 0.5, K)


def diagonal_arrows(c):
    c.line(4, 4, 14, 14, K, 2.2)
    c.poly([(1, 1), (9, 1), (1, 9)], K)
    c.poly([(17, 17), (9, 17), (17, 9)], K)


def picker(c):
    c.line(2, 18, 11, 9, K, 2.4)               # the glass tube to the tip
    c.disc(14, 6, 4.2, K)                       # the bulb
    c.line(9, 6, 14, 11, K, 2.0)                # the collar
    c.disc(14, 6, 1.8, W)
    c.set(1, 19, K); c.set(2, 18, K)


def cross_hair(c):
    c.rect(9, 1, 11, 7, K); c.rect(9, 13, 11, 19, K)
    c.rect(1, 9, 7, 11, K); c.rect(13, 9, 19, 11, K)
    c.rect(9, 9, 11, 11, K)


def tree(c):
    c.disc(9, 6, 5.5, K); c.rect(8, 10, 10, 16, K)
    c.set(7, 4, W); c.set(8, 3, W)


def fountain(c):
    c.poly([(2, 11), (16, 11), (14, 16), (4, 16)], K)
    c.rect(8, 4, 10, 11, K)
    c.arc(9, 8, 5, 3.6, 5.8, K, 1.5)
    c.rect(4, 12, 14, 13, W)


def statue(c):
    c.rect(4, 13, 14, 16, K)                    # plinth
    c.disc(9, 3, 2, K); c.rect(7, 5, 11, 11, K); c.rect(6, 11, 8, 13, K); c.rect(10, 11, 12, 13, K)
    c.line(11, 6, 14, 2, K, 1.6)


def bench(c):
    c.rect(2, 6, 16, 9, K); c.rect(2, 11, 16, 13, K)
    c.rect(3, 13, 5, 16, K); c.rect(13, 13, 15, 16, K)
    c.rect(3, 7, 15, 8, W)


def bin_(c):
    c.rect(3, 4, 15, 6, K); c.rect(7, 2, 11, 4, K)
    c.poly([(4, 6), (14, 6), (13, 16), (5, 16)], K)
    for x in (7, 9, 11):
        c.rect(x, 8, x + 1, 14, W)


def lamppost(c):
    c.rect(8, 4, 10, 16, K); c.rect(5, 15, 13, 16, K)
    c.poly([(5, 4), (13, 4), (11, 0), (7, 0)], K)
    c.rect(7, 1, 11, 3, W)


def fence(c):
    for x in (2, 8, 14):
        c.rect(x, 3, x + 2, 16, K)
    c.rect(2, 6, 16, 8, K); c.rect(2, 11, 16, 13, K)


def flower(c):
    for dx, dy in ((0, -3), (3, 0), (0, 3), (-3, 0)):
        c.disc(9 + dx, 6 + dy, 2.4, K)
    c.disc(9, 6, 1.5, W)
    c.rect(8, 10, 10, 16, K); c.poly([(10, 13), (14, 11), (12, 14)], K)


def path_tile(c):
    c.poly([(9, 4), (17, 9), (9, 14), (1, 9)], K)
    c.line(5, 7, 13, 11, W, 1.0)


def dig(c):
    """A spade: T grip, shaft, and a pointed blade."""
    c.rect(6, 1, 13, 3, K)
    c.rect(8, 3, 11, 9, K)
    c.poly([(5, 9), (14, 9), (14, 13), (9.5, 17), (5, 13)], K)
    c.rect(9, 10, 10, 13, W)


def water(c):
    c.poly([(9, 1), (14, 10), (4, 10)], K)
    c.disc(9, 11, 5, K)
    c.disc(7, 11, 1.4, W)


def house(c):
    c.poly([(9, 1), (17, 8), (1, 8)], K)
    c.rect(3, 8, 15, 16, K)
    c.rect(8, 11, 11, 16, W)


def volcano(c):
    """A cone with a notched crater, a lava run and a smoke puff."""
    c.poly([(1, 16), (6, 6), (12, 6), (17, 16)], K)
    c.poly([(7, 6), (11, 6), (9, 8)], None)
    c.line(9, 9, 7, 14, W, 1.2)
    c.disc(10, 2.5, 2.2, K); c.disc(13.5, 1.8, 1.6, K)


def walk(c):
    c.disc(10, 2, 2, K)
    c.rect(8, 4, 12, 10, K)
    c.line(9, 10, 6, 16, K, 2.0); c.line(11, 10, 14, 16, K, 2.0)
    c.line(8, 5, 5, 9, K, 1.6); c.line(12, 5, 15, 9, K, 1.6)


def paint(c):
    c.line(15, 1, 9, 8, K, 2.0)                 # handle
    c.rect(6, 7, 11, 10, K)                     # ferrule
    c.poly([(5, 10), (12, 10), (11, 15), (6, 16)], K)
    c.rect(7, 8, 10, 9, W)


def entrance(c):
    c.rect(2, 3, 5, 16, K); c.rect(13, 3, 16, 16, K)
    c.rect(2, 3, 16, 6, K)
    c.poly([(1, 3), (9, -1), (17, 3)], K)
    c.rect(6, 4, 12, 5, W)


def hand_open(c):
    for x, top in ((4, 3), (7, 1), (10, 1), (13, 3)):
        c.rect(x, top, x + 2, 10, K)
    c.rect(4, 9, 16, 18, K)
    c.poly([(1, 9), (4, 11), (4, 15), (1, 12)], K)


def hand_closed(c):
    """A fist: four knuckles over the palm, the thumb folded across."""
    for x in (4, 7, 10, 13):
        c.disc(x + 1.5, 8, 1.7, K)
    c.rect(4, 8, 16, 18, K)
    c.rect(2, 10, 4, 15, K)
    for x in (6, 9, 12):
        c.set(x, 9, W); c.set(x, 10, W)
    c.rect(4, 12, 10, 13, W)


def bulldozer(c):
    c.rect(5, 6, 15, 12, K)                     # body
    c.rect(9, 2, 14, 6, K); c.rect(10, 3, 13, 5, W)   # cab and window
    c.rect(4, 12, 16, 16, K)                    # tracks
    for x in (6, 9, 12):
        c.rect(x, 13, x + 2, 15, W)
    c.poly([(1, 6), (3.5, 6), (4, 16), (1, 17)], K)    # blade


CURSORS = (
    Cursor("arrow", (1, 1), arrow),
    Cursor("blank", (0, 0), blank),
    Cursor("upArrow", (8, 1), up_arrow),
    Cursor("upDownArrow", (8, 12), up_down_arrow),
    Cursor("handPoint", (6, 1), hand_point),
    Cursor("zzz", (3, 2), zzz),
    Cursor("diagonalArrows", (9, 9), diagonal_arrows),
    Cursor("picker", (1, 19), picker),
    Cursor("treeDown", POINTER_TIP, _tool(tree)),
    Cursor("fountainDown", POINTER_TIP, _tool(fountain)),
    Cursor("statueDown", POINTER_TIP, _tool(statue)),
    Cursor("benchDown", POINTER_TIP, _tool(bench)),
    Cursor("crossHair", (9, 9), cross_hair),
    Cursor("binDown", POINTER_TIP, _tool(bin_)),
    Cursor("lamppostDown", POINTER_TIP, _tool(lamppost)),
    Cursor("fenceDown", POINTER_TIP, _tool(fence)),
    Cursor("flowerDown", POINTER_TIP, _tool(flower)),
    Cursor("pathDown", POINTER_TIP, _tool(path_tile)),
    Cursor("digDown", POINTER_TIP, _tool(dig)),
    Cursor("waterDown", POINTER_TIP, _tool(water)),
    Cursor("houseDown", POINTER_TIP, _tool(house)),
    Cursor("volcanoDown", POINTER_TIP, _tool(volcano)),
    Cursor("walkDown", POINTER_TIP, _tool(walk)),
    Cursor("paintDown", POINTER_TIP, _tool(paint)),
    Cursor("entranceDown", POINTER_TIP, _tool(entrance)),
    Cursor("handOpen", (10, 12), hand_open),
    Cursor("handClosed", (10, 12), hand_closed),
    Cursor("bulldozer", (1, 16), bulldozer),
)


def render(cursor):
    """(ink, mask): 32 x 32 rows of booleans. Black = ink; white = mask without ink."""
    c = Canvas(SIZE, SIZE)
    cursor.draw(c)
    ink = [[c.px[y][x] == K for x in range(SIZE)] for y in range(SIZE)]
    shape = [[c.px[y][x] is not None for x in range(SIZE)] for y in range(SIZE)]
    mask = [[any(shape[y + dy][x + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                 if 0 <= y + dy < SIZE and 0 <= x + dx < SIZE) for x in range(SIZE)] for y in range(SIZE)]
    return ink, mask


def _bytes(bits):
    out = []
    for row in bits:
        for i in range(0, SIZE, 8):
            out.append(sum(1 << (7 - k) for k in range(8) if row[i + k]))
    return out


def _array(values):
    lines = []
    for i in range(0, len(values), 16):
        lines.append("            " + ", ".join("0x%02X" % v for v in values[i:i + 16]) + ",")
    return "\n".join(lines)


HEADER = """/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

// Generated by tools/zoo-art/make_cursors.py from tools/zoo-art/base_gfx/cursors.py (M15, D-2517). Do not edit.
// Open cursors for ZOO_NO_RCT2 mode, drawn for this project; nothing here derives from RCT2 data.

#include "ZooCursorData.h"

#include <array>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/interface/Cursors.h>

namespace OpenRCT2::Ui
{
    static constexpr std::array<CursorData, %d> kZooCursorData = { {
"""

FOOTER = """    } };

    const CursorData* getZooCursorData(CursorID cursorId)
    {
        if (cursorId == CursorID::undefined || cursorId == CursorID::count)
            return nullptr;
        return &kZooCursorData[EnumValue(cursorId)];
    }

    const CursorData* selectCursorData(CursorID cursorId, bool noRCT2Mode)
    {
        return noRCT2Mode ? getZooCursorData(cursorId) : getCursorData(cursorId);
    }
} // namespace OpenRCT2::Ui
"""


def cpp_source():
    parts = [HEADER % len(CURSORS)]
    for cursor in CURSORS:
        ink, mask = render(cursor)
        data = [[i and m for i, m in zip(ir, mr)] for ir, mr in zip(ink, mask)]
        parts.append("        // %s\n        {\n            { %d, %d },\n            {\n%s\n            },\n            {\n%s\n"
                     "            },\n        },\n" % (cursor.name, cursor.hotspot[0], cursor.hotspot[1],
                                                       _array(_bytes(data)), _array(_bytes(mask))))
    parts.append(FOOTER)
    return "".join(parts)
