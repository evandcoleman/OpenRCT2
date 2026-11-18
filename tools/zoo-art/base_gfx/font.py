"""The open sprite font for ZOO_NO_RCT2 mode (M15 step 11, D-2518).

Drawn for this project, pixel by pixel: no glyph is read, traced or sampled from any other font. The engine keeps its
sprite font in fonts.dat (`SPR_FONTS_BEGIN`, three styles of `SPR_FONTS_GLYPH_COUNT` glyphs: small, medium, tiny);
open mode overlays every slot listed here and blanks the rest (Drawing.Sprite.cpp).

Slot `s` < 224 shows code point `s + 32`, except where the RCT2 code page puts something else (`CSCHAR`, mirrored from
src/openrct2/rct12/CSChar.h); slots from `EXTRAS_FIRST` follow the `SPR_FONTS_*` enum (src/openrct2/SpriteIds.h).
Cyrillic slots stay blank: a Cyrillic-script language keeps the TrueType font (D-2518).

Glyphs are character maps (`#` ink) from the cap-height row down; accented letters are composed from their Unicode
decomposition. A glyph sprite carries the text palette roles (Drawing.String.cpp): 1 the fill, 2 a one-pixel outline
and 3 a one-pixel shadow down-right, which outlined and inset (disabled) text colour in.
"""
import unicodedata
from collections import namedtuple

STYLES = ("small", "medium", "tiny")
LINE_HEIGHT = {"small": 10, "medium": 10, "tiny": 6}
CAP_TOP = {"small": 1, "medium": 1, "tiny": 0}
BASELINE = {"small": 7, "medium": 7, "tiny": 4}
X_TOP = {"small": 3, "medium": 3, "tiny": 1}
FILL, OUTLINE, SHADOW = 1, 2, 3

Glyph = namedtuple("Glyph", "width body")

# RCT2 code page positions the engine maps other characters to (CSChar.h): code -> (enumerator, what we draw).
CSCHAR = {
    0x22: ("quoteClose", "”"), 0x9F: ("aOgonekUc", "Ą"), 0xA0: ("up", "▲"),
    0xA2: ("cAcuteUc", "Ć"), 0xA6: ("eOgonekUc", "Ę"), 0xA7: ("lStrokeUc", "Ł"),
    0xAA: ("down", "▼"), 0xAC: ("tick", "✓"), 0xAD: ("cross", "×"), 0xAF: ("right", "▶"),
    0xB1: ("railway", "{railway}"), 0xB4: ("quoteOpen", "“"), 0xB5: ("euro", "€"),
    0xB6: ("road", "{road}"), 0xB7: ("air", "{air}"), 0xB8: ("water", "{water}"),
    0xB9: ("superscriptMinusOne", "⁻¹"), 0xBA: ("bullet", "•"), 0xBC: ("smallUp", "{smallUp}"),
    0xBD: ("smallDown", "{smallDown}"), 0xBE: ("left", "◀"), 0xC6: ("nAcuteUc", "Ń"),
    0xD0: ("sAcuteUc", "Ś"), 0xD7: ("zAcuteUc", "Ź"), 0xD8: ("zDotUc", "Ż"),
    0xDD: ("aOgonek", "ą"), 0xDE: ("cAcute", "ć"), 0xE6: ("eOgonek", "ę"),
    0xF0: ("nAcute", "ń"), 0xF4: ("oCircumflex", "ô"), 0xF7: ("lStroke", "ł"),
    0xF8: ("sAcute", "ś"), 0xFE: ("zAcute", "ź"), 0xFD: ("zDot", "ż"),
}
# ASCII positions the engine never reaches: { | } ~ have their own slots below.
UNREACHED_ASCII = {0x7B, 0x7C, 0x7D, 0x7E}
FIRST_CODE, LAST_CODE = 0x20, 0xFF

CYRILLIC = (["CYRILLIC_UKRAINIAN_IE_UPPER"]
            + ["CYRILLIC_%s_UPPER" % n for n in ("BE GHE DE ZHE ZE I SHORT_I EL PE U EF TSE CHE SHA SHCHA HARD_SIGN "
                                                 "YERU SOFT_SIGN E YU YA").split()]
            + ["CYRILLIC_%s_LOWER" % n for n in ("BE VE GHE DE ZHE ZE I SHORT_I KA EL EM EN PE TE EF TSE CHE SHA "
                                                 "SHCHA HARD_SIGN YERU SOFT_SIGN E YU YA").split()]
            + ["CYRILLIC_UKRAINIAN_IE_LOWER", "CYRILLIC_GHE_UPTURN_UPPER", "CYRILLIC_GHE_UPTURN_LOWER"])
