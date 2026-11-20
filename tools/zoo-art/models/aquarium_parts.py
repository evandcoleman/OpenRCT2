"""The aquarium house's exterior (M24c, D-3420) as plain data. Pure Python, no bpy: `aquarium.py` builds these parts
in Blender, `aquarium_concepts.py` draws the same parts as the concept sheet and `aquarium_guards.py` reads them, so the
sheet, the sprites and the guards cannot drift apart (the M20 stall rule).

The building fills the 3 x 3 footprint of the ride's `flatTrack3x3` piece. Parts are authored in game units about the
centre tile's centre: x and y from -48 to 48, z up from the track's height. A guest never sees inside (the interior is
simulated, D-3402), so the house is a closed block:
  - a plinth and corner piers of deep blue tile (palette ramp 9, the identity, 18 degrees or more from every stall's);
  - between the piers, aquarium glass on all four sides (ramp 10), with fish (ramp 14) swimming behind it;
  - a white fascia, a blue tiled roof with a glass skylight, and a two-faced sign on the roof: a white breaking wave
    on a navy field, readable in every rotation.
The engine draws the house one tile column at a time (D-3420), cut at the tile seams x, y = +-16. No face lies on a
seam: a face on a cut plane would render in either column or neither, depending on the solver. Every coordinate is a
whole unit, so a vertical edge projects onto a pixel boundary: an edge through a pixel centre is a tie the rasteriser
breaks by triangle orientation, which the cut changes, and a 1 px sliver face then comes and goes between a slice and
the whole house.
"""

HALF = 48.0           # the footprint's half-width
SEAMS = (-16.0, 16.0)  # the tile seams inside the footprint, on both axes
PIER = 10.0           # corner pier width
GLASS_IN = 3.0        # the glass stands this far inside the footprint edge; piers and bands are flush with it

# Heights (z, game units).
PLINTH_TOP = 6.0
COURSE_TOP = 8.0
GLASS_TOP = 38.0
FASCIA_BOTTOM = 38.0
FASCIA_TOP = 44.0
ROOF_TOP = 47.0
SKYLIGHT_TOP = 52.0
SIGN_BOTTOM = 55.0
SIGN_TOP = 81.0
HEIGHT = SIGN_TOP

# Linear RGB (Blender material colours), with the palette ramp each one lands in.
COLOURS = {
    "tile": (0.045, 0.05, 0.25),         # ramp 9, the identity: plinth, piers, roof
    "tile_light": (0.24, 0.25, 0.62),    # ramp 9 light: the plinth's top course and the roof's grout lines
    "glass": (0.0, 0.30, 1.0),            # ramp 10: the tank glass
    "glass_light": (0.45, 0.85, 1.0),    # ramp 10 light: the skylight and the glass's top band
    "fish": (1.0, 0.22, 0.01),           # ramp 14: clownfish behind the glass
    "white": (0.92, 0.94, 0.94),         # ramp 0 light: the fascia, the sign's posts and the wave
    "navy": (0.012, 0.015, 0.07),        # ramp 9 dark: the sign's field
}
IDENTITY_RAMP = 9

# The sign: a field along x at y = 0, standing on two posts on the roof, both faces carrying the wave.
SIGN_X0, SIGN_X1 = -30.0, 30.0
FIELD_HALF_DEPTH = 1.0
GLYPH_DEPTH = 1.0
# The wave, as rectangles (u0, v0, u1, v1) in sign units: u along the field from its x0 end (0..60), v up (0..26).
# Strokes are at least 3 units, so at zoom 0 at least 3 px (the M20 stall rule asks for 2).
GLYPH = [
    (5.0, 4.0, 55.0, 7.0),      # the water line
    (36.0, 7.0, 52.0, 11.0),    # the back of the wave, rising to the left
    (28.0, 11.0, 42.0, 14.0),
    (20.0, 14.0, 34.0, 18.0),
    (13.0, 18.0, 28.0, 22.0),   # the crest
    (8.0, 13.0, 13.0, 20.0),    # the curl, hooking down
    (13.0, 10.0, 18.0, 13.0),
    (35.0, 19.0, 38.0, 23.0),   # spray
    (42.0, 17.0, 45.0, 21.0),
]

# The roof's grout lines, both ways: line centres (2 units wide, 1 proud), clear of the seams and the skylight's
# edges.
GROUT = (-40.0, -24.0, -8.0, 8.0, 24.0, 40.0)

# Fish behind each face's glass, as (u, v) centres in face units (u along the face from -48, v up from the plinth).
FISH = [(26.0, 14.0), (58.0, 22.0), (74.0, 12.0)]
FISH_SIZE = (6.0, 4.0)


def box(name, x, y, z, colour, *tags):
    """An axis-aligned box spanning x = (x0, x1), y = (y0, y1), z = (z0, z1)."""
    return {"kind": "box", "name": name, "x": tuple(x), "y": tuple(y), "z": tuple(z), "colour": colour,
            "tags": set(tags)}


