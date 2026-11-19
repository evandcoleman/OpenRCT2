"""The six guest-service stalls (M20, D-3001) as plain data: one parts list per stall, in game units (1 tile = 32,
1 z unit = 1 px), origin at the tile centre on the ground, front (serving side, door) toward -x, which the engine
calls direction 0. Pure Python, no bpy: `stall_model.py` builds these parts in Blender and `stall_concepts.py` draws
the same parts as the concept sheet, so the sheet and the sprites cannot drift apart.

Style (M10, D-2001): low-poly, flat-shaded toy naturalism, warm desaturated wood and plaster shared by every stall, and
one identity colour per stall (D-3002: fixed colours, no remap). Each stall carries a sign that every one of the four
views sees: a round 3D sign (burger, cup), a gift cube, or a panel on all four walls. In 2:1 isometric a vertical face
along x or along y projects to the same width, so a wall panel reads the same from every side. Glyph strokes are at
least 2 units, so at zoom 0 they are at least 2 px wide. First aid is a white cross on green (D-3003), never red.

Part tags: `facade` marks what the door overlay redraws (D-3009: the whole building), `field` and `glyph` mark the
sign, so the guards can measure the glyph's contrast against its field.
"""

# Linear RGB (Blender material colours). The identity ramps are noted per colour (zoo_palette ramp index).
COLOURS = {
    "timber": (0.30, 0.17, 0.07),       # ramp 2/17, posts and counters
    "timber_dark": (0.13, 0.07, 0.03),
    "plaster": (0.62, 0.55, 0.42),      # ramp 17 light, walls
    "plinth": (0.20, 0.17, 0.13),
    "cream": (0.80, 0.72, 0.52),        # awning stripes, cup
    "white": (0.92, 0.90, 0.84),        # glyphs
    "hatch": (0.05, 0.035, 0.02),       # the dark serving opening
    "orange": (1.00, 0.30, 0.01),       # food (ramp 14)
    "bun": (0.62, 0.34, 0.09),
    "patty": (0.10, 0.035, 0.015),
    "lettuce": (0.12, 0.38, 0.04),
    "blue": (0.03, 0.16, 0.62),         # drink (ramp 10)
    "straw": (0.70, 0.04, 0.02),
    "purple": (0.20, 0.06, 0.42),       # toilets (ramp 12)
    "purple_dark": (0.08, 0.02, 0.17),
    "green": (0.05, 0.36, 0.06),        # first aid (ramp 7)
    "green_roof": (0.03, 0.17, 0.03),
    "teal": (0.01, 0.26, 0.24),         # information (ramp 15)
    "teal_dark": (0.005, 0.10, 0.10),
    "red": (0.62, 0.03, 0.02),          # gift shop (ramp 13)
}


def box(name, size, loc, colour, *tags):
    return {"kind": "box", "name": name, "size": tuple(size), "loc": tuple(loc), "colour": colour, "tags": set(tags)}


def cylinder(name, radius, z0, z1, colour, *tags, vertices=12, radius_top=None, loc=(0.0, 0.0)):
    """A vertical cylinder (or a cone / frustum with `radius_top`) from z0 to z1."""
    return {"kind": "cylinder", "name": name, "radius": radius, "radiusTop": radius if radius_top is None else radius_top,
            "z0": z0, "z1": z1, "loc": tuple(loc), "vertices": vertices, "colour": colour, "tags": set(tags)}


def gable(name, length_y, width_x, z0, rise, colour, *tags, loc=(0.0, 0.0)):
    """A gable roof: a triangular prism with its ridge along y, eaves at z0, ridge at z0 + rise."""
    return {"kind": "gable", "name": name, "length": length_y, "width": width_x, "z0": z0, "rise": rise,
            "loc": tuple(loc), "colour": colour, "tags": set(tags)}


# ---- glyphs on wall panels -------------------------------------------------------------------------------------
# A glyph is a list of rectangles (u0, z0, u1, z1) in panel units: u runs along the wall, z up from the panel's base.
GLYPHS = {
    "cross": [(3.5, 1.5, 6.5, 10.5), (1.0, 4.5, 9.0, 7.5)],                      # 10 x 12 panel
    "info": [(4.0, 8.0, 6.5, 10.5), (4.0, 1.5, 6.5, 7.0), (3.0, 1.5, 7.5, 3.0)],  # dot, stem, foot
    "person": [(3.8, 8.0, 6.2, 10.5), (2.8, 4.0, 7.2, 7.6), (3.2, 1.0, 4.6, 4.0), (5.4, 1.0, 6.8, 4.0)],
}
PANEL_DEPTH = 0.6   # the panel stands this far proud of its wall
GLYPH_DEPTH = 0.4   # and the glyph this far proud of the panel


ALL_FACES = ("nx", "px", "ny", "py")