EXTRAS_FIRST = 224
EXTRAS = ([("AE_UPPER", "Æ"), ("AE_LOWER", "æ"), ("O_STROKE_UPPER", "Ø"),
           ("O_STROKE_LOWER", "ø")]
          + [(name, None) for name in CYRILLIC]
          + [("WON_SIGN", "₩"), ("HRYVNIA_SIGN", "₴"), ("GERMAN_OPENQUOTES", "„"),
             ("GUILDER_SIGN", "ƒ"), ("G_BREVE_UPPER", "Ğ"), ("I_WITH_DOT_UPPER", "İ"),
             ("S_CEDILLA_UPPER", "Ş"), ("G_BREVE_LOWER", "ğ"), ("I_WITHOUT_DOT_LOWER", "ı"),
             ("S_CEDILLA_LOWER", "ş"), ("INTERPUNCT", "·"), ("A_BREVE_UPPER", "Ă"),
             ("T_COMMA_UPPER", "Ț"), ("T_COMMA_LOWER", "ț"), ("ELLIPSIS", "…"),
             ("TIRONIAN_ET", "⁊"), ("C_CARON_UPPER", "Č"), ("C_CARON_LOWER", "č"),
             ("Y_ACUTE_UPPER", "Ý"), ("Y_ACUTE_LOWER", "ý"), ("O_DOUBLE_ACUTE_UPPER", "Ő"),
             ("O_DOUBLE_ACUTE_LOWER", "ő"), ("OE_UPPER", "Œ"), ("OE_LOWER", "œ"),
             ("U_DOUBLE_ACUTE_UPPER", "Ű"), ("U_DOUBLE_ACUTE_LOWER", "ű"), ("D_CARON_UPPER", "Ď"),
             ("D_CARON_LOWER", "ď"), ("E_CARON_UPPER", "Ě"), ("E_CARON_LOWER", "ě"),
             ("N_CARON_UPPER", "Ň"), ("N_CARON_LOWER", "ň"), ("R_CARON_UPPER", "Ř"),
             ("R_CARON_LOWER", "ř"), ("S_CARON_UPPER", "Š"), ("S_CARON_LOWER", "š"),
             ("T_CARON_UPPER", "Ť"), ("T_CARON_LOWER", "ť"), ("U_RING_UPPER", "Ů"),
             ("U_RING_LOWER", "ů"), ("W_CIRCUMFLEX_UPPER", "Ŵ"), ("W_CIRCUMFLEX_LOWER", "ŵ"),
             ("Y_CIRCUMFLEX_UPPER", "Ŷ"), ("Y_CIRCUMFLEX_LOWER", "ŷ"), ("Z_CARON_UPPER", "Ž"),
             ("Z_CARON_LOWER", "ž"), ("ROUBLE_SIGN", "₽"), ("C_CIRCUMFLEX_UPPER", "Ĉ"),
             ("C_CIRCUMFLEX_LOWER", "ĉ"), ("G_CIRCUMFLEX_UPPER", "Ĝ"), ("G_CIRCUMFLEX_LOWER", "ĝ"),
             ("H_CIRCUMFLEX_UPPER", "Ĥ"), ("H_CIRCUMFLEX_LOWER", "ĥ"), ("J_CIRCUMFLEX_UPPER", "Ĵ"),
             ("J_CIRCUMFLEX_LOWER", "ĵ"), ("S_CIRCUMFLEX_UPPER", "Ŝ"), ("S_CIRCUMFLEX_LOWER", "ŝ"),
             ("U_BREVE_UPPER", "Ŭ"), ("U_BREVE_LOWER", "ŭ"), ("LEFT_BRACE", "{"),
             ("VERTICAL_BAR", "|"), ("RIGHT_BRACE", "}"), ("TILDE", "~"), ("EYE", "\U0001f441")])
GLYPH_COUNT = EXTRAS_FIRST + len(EXTRAS)