def _piers():
    parts = []
    for i, sx in enumerate((-1, 1)):
        for j, sy in enumerate((-1, 1)):
            x = (HALF - PIER, HALF) if sx > 0 else (-HALF, -HALF + PIER)
            y = (HALF - PIER, HALF) if sy > 0 else (-HALF, -HALF + PIER)
            parts.append(box(f"pier_{i}{j}", x, y, (COURSE_TOP, FASCIA_BOTTOM), "tile"))
    # a slim pier on each face, astride each seam, so the glass reads as three bays a side
    for k, seam in enumerate(SEAMS):
        for face, (x, y) in {
            "e": ((HALF - GLASS_IN, HALF), (seam - 2.0, seam + 2.0)),
            "w": ((-HALF, -HALF + GLASS_IN), (seam - 2.0, seam + 2.0)),
            "s": ((seam - 2.0, seam + 2.0), (HALF - GLASS_IN, HALF)),
            "n": ((seam - 2.0, seam + 2.0), (-HALF, -HALF + GLASS_IN)),
        }.items():
            parts.append(box(f"mullion_{face}{k}", x, y, (COURSE_TOP, FASCIA_BOTTOM), "tile"))
    return parts


def _fish():
    """Clownfish just proud of the glass on every face (in front of the glass plane, behind the piers' face)."""
    parts = []
    w, h = FISH_SIZE
    proud = (HALF - GLASS_IN, HALF - GLASS_IN + 1.0)
    for i, (u, v) in enumerate(FISH):
        a0, a1 = -HALF + u - w / 2.0, -HALF + u + w / 2.0
        z = (COURSE_TOP + v - h / 2.0, COURSE_TOP + v + h / 2.0)
        parts += [
            box(f"fish_e{i}", proud, (a0, a1), z, "fish"),
            box(f"fish_w{i}", (-proud[1], -proud[0]), (-a1, -a0), z, "fish"),
            box(f"fish_s{i}", (-a1, -a0), proud, z, "fish"),
            box(f"fish_n{i}", (a0, a1), (-proud[1], -proud[0]), z, "fish"),
        ]
    return parts


def _grout():
    """A grid of light grout lines on the tiled roof."""
    z = (ROOF_TOP, ROOF_TOP + 1.0)
    edge = HALF - 2.0
    parts = []
    for i, c in enumerate(GROUT):
        parts.append(box(f"grout_x{i}", (c - 1.0, c + 1.0), (-edge, edge), z, "tile_light"))
        parts.append(box(f"grout_y{i}", (-edge, edge), (c - 1.0, c + 1.0), z, "tile_light"))
    return parts


def _sign():
    """The field on its posts, and the wave on both faces (mirrored on the far face, so it reads from either side)."""
    parts = [
        box("sign_post_a", (-21.0, -18.0), (-1.0, 1.0), (ROOF_TOP, SIGN_BOTTOM), "white"),
        box("sign_post_b", (18.0, 21.0), (-1.0, 1.0), (ROOF_TOP, SIGN_BOTTOM), "white"),
        box("sign_field", (SIGN_X0, SIGN_X1), (-FIELD_HALF_DEPTH, FIELD_HALF_DEPTH), (SIGN_BOTTOM, SIGN_TOP),
            "navy", "field"),
    ]
    for face, sy in (("near", 1.0), ("far", -1.0)):
        y = tuple(sorted((sy * FIELD_HALF_DEPTH, sy * (FIELD_HALF_DEPTH + GLYPH_DEPTH))))
        for i, (u0, v0, u1, v1) in enumerate(GLYPH):
            x = (SIGN_X0 + u0, SIGN_X0 + u1) if sy > 0 else (SIGN_X1 - u1, SIGN_X1 - u0)
            parts.append(box(f"sign_{face}_glyph{i}", x, y, (SIGN_BOTTOM + v0, SIGN_BOTTOM + v1), "white", "glyph"))
    return parts


def aquarium():
    """Every part of the house."""
    g = HALF - GLASS_IN
    parts = [
        box("plinth", (-HALF, HALF), (-HALF, HALF), (0.0, PLINTH_TOP), "tile"),
        box("course", (-HALF, HALF), (-HALF, HALF), (PLINTH_TOP, COURSE_TOP), "tile_light"),
        box("glass", (-g, g), (-g, g), (COURSE_TOP, GLASS_TOP), "glass"),
        box("glass_band", (-g - 1.0, g + 1.0), (-g - 1.0, g + 1.0), (GLASS_TOP - 3.0, GLASS_TOP), "glass_light"),
        box("fascia", (-HALF, HALF), (-HALF, HALF), (FASCIA_BOTTOM, FASCIA_TOP), "white"),
        box("roof", (-HALF + 1.0, HALF - 1.0), (-HALF + 1.0, HALF - 1.0), (FASCIA_TOP, ROOF_TOP), "tile"),
        box("skylight", (-13.0, 13.0), (-30.0, 30.0), (ROOF_TOP, SKYLIGHT_TOP), "glass_light"),
    ]
    return parts + _piers() + _fish() + _grout() + _sign()


def extent(part):
    """(x0, x1, y0, y1, z0, z1) of a part."""
    return (*part["x"], *part["y"], *part["z"])


def faces_on_seams(parts=None):
    """Names of parts with a face on a tile seam (x or y exactly +-16)."""
    out = []
    for p in parts if parts is not None else aquarium():
        x0, x1, y0, y1, _, _ = extent(p)
        if any(v in SEAMS for v in (x0, x1, y0, y1)):
            out.append(p["name"])
    return out


def off_grid(parts=None):
    """Names of parts with a coordinate that is not a whole unit."""
    return [p["name"] for p in (parts if parts is not None else aquarium()) if any(v != int(v) for v in extent(p))]


def outside_footprint(parts=None):
    """Names of parts that leave the 3 x 3 footprint."""
    out = []
    for p in parts if parts is not None else aquarium():
        x0, x1, y0, y1, z0, _ = extent(p)
        if min(x0, y0) < -HALF or max(x1, y1) > HALF or z0 < 0.0:
            out.append(p["name"])
    return out
