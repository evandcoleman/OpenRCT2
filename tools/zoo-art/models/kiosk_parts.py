"""The encounter kiosk (M23b, D-3348) as plain data: a booth front drawn in the plane of a pen's fence. Pure Python, no
bpy: `encounter_kiosk.py` builds these parts in Blender and `kiosk_concepts.py` draws the same parts as the concept
sheet, so the sheet and the sprites cannot drift apart (the M20 stall rule).

The kiosk is a wall (D-3302): the engine draws one image per edge axis and uses it for both faces of the edge (the
object is not double-sided), so the booth is symmetric front to back and everything stays inside the fence's plane,
the first 2 units in from the tile edge, like the panel fences (wall_helpers.EDGE_DEPTH_CENTRE). Nothing overhangs: a
counter or an awning sticking out would be drawn over a guest standing on the path tile, or under one it should hide.

Parts are authored in the edge frame: `u` along the edge (0..32), `c` across it (0 at the tile edge, in towards the
tile centre), `z` up. Front elevation: two timber posts, a mustard counter with a timber shelf, the dark serving
opening above it between mustard jambs, a mustard header carrying a dark green sign with a cream hand reaching for a
leaf, and a mustard peaked roof with a timber eave. Style M10 (D-2001): flat-shaded, warm desaturated wood shared with
the stalls, one identity colour (mustard, palette ramp 1, 40 degrees or more from every stall's identity and from the
gate's brown, D-3349).
"""

EDGE = 32.0
PLANE_DEPTH = 2.0     # everything stays within c 0..2
FENCE_HEIGHT = 32.0   # the steel fence's post height (fence_steel.POST_H): the kiosk must stand above it

# Linear RGB (Blender material colours), with the palette ramp each one lands in.
COLOURS = {
    "timber": (0.30, 0.17, 0.07),        # ramp 2/17 (shared wood), shelf
    "timber_dark": (0.13, 0.07, 0.03),   # posts, eave
    "mustard": (0.46, 0.42, 0.05),       # ramp 1, the kiosk's identity
    "mustard_dark": (0.22, 0.20, 0.02),  # ramp 1 dark, the jambs' reveal and the roof's lower course
    "hatch": (0.05, 0.035, 0.02),        # the dark serving opening
    "sign_green": (0.03, 0.12, 0.05),    # the sign's field
    "cream": (0.80, 0.72, 0.52),         # the glyph
}

# Heights (z, game units).
COUNTER_TOP = 14.0
SHELF_TOP = 16.0
OPENING_TOP = 26.0
SIGN_BOTTOM = 27.0
SIGN_TOP = 38.0
EAVE_BOTTOM = 39.0
EAVE_TOP = 41.0
RIDGE = 52.0
POST_TOP = EAVE_BOTTOM

# The sign (u along the edge, z up), centred on the edge.
SIGN_U0, SIGN_U1 = 8.0, 24.0

# The glyph, a hand reaching up for a leaf, as rectangles (u0, z0, u1, z1) in sign units (0..16 along, 0..11 up).
# Strokes are at least 2 units, so at zoom 0 at least 2 px (the M20 stall rule).
GLYPH = [
    # the leaf, upper left: a diagonal blade from its stalk at the lower left to its tip at the upper right
    (1.0, 4.0, 3.0, 5.5),
    (2.0, 5.0, 5.5, 7.0),
    (3.0, 6.5, 7.0, 8.5),
    (4.5, 8.0, 8.0, 10.0),
    # the hand, lower right: palm, three fingers reaching up, thumb towards the leaf
    (9.0, 1.0, 14.5, 4.5),
    (8.5, 4.5, 10.3, 8.0),
    (10.8, 4.5, 12.6, 8.8),
    (13.0, 4.5, 14.8, 7.8),
    (7.0, 2.0, 9.0, 4.0),
]
FIELD_DEPTH = 0.4   # the sign stands this far proud of the header on each face
GLYPH_DEPTH = 0.3   # and the glyph this far proud of the sign