# Languages whose every string the font draws (proved through the engine's mapping in ZooFontTests.cpp); any other
# sprite-font language keeps the TrueType font in open mode: ru-RU and uk-UA (Cyrillic), da-DK (U+2011) and gl-ES
# (U+200B), whose files use characters the engine's sprite font has no slot for.
LANGUAGES = ("ca-ES", "cs-CZ", "de-DE", "en-GB", "en-US", "eo-ZZ", "es-ES", "fi-FI", "fr-CA", "fr-FR", "ga-IE",
             "hu-HU", "it-IT", "nb-NO", "nl-NL", "pl-PL", "pt-BR", "sv-SE", "tr-TR")


def _maps(text):
    """`char rows|rows|...` lines -> {char: [rows]}; `\\s` names the space."""
    out = {}
    for line in text.strip().splitlines():
        key, rows = line.split()
        if key == "\\s":
            key = " "
        elif key.startswith(("\\u", "\\U")):
            key = key.encode("ascii").decode("unicode_escape")
        out[key] = rows.split("|")
    return out


# 7 rows from the cap height (row 1) to the baseline (row 7); x-height letters start 2 rows down; descenders add 2.
SMALL = _maps(r"""
\s ..
A .###.|#...#|#...#|#####|#...#|#...#|#...#
B ####.|#...#|#...#|####.|#...#|#...#|####.
C .###.|#...#|#....|#....|#....|#...#|.###.
D ####.|#...#|#...#|#...#|#...#|#...#|####.
E #####|#....|#....|####.|#....|#....|#####
F #####|#....|#....|####.|#....|#....|#....
G .###.|#...#|#....|#.###|#...#|#...#|.####
H #...#|#...#|#...#|#####|#...#|#...#|#...#
I ###|.#.|.#.|.#.|.#.|.#.|###
J ...#|...#|...#|...#|#..#|#..#|.##.
K #...#|#..#.|#.#..|##...|#.#..|#..#.|#...#
L #...|#...|#...|#...|#...|#...|####
M #...#|##.##|#.#.#|#.#.#|#...#|#...#|#...#
N #...#|##..#|##..#|#.#.#|#..##|#..##|#...#
O .###.|#...#|#...#|#...#|#...#|#...#|.###.
P ####.|#...#|#...#|####.|#....|#....|#....
Q .###.|#...#|#...#|#...#|#.#.#|#..#.|.##.#
R ####.|#...#|#...#|####.|#.#..|#..#.|#...#
S .###.|#...#|#....|.###.|....#|#...#|.###.
T #####|..#..|..#..|..#..|..#..|..#..|..#..
U #...#|#...#|#...#|#...#|#...#|#...#|.###.
V #...#|#...#|#...#|#...#|.#.#.|.#.#.|..#..
W #...#|#...#|#...#|#.#.#|#.#.#|##.##|#...#
X #...#|#...#|.#.#.|..#..|.#.#.|#...#|#...#
Y #...#|#...#|.#.#.|..#..|..#..|..#..|..#..
Z #####|....#|...#.|..#..|.#...|#....|#####
0 .##.|#..#|#..#|#..#|#..#|#..#|.##.
1 .#.|##.|.#.|.#.|.#.|.#.|###
2 .##.|#..#|...#|..#.|.#..|#...|####
3 ###.|...#|...#|.##.|...#|...#|###.
4 ..#.|.##.|#.#.|#.#.|####|..#.|..#.
5 ####|#...|###.|...#|...#|#..#|.##.
6 .##.|#...|#...|###.|#..#|#..#|.##.
7 ####|...#|...#|..#.|..#.|.#..|.#..
8 .##.|#..#|#..#|.##.|#..#|#..#|.##.
9 .##.|#..#|#..#|.###|...#|...#|.##.
a ....|....|.##.|...#|.###|#..#|.###
b #...|#...|###.|#..#|#..#|#..#|###.
c ...|...|.##|#..|#..|#..|.##
d ...#|...#|.###|#..#|#..#|#..#|.###
e ....|....|.##.|#..#|####|#...|.##.
f .##|.#.|###|.#.|.#.|.#.|.#.
g ....|....|.###|#..#|#..#|#..#|.###|...#|.##.
h #...|#...|###.|#..#|#..#|#..#|#..#
i #|.|#|#|#|#|#
j .#|..|.#|.#|.#|.#|.#|.#|#.
k #...|#...|#..#|#.#.|##..|#.#.|#..#
l #.|#.|#.|#.|#.|#.|.#
m .....|.....|####.|#.#.#|#.#.#|#.#.#|#.#.#
n ....|....|###.|#..#|#..#|#..#|#..#
o ....|....|.##.|#..#|#..#|#..#|.##.
p ....|....|###.|#..#|#..#|#..#|###.|#...|#...
q ....|....|.###|#..#|#..#|#..#|.###|...#|...#
r ...|...|#.#|##.|#..|#..|#..
s ....|....|.###|#...|.##.|...#|###.
t ...|.#.|###|.#.|.#.|.#.|..#
u ....|....|#..#|#..#|#..#|#..#|.###
v .....|.....|#...#|#...#|.#.#.|.#.#.|..#..
w .....|.....|#...#|#...#|#.#.#|#.#.#|.#.#.
x .....|.....|#...#|.#.#.|..#..|.#.#.|#...#
y ....|....|#..#|#..#|#..#|#..#|.###|...#|.##.
z ....|....|####|...#|.##.|#...|####
ı .|.|#|#|#|#|#
ȷ ..|..|.#|.#|.#|.#|.#|.#|#.
! #|#|#|#|#|.|#
# .....|.#.#.|#####|.#.#.|#####|.#.#.
$ ..#..|.####|#.#..|.###.|..#.#|####.|..#..
% ##..#|##.#.|...#.|..#..|.#...|.#.##|#..##
& .##..|#..#.|#.#..|.#...|#.#.#|#..#.|.##.#
' ##|.#|#.
` .#|#.|##
” ##.##|.#..#|#..#.
“ .#..#|#..#.|##.##
( .#|#.|#.|#.|#.|#.|.#
) #.|.#|.#|.#|.#|.#|#.
* ...|#.#|.#.|###|.#.|#.#
+ .....|.....|..#..|..#..|#####|..#..|..#..
, ..|..|..|..|..|..|.#|#.
- ...|...|...|...|###
. .|.|.|.|.|.|#
/ ..#|..#|.#.|.#.|.#.|#..|#..
: .|.|#|.|.|.|#
; ..|..|.#|..|..|..|.#|#.
< ...|..#|.#.|#..|.#.|..#
= ...|...|...|###|...|###
> ...|#..|.#.|..#|.#.|#..
? .##.|#..#|...#|..#.|.#..|....|.#..
@ .###.|#...#|#.###|#.#.#|#.##.|#....|.###.
[ ##|#.|#.|#.|#.|#.|##
\ #..|#..|.#.|.#.|.#.|..#|..#
] ##|.#|.#|.#|.#|.#|##
^ .#.|#.#
_ ....|....|....|....|....|....|....|####
{ ..#|.#.|.#.|#..|.#.|.#.|..#
| #|#|#|#|#|#|#|#|#
} #..|.#.|.#.|..#|.#.|.#.|#..
~ ....|....|....|.#.#|#.#.
▲ ..#..|.###.|#####|..#..|..#..|..#..|..#..
▼ ..#..|..#..|..#..|..#..|#####|.###.|..#..
▶ .....|..#..|..##.|#####|..##.|..#..
◀ .....|..#..|.##..|#####|.##..|..#..
{smallUp} ...|...|...|.#.|###
{smallDown} ...|...|...|###|.#.
✓ .....|.....|....#|...##|#.##.|.##..|..#..
× .....|.....|#...#|.#.#.|..#..|.#.#.|#...#
€ ..###|.#...|####.|.#...|####.|.#...|..###
{road} #...#|#.#.#|#...#|#.#.#|#...#|#.#.#|#...#
{railway} #...#|#####|#...#|#####|#...#|#####|#...#
{air} ...#...|...#...|#######|..###..|...#...|..###..
{water} .....|.#..#|#.##.|.....|.#..#|#.##.
⁻¹ ...#|##.#|...#|...#
• ..|..|..|##|##
£ ..##.|.#..#|.#...|####.|.#...|.#...|#####
¥ #...#|.#.#.|..#..|#####|..#..|#####|..#..
¤ .....|#...#|.###.|.#.#.|.###.|#...#
¡ .|.|#|.|#|#|#|#|#
¿ ....|....|..#.|....|..#.|.#..|#..#|.##.
¨ #.#
© .#####.|#.....#|#..##.#|#.#...#|#..##.#|#.....#|.#####.
® .#####.|#.....#|#.##..#|#.#.#.#|#.##..#|#.#.#.#|.#####.
« ......|......|..#..#|.#..#.|#..#..|.#..#.|..#..#
» ......|......|#..#..|.#..#.|..#..#|.#..#.|#..#..
° .#.|#.#|.#.
² ##.|..#|.#.|#..|###
³ ###|..#|.##|..#|###
· .|.|.|.|#
… .....|.....|.....|.....|.....|.....|#.#.#
⁊ ....|....|####|...#|...#|..#.|..#.
„ ......|......|......|......|......|......|##.##|.#..#|#..#.
ƒ ..##|.#..|.#..|####|.#..|.#..|.#..|.#..|#...
₩ #...#|#...#|#####|#.#.#|#####|.#.#.|.#.#.
₴ .###.|#...#|#####|..#..|#####|#...#|.###.
₽ .###.|.#..#|.#..#|####.|.#...|####.|.#...
\U0001f441 .......|..###..|.#...#.|#..#..#|.#...#.|..###..
Æ .####|#.#..|#.#..|#####|#.#..|#.#..|#.###
æ .......|.......|.##.##.|...#..#|.######|#..#...|.##.##.
Ø .####|#..##|#.#.#|#.#.#|#.#.#|##..#|####.
ø ....|....|.###|#.##|##.#|#..#|###.
Œ .####|#.#..|#.#..|#.###|#.#..|#.#..|.####
œ .......|.......|.##.##.|#..#..#|#..####|#..#...|.##.##.
ß .##.|#..#|#..#|#.#.|#..#|#..#|#.#.
Ł .#...|.#...|.#.#.|.##..|##...|.#...|.####
ł .#.|.#.|.##|##.|.#.|.#.|..#
""")

