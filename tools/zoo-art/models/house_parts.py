"""The exhibit-house exterior (M26, D-3746) as plain data: one 3 x 3 shell, dressed per theme. Pure Python, no bpy:
`house.py` builds these parts in Blender and `house_guards.py` reads them, so the sprites and the guards cannot drift
apart (the M20 stall rule, as the aquarium's `aquarium_parts.py`).

The shell is the aquarium's (D-3420): it fills the ride's 3 x 3 `flatTrack3x3` piece, parts authored in game units about
the centre tile's centre (x and y -48..48, z up from the track), drawn by the engine one tile column at a time, so no
face lies on a tile seam (x, y = +-16) and every coordinate is a whole unit. Every theme shares it:
  - a plinth with a light top course, corner piers and a slim pier astride each seam, so each face has three bays;
  - a solid wall with a display window in each bay, and the theme's motif behind the glass;
  - a fascia, a roof, and a two-faced sign on posts, readable in every rotation.
What tells the themes apart at a glance is their colour (an identity ramp each, D-3746), their sign glyph, the motif in
their windows and their roof:
  reptile       olive and sandstone, a stepped temple roof, a gecko on the sign, cacti and lizards in the windows;
  bird          white and teal, a stepped glass dome, a perched bird on the sign, birds on perches in the windows;
  nocturnal     dusk purple, a flat roof, a crescent moon and stars on the sign, eyes in dark windows;
  small_mammal  red brick and timber, a thatched gable, a mouse on the sign, a hamster in lit windows;
  jungle        green glass, a ribbed glass gable with palms growing through it, a leaf on the sign, leaves inside.
Colours are named palette shades (zoo_palette ramp, shade), converted to the linear RGB a Blender material takes.
"""
import math
from dataclasses import dataclass, field

HALF = 48.0
SEAMS = (-16.0, 16.0)
PIER = 10.0
WALL_IN = 3.0          # the wall stands this far inside the footprint edge; piers and bands are flush with the edge
CLEARANCE = 96.0       # kAquariumRTD.Heights.ClearanceHeight: every theme is a RIDE_TYPE_AQUARIUM object (D-3731)

PLINTH_TOP = 6.0
COURSE_TOP = 8.0
WALL_TOP = 38.0
FASCIA_TOP = 44.0
ROOF_TOP = 47.0

# The display window in each bay, in face units: u along the face from its -48 end, v up from the course top.
BAYS = ((13.0, 27.0), (37.0, 59.0), (69.0, 83.0))
WINDOW_V = (6.0, 24.0)

SIGN_X0, SIGN_X1 = -30.0, 30.0
SIGN_W, SIGN_H = 60, 26          # sign units: u along the field from its x0 end, v up
FIELD_HALF_DEPTH = 1.0
GLYPH_DEPTH = 1.0

PALETTE_FIRST, PALETTE_RAMP = 10, 12


def _palette():
    """The engine's palette, read the way zoo_palette reads it (no import: Blender's Python runs this module too)."""
    import os
    import re
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "src", "openrct2", "drawing",
                        "ImageImporter.h")
    with open(path) as fh:
        text = fh.read()
    start = text.index("StandardPalette = {")
    body = re.sub(r"//[^\n]*", "", text[start:text.index("} };", start)])
    entries = re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}", body)
    return tuple((int(r), int(g), int(b)) for b, g, r, _a in entries)