def wall_panels(prefix, half_x, half_y, z0, size, field, glyph, glyph_colour, *tags, faces=ALL_FACES):
    """A sign panel centred on each of the named walls (all four by default) of a box building (half extents half_x,
    half_y), its base at z0, `size` = (width u, height z), with the named glyph on it, facing outward."""
    width, height = size
    parts = []
    normals = {"nx": (-1, 0), "px": (1, 0), "ny": (0, -1), "py": (0, 1)}
    for face in faces:
        sx, sy = normals[face]
        wall = half_x if sx else half_y
        normal = sx or sy
        for layer, depth, colour, rects, tag in (
                ("field", PANEL_DEPTH, field, [(0.0, 0.0, width, height)], "field"),
                ("glyph", PANEL_DEPTH + GLYPH_DEPTH, glyph_colour, GLYPHS[glyph], "glyph")):
            for i, (u0, v0, u1, v1) in enumerate(rects):
                # u runs with +y on an x face and with +x on a y face; the glyphs are symmetric, so mirroring is moot
                cu = (u0 + u1) / 2.0 - width / 2.0
                cz = z0 + (v0 + v1) / 2.0
                thick = depth if layer == "field" else GLYPH_DEPTH
                offset = normal * (wall + depth - thick / 2.0)
                du, dz = u1 - u0, v1 - v0
                if sx:
                    parts.append(box(f"{prefix}_{face}_{layer}{i}", (thick, du, dz), (offset, cu, cz), colour, tag, *tags))
                else:
                    parts.append(box(f"{prefix}_{face}_{layer}{i}", (du, thick, dz), (cu, offset, cz), colour, tag, *tags))
    return parts


# ---- the six stalls ---------------------------------------------------------------------------------------------

def food():
    """A timber food hut: counter and serving hatch at the front, an orange and cream striped flat awning, and a big
    burger on a post: the burger is the sign, round so every view sees it (patty dark on a light bun)."""
    parts = [
        box("plinth", (24, 24, 1.0), (0, 0, 0.5), "plinth"),
        box("body", (16, 22, 12), (3, 0, 7), "timber"),
        box("counter", (6, 22, 1.5), (-7, 0, 13.75), "cream"),
        box("counter_front", (1.0, 22, 12), (-9.5, 0, 7.0), "timber_dark"),
        box("hatch", (0.6, 18, 7), (-5.2, 0, 18), "hatch"),
        box("back_wall", (6, 22, 9), (8, 0, 18.5), "timber"),
    ]
    for i, y in enumerate((-10.5, 10.5)):
        parts.append(box(f"post_{i}", (1.6, 1.6, 9), (-9.0, y, 18.5), "timber_dark"))
    stripes = 6
    for i in range(stripes):
        width = 26.0 / stripes
        y = -13.0 + width * (i + 0.5)
        colour = "orange" if i % 2 == 0 else "cream"
        parts.append(box(f"awning_{i}", (26, width, 2.0), (-1, y, 24.0), colour))
        parts.append(box(f"valance_{i}", (1.0, width, 3.0), (-14.0, y, 22.0), colour))
    parts += [
        box("sign_post", (2, 2, 6), (5, 0, 28), "timber_dark"),
        cylinder("bun_base", 7.0, 31.0, 33.5, "bun", "field", vertices=12, loc=(5, 0)),
        cylinder("patty", 7.6, 33.5, 36.0, "patty", "glyph", vertices=12, loc=(5, 0)),
        cylinder("lettuce", 7.9, 36.0, 37.0, "lettuce", vertices=12, loc=(5, 0)),
        cylinder("bun_top", 7.2, 37.0, 41.0, "bun", "field", vertices=12, radius_top=4.0, loc=(5, 0)),
    ]
    return parts


def drink():
    """A round blue-and-cream drinks kiosk under a blue cone canopy, topped by a giant cup with a straw: the cup is
    the sign (a blue band on a cream cup), round so every view sees it."""
    return [
        cylinder("plinth", 12.5, 0.0, 1.0, "plinth", vertices=12),
        cylinder("body", 11.0, 1.0, 14.0, "cream", vertices=12),
        cylinder("band", 11.3, 8.0, 11.0, "blue", vertices=12),
        box("hatch", (2.0, 10, 5.5), (-10.2, 0, 10.5), "hatch"),
        box("shelf", (3.0, 12, 1.0), (-11.5, 0, 7.5), "timber"),
        cylinder("rim", 13.0, 14.0, 15.5, "cream", vertices=12),
        cylinder("canopy", 13.0, 15.5, 20.0, "blue", vertices=12, radius_top=3.0),
        cylinder("cup", 4.2, 20.0, 31.0, "cream", "field", vertices=10, radius_top=5.6),
        cylinder("cup_band", 5.1, 24.0, 27.5, "blue", "glyph", vertices=10, radius_top=5.4),
        cylinder("lid", 5.9, 31.0, 32.5, "white", vertices=10),
        box("straw", (1.4, 1.4, 6.0), (1.5, 1.0, 35.0), "straw"),
    ]