# 5 rows from the cap height (row 0) to the baseline (row 4); x-height 4; descenders add 1.
TINY = _maps(r"""
\s .
A .#.|#.#|###|#.#|#.#
B ##.|#.#|##.|#.#|##.
C .##|#..|#..|#..|.##
D ##.|#.#|#.#|#.#|##.
E ###|#..|##.|#..|###
F ###|#..|##.|#..|#..
G .##|#..|#.#|#.#|.##
H #.#|#.#|###|#.#|#.#
I ###|.#.|.#.|.#.|###
J ..#|..#|..#|#.#|.#.
K #.#|#.#|##.|#.#|#.#
L #..|#..|#..|#..|###
M #...#|##.##|#.#.#|#...#|#...#
N #..#|##.#|#.##|#..#|#..#
O .##.|#..#|#..#|#..#|.##.
P ##.|#.#|##.|#..|#..
Q .##.|#..#|#..#|#.#.|.#.#
R ##.|#.#|##.|#.#|#.#
S .##|#..|.#.|..#|##.
T ###|.#.|.#.|.#.|.#.
U #.#|#.#|#.#|#.#|###
V #.#|#.#|#.#|#.#|.#.
W #...#|#...#|#.#.#|##.##|#...#
X #.#|#.#|.#.|#.#|#.#
Y #.#|#.#|.#.|.#.|.#.
Z ###|..#|.#.|#..|###
0 .#.|#.#|#.#|#.#|.#.
1 .#|##|.#|.#|.#
2 ##.|..#|.#.|#..|###
3 ##.|..#|.#.|..#|##.
4 #.#|#.#|###|..#|..#
5 ###|#..|##.|..#|##.
6 .##|#..|##.|#.#|.#.
7 ###|..#|.#.|.#.|.#.
8 .#.|#.#|.#.|#.#|.#.
9 .#.|#.#|.##|..#|##.
a ...|.##|#.#|#.#|.##
b #..|##.|#.#|#.#|##.
c ...|.##|#..|#..|.##
d ..#|.##|#.#|#.#|.##
e ...|.#.|###|#..|.##
f .#|#.|##|#.|#.
g ...|.##|#.#|.##|..#|##.
h #..|##.|#.#|#.#|#.#
i #|.|#|#|#
j .#|..|.#|.#|.#|#.
k #..|#.#|##.|#.#|#.#
l #.|#.|#.|#.|.#
m .....|####.|#.#.#|#.#.#|#.#.#
n ...|##.|#.#|#.#|#.#
o ....|.##.|#..#|#..#|.##.
p ...|##.|#.#|##.|#..|#..
q ...|.##|#.#|.##|..#|..#
r ..|##|#.|#.|#.
s ...|.##|#..|..#|##.
t #.|##|#.|#.|.#
u ...|#.#|#.#|#.#|.##
v ...|#.#|#.#|#.#|.#.
w .....|#...#|#.#.#|#.#.#|.#.#.
x ...|#.#|.#.|.#.|#.#
y ...|#.#|#.#|.##|..#|##.
z ...|###|.#.|#..|###
ı .|.|#|#|#
ȷ ..|..|.#|.#|.#|#.
! #|#|#|.|#
# #.#|###|#.#|###|#.#
$ .##|##.|.#.|.##|##.
% #.#|..#|.#.|#..|#.#
& .#.|#.#|.#.|#.#|.##
' .#|#.
` #.|.#
” .#.#|#.#.
“ #.#.|.#.#
( .#|#.|#.|#.|.#
) #.|.#|.#|.#|#.
* ...|#.#|.#.|#.#
+ ...|.#.|###|.#.
, ..|..|..|..|.#|#.
- ...|...|###
. .|.|.|.|#
/ ..#|..#|.#.|#..|#..
: .|#|.|#
; ..|.#|..|.#|#.
< ..#|.#.|#..|.#.|..#
= ...|###|...|###
> #..|.#.|..#|.#.|#..
? ##.|..#|.#.|...|.#.
@ .##.|#.##|#.##|#...|.##.
[ ##|#.|#.|#.|##
\ #..|#..|.#.|..#|..#
] ##|.#|.#|.#|##
^ .#.|#.#
_ ...|...|...|...|...|###
{ ..#|.#.|##.|.#.|..#
| #|#|#|#|#|#
} #..|.#.|.##|.#.|#..
~ ....|.#.#|#.#.
▲ ..#..|.###.|#####|..#..|..#..
▼ ..#..|..#..|#####|.###.|..#..
▶ #..|##.|###|##.|#..
◀ ..#|.##|###|.##|..#
{smallUp} ...|...|.#.|###
{smallDown} ...|...|###|.#.
✓ ....|...#|..#.|#.#.|.#..
× ...|#.#|.#.|#.#
€ .###|#...|###.|#...|.###
{road} #...#|#.#.#|#...#|#.#.#|#...#
{railway} #.#|###|#.#|###|#.#
{air} ..#..|..#..|#####|.###.|..#..
{water} .#..#|#.##.|.....|.#..#|#.##.
⁻¹ ...#|##.#|...#
• ..|..|##|##
£ ..#.|.#.#|###.|.#..|####
¥ #.#|.#.|###|.#.|###
¤ ...|#.#|.#.|#.#
¡ .|#|.|#|#|#
¿ ...|.#.|...|.#.|#..|.##
¨ #.#
© .###.|#..##|#.#.#|#..##|.###.
® .###.|#.#.#|#..##|#.#.#|.###.
« ....|.#.#|#.#.|.#.#
» ....|#.#.|.#.#|#.#.
° .#.|#.#|.#.
² ##|.#|#.|##
³ ##|.#|.#|##
· .|.|#
… .....|.....|.....|.....|#.#.#
⁊ ...|...|###|..#|.#.
„ ....|....|....|....|.#.#|#.#.
ƒ .##|.#.|###|.#.|.#.|#..
₩ #...#|#.#.#|#####|#.#.#|.#.#.
₴ .##.|#..#|####|.#..|####
₽ ##.|#.#|##.|###|#..
\U0001f441 .....|.###.|#.#.#|.###.
Æ .###|#.#.|###.|#.#.|#.##
æ .....|##.#.|..###|.###.|##.##
Ø .###|#.##|##.#|#..#|###.
ø ....|.###|#.##|##.#|###.
Œ .###|#.#.|#.##|#.#.|.###
œ .....|.#.#.|#.###|#.#..|.#.##
ß .#.|#.#|##.|#.#|#.#
Ł .#..|.#..|.##.|##..|.###
ł .#.|.#.|.##|##.|..#
""")