def linear(ramp, shade):
    """The linear RGB of a palette shade (ramp 0..17, shade 0..11): what a material needs to render near it."""
    def channel(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return tuple(round(channel(c), 4) for c in _palette()[PALETTE_FIRST + PALETTE_RAMP * ramp + shade])


# ---- part constructors ------------------------------------------------------------------------------------------

def box(name, x, y, z, colour, *tags):
    """An axis-aligned box spanning x = (x0, x1), y = (y0, y1), z = (z0, z1)."""
    return {"kind": "box", "name": name, "x": tuple(x), "y": tuple(y), "z": tuple(z), "colour": colour,
            "tags": set(tags)}


def gable(name, x, y, z, colour, *tags):
    """A roof prism with its ridge along x: eaves at z0 along y0 and y1, the ridge at z1 over the middle of y."""
    return {**box(name, x, y, z, colour, *tags), "kind": "gable"}


def extent(part):
    return (*part["x"], *part["y"], *part["z"])


# ---- sign glyphs: shapes rasterised on the sign's 1-unit grid ---------------------------------------------------

def _ellipse(cu, cv, ru, rv, angle=0.0):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return lambda u, v: (((u - cu) * c + (v - cv) * s) / ru) ** 2 + ((-(u - cu) * s + (v - cv) * c) / rv) ** 2 <= 1.0


def _capsule(points, r):
    """A stroke of radius r along a polyline."""
    def inside(u, v):
        for (u0, v0), (u1, v1) in zip(points, points[1:]):
            du, dv = u1 - u0, v1 - v0
            t = max(0.0, min(1.0, ((u - u0) * du + (v - v0) * dv) / (du * du + dv * dv)))
            if (u - u0 - t * du) ** 2 + (v - v0 - t * dv) ** 2 <= r * r:
                return True
        return False
    return inside


def _rect(u0, v0, u1, v1):
    return lambda u, v: u0 <= u <= u1 and v0 <= v <= v1


def _polygon(points):
    def inside(u, v):
        hit = False
        for (u0, v0), (u1, v1) in zip(points, points[1:] + points[:1]):
            if (v0 > v) != (v1 > v) and u < u0 + (v - v0) * (u1 - u0) / (v1 - v0):
                hit = not hit
        return hit
    return inside


# The sign units that fall on a tile seam, on either face (the far face mirrors u about the field's middle).
SEAM_U = tuple(int(s - SIGN_X0) for s in SEAMS)


def _off_seams(runs):
    """Runs with no end on a seam: an end there moves one unit outward (a vertical face on a seam renders in either
    tile column or neither), merging with a neighbour it then touches."""
    moved = sorted((u0 - 1 if u0 in SEAM_U else u0, u1 + 1 if u1 in SEAM_U else u1) for u0, u1 in runs)
    out = []
    for u0, u1 in moved:
        if out and u0 <= out[-1][1]:
            out[-1] = (out[-1][0], max(out[-1][1], u1))
        else:
            out.append((u0, u1))
    return out


def rasterise(add, cut=()):
    """Glyph rectangles (u0, v0, u1, v1) covering the unit cells whose centre is in any `add` shape and no `cut`
    shape: each row's runs, merged with the identical runs of the rows above."""
    rows = []
    for v in range(SIGN_H):
        cells = [any(s(u + 0.5, v + 0.5) for s in add) and not any(s(u + 0.5, v + 0.5) for s in cut)
                 for u in range(SIGN_W)]
        runs, start = [], None
        for u, on in enumerate(cells + [False]):
            if on and start is None:
                start = u
            elif not on and start is not None:
                runs.append((start, u))
                start = None
        rows.append(_off_seams(runs))
    rects, open_runs = [], {}
    for v, runs in enumerate(rows + [[]]):
        still = {}
        for run in runs:
            still[run] = open_runs.pop(run, v)
        for (u0, u1), v0 in open_runs.items():
            rects.append((float(u0), float(v0), float(u1), float(v)))
        open_runs = still
    return sorted(rects)


def gecko():
    legs = [[(37, 15), (40, 20), (44, 22)], [(37, 11), (40, 6), (44, 4)],
            [(23, 15), (20, 20), (16, 22)], [(23, 11), (20, 6), (16, 4)]]
    return rasterise([_ellipse(30, 13, 11, 3.6), _ellipse(45, 13, 5, 4.2),
                      _capsule([(20, 13), (11, 12), (6, 15), (6, 20)], 2.0)] + [_capsule(p, 1.6) for p in legs])


def songbird():
    """A bird in flight, side on: its wing raised over a tilted body, a round head with a beak, a forked tail."""
    return rasterise([_ellipse(28, 10, 11, 5, angle=15.0), _ellipse(39, 15, 4.6, 4.6),
                      _polygon([(42.5, 17.5), (50, 16), (43, 13)]),
                      _polygon([(19, 9), (7, 3), (10, 8.5), (6, 12), (19, 12)]),
                      _polygon([(21, 12), (12, 22), (19, 25), (34, 13)])],
                     [_ellipse(40.5, 16.2, 1.3, 1.3)])


def crescent_moon():
    return rasterise([_ellipse(19, 13, 11.5, 11.5), _rect(40, 15, 43, 22), _rect(38, 17, 45, 20),
                      _rect(49, 6, 52, 13), _rect(47, 8, 54, 11), _rect(52, 19, 55, 22)],
                     [_ellipse(25, 16, 9.5, 9.5)])


def mouse():
    return rasterise([_ellipse(30, 10, 9.5, 7.5), _ellipse(19.5, 19, 5.5, 5.5), _ellipse(40.5, 19, 5.5, 5.5),
                      _polygon([(30, 1), (25, 5), (35, 5)])],
                     [_ellipse(26, 11.5, 1.6, 1.6), _ellipse(34, 11.5, 1.6, 1.6), _ellipse(30, 3.2, 1.6, 1.4)])


def leaf():
    """A split monstera leaf on its stem: a midrib and two slits cut in from each edge."""
    return rasterise([_ellipse(32, 14, 19, 9.5, angle=12.0), _capsule([(15, 10), (6, 3)], 1.6)],
                     [_capsule([(18, 11), (47, 17)], 0.8),
                      _capsule([(25, 24), (28, 16)], 0.9), _capsule([(38, 26), (39, 19)], 0.9),
                      _capsule([(29, 2), (29, 10)], 0.9), _capsule([(42, 4), (41, 12)], 0.9)])


# ---- themes -----------------------------------------------------------------------------------------------------

@dataclass(frozen=True)
class Theme:
    name: str
    title: str
    identity_ramp: int
    ramps: tuple                    # the quantiser's allowlist; the identity ramp is in it
    colours: dict                   # role -> (ramp, shade)
    glyph: tuple                    # sign rectangles (u0, v0, u1, v1)
    roof: str                       # roof builder name
    motifs: tuple = field(default=())  # window motifs: (u0, v0, u1, v1, role) in a bay's window units (0..1)


# Roles every theme names: base (plinth), course, wall, pier, window, trim (fascia), roof, field, glyph, post.
THEMES = {
    "reptile": Theme(
        "reptile", "Reptile House", 1, (1, 2, 17, 7, 11),
        {"base": (17, 4), "course": (2, 9), "wall": (2, 8), "pier": (1, 3), "window": (11, 1), "trim": (1, 7),
         "roof": (1, 5), "roof_light": (2, 9), "frieze": (2, 10), "field": (2, 10), "glyph": (11, 1), "post": (1, 3),
         "sand": (2, 9), "cactus": (7, 4), "lizard": (1, 9)},
        tuple(gecko()), "temple",
        ((0.10, 0.0, 0.90, 0.16, "sand"), (0.22, 0.16, 0.38, 0.80, "cactus"), (0.10, 0.40, 0.22, 0.52, "cactus"),
         (0.58, 0.16, 0.90, 0.30, "lizard"))),
    "bird": Theme(
        "bird", "Bird House", 15, (15, 0, 2, 13, 1, 14),
        {"base": (15, 2), "course": (0, 10), "wall": (0, 10), "pier": (0, 9), "window": (15, 9), "trim": (15, 5),
         "roof": (15, 4), "glass": (15, 9), "glass_light": (15, 11), "field": (15, 1), "glyph": (0, 11),
         "post": (0, 10), "perch": (2, 3), "macaw": (13, 6), "canary": (1, 10)},
        tuple(songbird()), "dome",
        ((0.08, 0.28, 0.92, 0.36, "perch"), (0.24, 0.36, 0.46, 0.72, "macaw"), (0.62, 0.36, 0.80, 0.60, "canary"))),
    "nocturnal": Theme(
        "nocturnal", "Nocturnal House", 12, (12, 0, 1, 9),
        {"base": (12, 1), "course": (12, 8), "wall": (12, 3), "pier": (12, 1), "window": (9, 0), "trim": (12, 9),
         "roof": (12, 1), "parapet": (12, 5), "field": (9, 0), "glyph": (1, 11), "post": (12, 8), "eye": (1, 11)},
        tuple(crescent_moon()), "flat",
        ((0.20, 0.56, 0.34, 0.68, "eye"), (0.44, 0.56, 0.58, 0.68, "eye"), (0.62, 0.20, 0.74, 0.30, "eye"),
         (0.80, 0.20, 0.92, 0.30, "eye"))),
    "small_mammal": Theme(
        "small_mammal", "Small Mammal House", 4, (4, 2, 17, 14),
        {"base": (17, 3), "course": (17, 10), "wall": (4, 5), "pier": (2, 1), "window": (14, 10), "trim": (17, 10),
         "roof": (2, 8), "roof_dark": (2, 5), "gable_end": (2, 2), "field": (2, 1), "glyph": (17, 11),
         "post": (2, 1), "chimney": (4, 6), "hamster": (2, 4), "straw": (2, 9)},
        tuple(mouse()), "thatch",
        ((0.0, 0.0, 1.0, 0.18, "straw"), (0.30, 0.18, 0.70, 0.46, "hamster"))),
    "jungle": Theme(
        "jungle", "Jungle House", 11, (11, 7, 2, 0),
        {"base": (11, 1), "course": (0, 9), "wall": (11, 2), "pier": (11, 1), "window": (11, 6), "trim": (11, 0),
         "roof": (11, 8), "rib": (11, 1), "field": (11, 1), "glyph": (7, 9), "post": (11, 0), "trunk": (2, 3),
         "frond": (7, 4), "leaf": (7, 5), "leaf_dark": (7, 2)},
        tuple(leaf()), "greenhouse",
        ((0.06, 0.0, 0.50, 0.70, "leaf"), (0.40, 0.0, 0.94, 0.50, "leaf_dark"), (0.56, 0.44, 0.94, 0.96, "leaf"))),
}
THEME_ORDER = ("reptile", "bird", "nocturnal", "small_mammal", "jungle")


# ---- the shell --------------------------------------------------------------------------------------------------

def _face_box(face, u, v, depth, name, colour):
    """A box on one face: u = (u0, u1) along the face from its -48 end, v = (v0, v1) up from the course top, standing
    `depth` = (d0, d1) units out from the wall plane. The far faces mirror u, so every view shows the same pattern."""
    (u0, u1), (d0, d1) = u, depth
    a0, a1 = -HALF + u0, -HALF + u1
    out = (HALF - WALL_IN + d0, HALF - WALL_IN + d1)
    z = (COURSE_TOP + v[0], COURSE_TOP + v[1])
    return {
        "e": box(f"{name}_e", out, (a0, a1), z, colour),
        "w": box(f"{name}_w", (-out[1], -out[0]), (-a1, -a0), z, colour),
        "s": box(f"{name}_s", (-a1, -a0), out, z, colour),
        "n": box(f"{name}_n", (a0, a1), (-out[1], -out[0]), z, colour),
    }[face]


def _piers():
    parts = []
    for i, sx in enumerate((-1, 1)):
        for j, sy in enumerate((-1, 1)):
            x = (HALF - PIER, HALF) if sx > 0 else (-HALF, -HALF + PIER)
            y = (HALF - PIER, HALF) if sy > 0 else (-HALF, -HALF + PIER)
            parts.append(box(f"pier_{i}{j}", x, y, (COURSE_TOP, WALL_TOP), "pier"))
    for k, seam in enumerate(SEAMS):
        for face, (x, y) in {
            "e": ((HALF - WALL_IN, HALF), (seam - 2.0, seam + 2.0)),
            "w": ((-HALF, -HALF + WALL_IN), (seam - 2.0, seam + 2.0)),
            "s": ((seam - 2.0, seam + 2.0), (HALF - WALL_IN, HALF)),
            "n": ((seam - 2.0, seam + 2.0), (-HALF, -HALF + WALL_IN)),
        }.items():
            parts.append(box(f"mullion_{face}{k}", x, y, (COURSE_TOP, WALL_TOP), "pier"))
    return parts


def _windows(theme):
    """A window in every bay, and the theme's motifs just proud of it (snapped to whole units)."""
    parts = []
    v0, v1 = WINDOW_V
    for face in "eswn":
        for b, (u0, u1) in enumerate(BAYS):
            parts.append(_face_box(face, (u0, u1), (v0, v1), (0.0, 1.0), f"window{b}", "window"))
            for m, (mu0, mv0, mu1, mv1, role) in enumerate(theme.motifs):
                mu = (round(u0 + mu0 * (u1 - u0)), round(u0 + mu1 * (u1 - u0)))
                mv = (round(v0 + mv0 * (v1 - v0)), round(v0 + mv1 * (v1 - v0)))
                if mu[1] > mu[0] and mv[1] > mv[0]:
                    parts.append(_face_box(face, mu, mv, (1.0, 2.0), f"motif{b}{m}", role))
    return parts


def _sign(theme, bottom):
    """The field on two posts standing on `bottom`'s roof line, and the glyph on both faces (mirrored on the far
    face, so it reads from either side)."""
    roof = bottom - 3.0
    parts = [
        box("sign_post_a", (-21.0, -18.0), (-1.0, 1.0), (roof, bottom), "post"),
        box("sign_post_b", (18.0, 21.0), (-1.0, 1.0), (roof, bottom), "post"),
        box("sign_field", (SIGN_X0, SIGN_X1), (-FIELD_HALF_DEPTH, FIELD_HALF_DEPTH), (bottom, bottom + SIGN_H),
            "field", "field"),
    ]
    for face, sy in (("near", 1.0), ("far", -1.0)):
        y = tuple(sorted((sy * FIELD_HALF_DEPTH, sy * (FIELD_HALF_DEPTH + GLYPH_DEPTH))))
        for i, (u0, v0, u1, v1) in enumerate(theme.glyph):
            x = (SIGN_X0 + u0, SIGN_X0 + u1) if sy > 0 else (SIGN_X1 - u1, SIGN_X1 - u0)
            parts.append(box(f"sign_{face}_glyph{i}", x, y, (bottom + v0, bottom + v1), "glyph", "glyph"))
    return parts


def _tiers(prefix, tiers, colours):
    """Stacked square tiers [(half width, z0, z1)], each in its colour."""
    return [box(f"{prefix}{i}", (-h, h), (-h, h), (z0, z1), colours[i % len(colours)])
            for i, (h, z0, z1) in enumerate(tiers)]


def _roof_temple(theme):
    """A stepped temple roof with a sand band on each step."""
    parts = _tiers("step", [(39.0, ROOF_TOP, 52.0), (37.0, 52.0, 53.0), (29.0, 53.0, 58.0), (27.0, 58.0, 59.0),
                            (19.0, 59.0, 63.0)], ("roof", "roof_light"))
    return parts + _frieze(), 66.0


def _frieze():
    """A stepped zigzag on every face of the fascia, one unit proud: blocks rising and falling in two-unit steps."""
    parts = []
    period, z0 = 12, WALL_TOP + 1.0
    for face in "eswn":
        for i, u in enumerate(range(2, 94, period)):
            for k, (du, dz) in enumerate(((0, 1), (2, 2), (4, 3), (6, 2), (8, 1))):
                u0, u1 = u + du, u + du + 2
                if u1 > 94 or -HALF + u0 in SEAMS or -HALF + u1 in SEAMS:
                    continue
                parts.append(_fascia_box(face, (u0, u1), (z0, z0 + dz), f"frieze{i}{k}", "frieze"))
    return parts


def _fascia_box(face, u, z, name, colour):
    """A box one unit proud of the fascia (flush with the footprint edge), u along the face from its -48 end."""
    a0, a1 = -HALF + u[0], -HALF + u[1]
    out = (HALF - 1.0, HALF)
    return {
        "e": box(f"{name}_e", out, (a0, a1), z, colour),
        "w": box(f"{name}_w", (-out[1], -out[0]), (-a1, -a0), z, colour),
        "s": box(f"{name}_s", (-a1, -a0), out, z, colour),
        "n": box(f"{name}_n", (a0, a1), (-out[1], -out[0]), z, colour),
    }[face]


def _roof_dome(theme):
    """A stepped glass dome on a teal ring, with white ribs over it both ways."""
    tiers = [(40.0, ROOF_TOP, 50.0), (35.0, 50.0, 54.0), (29.0, 54.0, 58.0), (22.0, 58.0, 61.0), (13.0, 61.0, 63.0)]
    parts = _tiers("dome", tiers, ("roof", "glass", "glass", "glass_light", "glass_light"))
    for i, (h, z0, z1) in enumerate(tiers[1:]):
        parts.append(box(f"rib_x{i}", (-h - 1.0, h + 1.0), (-1.0, 1.0), (z0, z1 + 1.0), "course"))
        parts.append(box(f"rib_y{i}", (-1.0, 1.0), (-h - 1.0, h + 1.0), (z0, z1 + 1.0), "course"))
    return parts, 67.0


def _roof_flat(theme):
    """A flat night-dark roof inside a low lilac parapet."""
    edge = HALF - 1.0
    return [box("parapet_e", (edge - 3.0, edge), (-edge, edge), (ROOF_TOP, 49.0), "parapet"),
            box("parapet_w", (-edge, -edge + 3.0), (-edge, edge), (ROOF_TOP, 49.0), "parapet"),
            box("parapet_s", (-edge + 3.0, edge - 3.0), (edge - 3.0, edge), (ROOF_TOP, 49.0), "parapet"),
            box("parapet_n", (-edge + 3.0, edge - 3.0), (-edge, -edge + 3.0), (ROOF_TOP, 49.0), "parapet")], 55.0


def _roof_thatch(theme):
    """A thatched gable along x over gable-end walls, with a darker ridge and a brick chimney."""
    # rise 22 over 48: a slope of exactly 1/2 runs the cut lines along pixel boundaries, and the cut's cap faces win
    # the ties (D-3420's whole-unit rule, for a sloped face)
    parts = [gable("thatch", (-HALF, HALF), (-HALF, HALF), (FASCIA_TOP, 66.0), "roof"),
             gable("ridge", (-HALF, HALF), (-6.0, 6.0), (63.0, 67.0), "roof_dark"),
             gable("gable_end_e", (HALF - 4.0, HALF - 2.0), (-HALF + 4.0, HALF - 4.0), (FASCIA_TOP, 64.0),
                   "gable_end"),
             gable("gable_end_w", (-HALF + 2.0, -HALF + 4.0), (-HALF + 4.0, HALF - 4.0), (FASCIA_TOP, 64.0),
                   "gable_end"),
             box("chimney", (26.0, 34.0), (-31.0, -23.0), (52.0, 74.0), "chimney")]
    return parts, 67.0


def _roof_greenhouse(theme):
    """A glass gable along x with dark ribs, and two palms growing through it."""
    parts = [gable("glass_roof", (-HALF + 1.0, HALF - 1.0), (-HALF + 1.0, HALF - 1.0), (FASCIA_TOP, 62.0), "roof")]
    for i, x in enumerate((-40.0, -26.0, -8.0, 8.0, 26.0, 40.0)):
        parts.append(gable(f"rib{i}", (x - 1.0, x + 1.0), (-HALF, HALF), (FASCIA_TOP, 63.0), "rib"))
    for i, (px, py) in enumerate(((-34.0, 31.0), (34.0, -31.0))):
        parts.append(box(f"palm{i}_trunk", (px - 2.0, px + 2.0), (py - 2.0, py + 2.0), (50.0, 80.0), "trunk"))
        parts.append(box(f"palm{i}_frond_x", (px - 12.0, px + 12.0), (py - 2.0, py + 2.0), (78.0, 81.0), "frond"))
        parts.append(box(f"palm{i}_frond_y", (px - 2.0, px + 2.0), (py - 12.0, py + 12.0), (78.0, 81.0), "frond"))
        parts.append(box(f"palm{i}_crown", (px - 4.0, px + 4.0), (py - 4.0, py + 4.0), (80.0, 84.0), "leaf"))
        for j, (dx, dy) in enumerate(((1, 0), (-1, 0), (0, 1), (0, -1))):
            # each frond's tip droops below it
            tx, ty = px + dx * 13.0, py + dy * 13.0
            parts.append(box(f"palm{i}_tip{j}", (tx - 2.0, tx + 2.0) if dx == 0 else tuple(sorted((tx - dx * 3.0, tx + dx * 1.0))),
                             (ty - 2.0, ty + 2.0) if dy == 0 else tuple(sorted((ty - dy * 3.0, ty + dy * 1.0))),
                             (74.0, 79.0), "frond"))
    return parts, 65.0


ROOFS = {"temple": _roof_temple, "dome": _roof_dome, "flat": _roof_flat, "thatch": _roof_thatch,
         "greenhouse": _roof_greenhouse}


def house(theme_name):
    """Every part of one theme's house."""
    theme = THEMES[theme_name]
    w = HALF - WALL_IN
    parts = [
        box("plinth", (-HALF, HALF), (-HALF, HALF), (0.0, PLINTH_TOP), "base"),
        box("course", (-HALF, HALF), (-HALF, HALF), (PLINTH_TOP, COURSE_TOP), "course"),
        box("wall", (-w, w), (-w, w), (COURSE_TOP, WALL_TOP), "wall"),
        # one unit inside the piers, so a frieze (the reptile's) can stand proud of it on the footprint edge
        box("fascia", (-HALF + 1.0, HALF - 1.0), (-HALF + 1.0, HALF - 1.0), (WALL_TOP, FASCIA_TOP), "trim"),
    ]
    if theme.roof not in ("thatch", "greenhouse"):
        parts.append(box("roof", (-HALF + 1.0, HALF - 1.0), (-HALF + 1.0, HALF - 1.0), (FASCIA_TOP, ROOF_TOP), "roof"))
    roof, sign_bottom = ROOFS[theme.roof](theme)
    return parts + _piers() + _windows(theme) + roof + _sign(theme, sign_bottom)


def height(theme_name):
    return max(p["z"][1] for p in house(theme_name))


# ---- shape checks (house_guards and its tests) ------------------------------------------------------------------

def faces_on_seams(parts):
    """Names of parts with a vertical face on a tile seam (x or y exactly +-16). A gable's sloped faces cross the seams
    on a line, which the cut handles; its end faces are vertical."""
    return [p["name"] for p in parts if any(v in SEAMS for v in extent(p)[:4])]


def off_grid(parts):
    return [p["name"] for p in parts if any(v != int(v) for v in extent(p))]


def outside_footprint(parts):
    out = []
    for p in parts:
        x0, x1, y0, y1, z0, _ = extent(p)
        if min(x0, y0) < -HALF or max(x1, y1) > HALF or z0 < 0.0:
            out.append(p["name"])
    return out


def unknown_colours(theme_name, parts=None):
    """Names of parts whose colour role the theme does not define."""
    theme = THEMES[theme_name]
    return [p["name"] for p in (parts if parts is not None else house(theme_name)) if p["colour"] not in theme.colours]


def colours_off_allowlist(theme_name):
    """Roles whose palette ramp is not in the theme's quantiser allowlist."""
    theme = THEMES[theme_name]
    return sorted(role for role, (ramp, _) in theme.colours.items() if ramp not in theme.ramps)