def box(name, u, c, z, colour, *tags):
    """A box spanning u = (u0, u1), c = (c0, c1), z = (z0, z1) in the edge frame."""
    return {"kind": "box", "name": name, "u": tuple(u), "c": tuple(c), "z": tuple(z), "colour": colour,
            "tags": set(tags)}


def pediment(name, u, c, z0, ridge, colour, *tags):
    """A triangular prism: base from u0 to u1 at z0, apex at the middle at `ridge`, c0..c1 deep."""
    return {"kind": "pediment", "name": name, "u": tuple(u), "c": tuple(c), "z": (z0, ridge), "colour": colour,
            "tags": set(tags)}


def _sign():
    """The sign on both faces (the same image serves both): a field standing proud of the header, the glyph proud of
    the field, mirrored about the plane's middle."""
    near_glyph, near_field = (0.0, GLYPH_DEPTH), (GLYPH_DEPTH, GLYPH_DEPTH + FIELD_DEPTH)
    parts = []
    for face, mirror in (("near", False), ("far", True)):
        flip = (lambda c: (PLANE_DEPTH - c[1], PLANE_DEPTH - c[0])) if mirror else (lambda c: c)
        parts.append(box(f"sign_{face}_field", (SIGN_U0, SIGN_U1), flip(near_field), (SIGN_BOTTOM, SIGN_TOP),
                         "sign_green", "field"))
        for i, (u0, z0, u1, z1) in enumerate(GLYPH):
            parts.append(box(f"sign_{face}_glyph{i}", (SIGN_U0 + u0, SIGN_U0 + u1), flip(near_glyph),
                             (SIGN_BOTTOM + z0, SIGN_BOTTOM + z1), "cream", "glyph"))
    return parts


def kiosk():
    """Every part of the booth front, in the edge frame."""
    inner = (GLYPH_DEPTH + FIELD_DEPTH, PLANE_DEPTH - GLYPH_DEPTH - FIELD_DEPTH)  # behind the sign, both faces
    parts = [
        box("post_a", (0.0, 2.0), (0.0, PLANE_DEPTH), (0.0, POST_TOP), "timber_dark"),
        box("post_b", (30.0, 32.0), (0.0, PLANE_DEPTH), (0.0, POST_TOP), "timber_dark"),
        box("counter", (2.0, 30.0), (0.2, PLANE_DEPTH - 0.2), (0.0, COUNTER_TOP), "mustard"),
        box("counter_band", (2.0, 30.0), (0.0, PLANE_DEPTH), (5.0, 7.0), "mustard_dark"),
        box("shelf", (2.0, 30.0), (0.0, PLANE_DEPTH), (COUNTER_TOP, SHELF_TOP), "timber"),
        box("opening", (6.0, 26.0), (0.6, PLANE_DEPTH - 0.6), (SHELF_TOP, OPENING_TOP), "hatch"),
        box("jamb_a", (2.0, 6.0), (0.2, PLANE_DEPTH - 0.2), (SHELF_TOP, OPENING_TOP), "mustard"),
        box("jamb_b", (26.0, 30.0), (0.2, PLANE_DEPTH - 0.2), (SHELF_TOP, OPENING_TOP), "mustard"),
        box("lintel", (2.0, 30.0), (0.0, PLANE_DEPTH), (OPENING_TOP, SIGN_BOTTOM), "timber"),
        box("header", (2.0, 30.0), inner, (SIGN_BOTTOM, EAVE_BOTTOM), "mustard"),
        box("eave", (0.0, 32.0), (0.0, PLANE_DEPTH), (EAVE_BOTTOM, EAVE_TOP), "timber_dark"),
        pediment("roof", (1.0, 31.0), (0.1, PLANE_DEPTH - 0.1), EAVE_TOP, RIDGE, "mustard"),
        pediment("roof_course", (1.0, 31.0), (0.0, PLANE_DEPTH), EAVE_TOP, EAVE_TOP + 4.0, "mustard_dark"),
    ]
    return parts + _sign()


def extent(part):
    """(u0, u1, c0, c1, z0, z1) of a part."""
    return (*part["u"], *part["c"], *part["z"])


def height():
    return max(extent(p)[5] for p in kiosk())