ACCENTS = {
    "small": {
        "grave": "#.|.#", "acute": ".#|#.", "circumflex": ".#.|#.#", "tilde": ".#.#|#.#.", "macron": "###",
        "breve": "#..#|.##.", "dot": "#", "diaeresis": "#.#", "ring": ".#.|#.#|.#.", "double_acute": ".#..#|#..#.",
        "caron": "#.#|.#.", "comma": ".#|#.", "cedilla": ".#|#.", "ogonek": "#.|.#", "apostrophe": ".#|#.",
    },
    "tiny": {
        "grave": "#.|.#", "acute": ".#|#.", "circumflex": ".#.|#.#", "tilde": ".##|##.", "macron": "###",
        "breve": "#.#|.#.", "dot": "#", "diaeresis": "#.#", "ring": ".#.|#.#|.#.", "double_acute": ".#.#|#.#.",
        "caron": "#.#|.#.", "comma": ".#|#.", "cedilla": ".#|#.", "ogonek": "#.|.#", "apostrophe": "#|#",
    },
    # Even widths, so a symmetric mark centres exactly on medium's even-width letters.
    "medium": {
        "grave": "##.|.##", "acute": ".##|##.", "circumflex": "..##..|##..##", "tilde": ".##.##|##.##.",
        "macron": "####", "breve": "##..##|.####.", "dot": "##", "diaeresis": "##..##", "ring": "..##..|##..##|..##..",
        "double_acute": ".##.##|##.##.", "caron": "##..##|..##..", "comma": ".##|##.", "cedilla": ".##|##.",
        "ogonek": "##.|.##", "apostrophe": ".##|##.",
    },
}
MARKS = {"0300": "grave", "0301": "acute", "0302": "circumflex", "0303": "tilde", "0304": "macron", "0306": "breve",
         "0307": "dot", "0308": "diaeresis", "030A": "ring", "030B": "double_acute", "030C": "caron", "0326": "comma",
         "0327": "cedilla", "0328": "ogonek"}