def facility_door(half_x, half_y, z0, field, glyph, frame):
    """A facility's door is its front sign: a panel at ground level on the front wall (-x), centred where guests walk
    in (they cross the front edge along y = 0, test_stall_guards.FacilityDoorIsWhereGuestsWalk), with the glyph on it
    and a dark frame around it."""
    width, height = DOOR_SIZE
    frame_depth = PANEL_DEPTH - 0.2
    return [box("door_frame", (frame_depth, width + 1.5, height + 1.0),
                (-(half_x + frame_depth / 2.0), 0.0, z0 + (height + 1.0) / 2.0), frame)] + wall_panels(
        "door", half_x, half_y, z0, DOOR_SIZE, field, glyph, "white", faces=("nx",))


DOOR_SIZE = (10, 12)
SIDE_FACES = ("px", "ny", "py")


def toilets():
    """A plastered block with a flat purple roof; a purple door with a white figure on the front, and a purple panel with
    the figure on each other wall. A facility: the whole building is redrawn as the door overlay (D-3009)."""
    parts = [
        box("plinth", (27, 28, 1.5), (0, 0, 0.75), "plinth"),
        box("walls", (24, 26, 18), (0, 0, 10.5), "plaster"),
        box("roof", (27, 29, 2.5), (0, 0, 20.75), "purple"),
        box("roof_top", (21, 23, 1.5), (0, 0, 22.75), "purple_dark"),
    ]
    parts += facility_door(12.0, 13.0, 1.5, "purple", "person", "purple_dark")
    parts += wall_panels("sign", 12.0, 13.0, 6.0, (10, 12), "purple", "person", "white", faces=SIDE_FACES)
    for part in parts:
        part["tags"].add("facade")
    return parts


def info():
    """An octagonal teal kiosk with a tall pointed roof and a teal band carrying a white "i" on every side."""
    parts = [
        cylinder("plinth", 12.0, 0.0, 1.0, "plinth", vertices=8),
        cylinder("body", 10.0, 1.0, 13.0, "plaster", vertices=8),
        box("hatch", (2.0, 8, 5.0), (-9.4, 0, 9.0), "hatch"),
        box("shelf", (3.0, 10, 1.0), (-10.5, 0, 6.5), "timber"),
        box("band", (16, 16, 12), (0, 0, 19), "teal_dark"),
        cylinder("eaves", 13.0, 25.0, 26.5, "teal_dark", vertices=8),
        cylinder("roof", 12.5, 26.5, 36.0, "teal", vertices=8, radius_top=0.8),
    ]
    parts += wall_panels("sign", 8.0, 8.0, 13.5, (10, 11), "teal", "info", "white")
    return parts


def first_aid():
    """A white building under a green gable roof; a green door with a white cross on the front, and a green panel with
    the cross on each other wall (D-3003)."""
    parts = [
        box("plinth", (26, 26, 1.5), (0, 0, 0.75), "plinth"),
        box("walls", (22, 24, 16), (0, 0, 9.5), "white"),
        gable("roof", 27, 26, 17.5, 10.0, "green_roof"),
    ]
    parts += facility_door(11.0, 12.0, 1.5, "green", "cross", "green_roof")
    parts += wall_panels("sign", 11.0, 12.0, 4.0, (10, 12), "green", "cross", "white", faces=SIDE_FACES)
    for part in parts:
        part["tags"].add("facade")
    return parts


def gift():
    """A plastered shop with a red skirting, a red and cream striped awning and a red gift box with a cream ribbon on the roof: the gift
    box is the sign (ribbon on red), a cube every view sees two faces of."""
    parts = [
        box("plinth", (24, 24, 1.0), (0, 0, 0.5), "plinth"),
        box("body", (18, 22, 16), (2, 0, 9), "plaster"),
        box("skirt", (18.4, 22.4, 3), (2, 0, 2.5), "red"),
        box("counter", (5, 22, 1.5), (-8.5, 0, 9.75), "timber_dark"),
        box("window", (0.6, 16, 5), (-7.2, 0, 13.0), "hatch"),
    ]
    stripes = 5
    for i in range(stripes):
        width = 24.0 / stripes
        y = -12.0 + width * (i + 0.5)
        colour = "red" if i % 2 == 0 else "cream"
        parts.append(box(f"awning_{i}", (8.0, width, 1.5), (-10.0, y, 17.5), colour))
    parts += [
        box("roof", (22, 26, 2.0), (2, 0, 18.0), "timber_dark"),
        box("gift", (12, 12, 11), (3, 0, 24.5), "red", "field"),
        box("ribbon_x", (12.6, 2.6, 11.6), (3, 0, 24.5), "cream", "glyph"),
        box("ribbon_y", (2.6, 12.6, 11.6), (3, 0, 24.5), "cream", "glyph"),
        box("bow_a", (5.0, 1.5, 3.0), (3, 0, 31.5), "cream"),
        box("bow_b", (1.5, 5.0, 3.0), (3, 0, 31.5), "cream"),
    ]
    return parts


# asset name -> (builder, title, identity colour)
STALLS = {
    "stall_food": (food, "Food stall", "orange"),
    "stall_drink": (drink, "Drink stall", "blue"),
    "stall_toilets": (toilets, "Toilets", "purple"),
    "stall_info": (info, "Information kiosk", "teal"),
    "stall_first_aid": (first_aid, "First aid", "green"),
    "stall_gift": (gift, "Gift shop", "red"),
}