BELOW = {"comma", "cedilla"}
DOTLESS = {"i": "ı", "j": "ȷ"}
CARON_AS_APOSTROPHE = {"d", "t"}
# Medium is small made bold (_bold), except where smearing right throws a centred diagonal off centre: these are
# drawn by hand with the same rows and the same strokes, two pixels wide and mirror-symmetric. Accented medium
# letters are composed from the medium letter and the medium marks, like the other styles.
MEDIUM = _maps(r"""
v .......|.......|##...##|##...##|.##.##.|.##.##.|..###..
w ........|........|##....##|##....##|##.##.##|##.##.##|.##..##.
x .......|.......|##...##|.##.##.|..###..|.##.##.|##...##
M ##....##|###..###|##.##.##|##.##.##|##....##|##....##|##....##
V ##...##|##...##|##...##|##...##|.##.##.|.##.##.|..###..
W ##....##|##....##|##....##|##.##.##|##.##.##|###..###|##....##
X ##...##|##...##|.##.##.|..###..|.##.##.|##...##|##...##
Y ##....##|##....##|.##..##.|..####..|...##...|...##...|...##...
* ......|##..##|..##..|######|..##..|##..##
^ ..##..|##..##
× .......|.......|##...##|.##.##.|..###..|.##.##.|##...##
¥ ##....##|.##..##.|..####..|########|...##...|########|...##...
° .###.|##.##|.###.
₩ ##....##|##....##|########|##.##.##|########|.##..##.|.##..##.
""")
MAPS = {"small": SMALL, "medium": MEDIUM, "tiny": TINY}


def _pixels(rows, top):
    return {(x, top + y) for y, row in enumerate(rows) for x, ch in enumerate(row) if ch == "#"}


def _from_map(style, char):
    rows = MAPS[style][char]
    return Glyph(max(len(r) for r in rows), frozenset(_pixels(rows, CAP_TOP[style])))


def _decompose(char):
    parts = unicodedata.decomposition(char).split()
    if len(parts) != 2 or parts[0].startswith("<") or parts[1] not in MARKS:
        raise KeyError("no glyph for %r" % char)
    return chr(int(parts[0], 16)), MARKS[parts[1]]


def _compose(style, char):
    base_char, mark = _decompose(char)
    if mark == "caron" and base_char in CARON_AS_APOSTROPHE:
        mark = "apostrophe"
    if mark not in BELOW and mark != "ogonek":
        base_char = DOTLESS.get(base_char, base_char)
    base = render(style, base_char)
    rows = ACCENTS[style][mark].split("|")
    acc_w, acc_h = max(len(r) for r in rows), len(rows)
    xs = [x for x, _ in base.body]
    ys = [y for _, y in base.body]
    left, right, top = min(xs), max(xs), min(ys)
    if mark in BELOW:
        x0, y0 = (left + right + 1 - acc_w) // 2, BASELINE[style] + 1
    elif mark == "ogonek":
        x0, y0 = right - 1, BASELINE[style] + 1
    elif mark == "apostrophe":
        x0, y0 = right + 2, CAP_TOP[style]
    else:
        gap = 1 if style != "tiny" and top > CAP_TOP[style] else 0
        x0, y0 = (left + right + 1 - acc_w) // 2, top - gap - acc_h
    accent = {(x0 + x, y) for x, y in _pixels(rows, y0)}
    shift = -min(0, x0)
    body = frozenset((x + shift, y) for x, y in base.body | accent)
    return Glyph(max(base.width + shift, max(x for x, _ in body) + 1), body)


def _composed(char):
    """Whether `char` is drawn as a letter plus a mark (token glyphs such as {road} are named, not characters)."""
    if len(char) != 1:
        return False
    try:
        _decompose(char)
    except KeyError:
        return False
    return True


def _bold(small):
    """The medium (bold) glyph: a blank column opens at every one-pixel gap, then every pixel smears one to the right,
    so strokes double while every gap stays open."""
    if not small.body:
        return small
    gaps = sorted({x + 1 for x, y in small.body if (x + 2, y) in small.body and (x + 1, y) not in small.body})
    shifted = {(x + sum(1 for g in gaps if g <= x), y) for x, y in small.body}
    return Glyph(small.width + len(gaps) + 1, frozenset(shifted | {(x + 1, y) for x, y in shifted}))


def render(style, char):
    """The Glyph for `char`: cell width and ink pixels (x from the pen, y from the top of the line)."""
    if style == "medium" and char not in MEDIUM:
        return _compose(style, char) if _composed(char) else _bold(render("small", char))
    if char in MAPS[style]:
        return _from_map(style, char)
    return _compose(style, char)


def sprite(style, char):
    """(rows of palette indices, w, h, x offset, y offset): the fill with its outline and shadow; xOffset 0 makes the
    engine's advance (width + 2 * xOffset - 1) the cell width plus a one-pixel gap."""
    g = render(style, char)
    w = g.width + 2
    if not g.body:
        return [[None] * w], w, 1, 0, 0
    body = {(x + 1, y) for x, y in g.body}
    shadow = {(x + 1, y + 1) for x, y in body} - body
    ring = {(x + dx, y + dy) for x, y in body for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - body - shadow
    top = min(y for _, y in body) - 1
    bottom = max(y for _, y in body) + 1
    roles = {**{p: OUTLINE for p in ring}, **{p: SHADOW for p in shadow}, **{p: FILL for p in body}}
    rows = [[roles.get((x, y)) for x in range(w)] for y in range(top, bottom + 1)]
    return rows, w, bottom - top + 1, 0, top


def run(style, text):
    """Ink of `text` set at the engine's advance: the cell width plus one."""
    pen, ink = 0, set()
    for char in text:
        g = render(style, char)
        ink |= {(pen + x, y) for x, y in g.body}
        pen += g.width + 1
    return frozenset(ink)


def slot_chars():
    """{slot: the character it shows} for every slot the font draws."""
    slots = {}
    for code in range(FIRST_CODE, LAST_CODE + 1):
        if code in CSCHAR:
            slots[code - FIRST_CODE] = CSCHAR[code][1]
        elif code < 0x7F and code not in UNREACHED_ASCII:
            slots[code - FIRST_CODE] = chr(code)
        elif code >= 0xA1:
            slots[code - FIRST_CODE] = chr(code)
    for i, (_, char) in enumerate(EXTRAS):
        if char is not None:
            slots[EXTRAS_FIRST + i] = char
    return slots


def build():
    """(named sprites, the manifest `fonts` section)."""
    named, ranges = {}, []
    chars = slot_chars()
    for s, style in enumerate(STYLES):
        names = []
        for slot in range(GLYPH_COUNT):
            if slot in chars:
                name = "font.%s.%d" % (style, slot)
                named[name] = sprite(style, chars[slot])
                names.append(name)
            else:
                names.append(None)
        ranges.append({"start": s * GLYPH_COUNT, "sprites": names})
    return named, {"glyphCount": GLYPH_COUNT, "ranges": ranges, "languages": list(LANGUAGES)}
