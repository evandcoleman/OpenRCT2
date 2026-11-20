"""The aquarium's eight window icons (M24b, D-3419): four tank kinds and four tank species, as one parts list that the
concept sheet (icon_concepts.py) draws and the Blender model (aquarium_icons.py) builds. Pure Python, no bpy.

Units are arbitrary: each icon is rendered by a camera fitted to its own model (render_sprites.render_icons), so only
proportions matter. Axes: x is the animal's length (head at +x) or the tank's length, y its depth, z up. A species is
seen nearly side on from -y (its eye is on the -y flank); a tank from the game's own view direction (the camera sits
on the +x, +y side), so a tank's far walls are at -x and -y and its near sides are left open to show what is inside.

Each icon has an identity ramp (zoo_palette): the colour that tells it apart from the others in its group. The icon
guards (aquarium_icon_guards.py) measure the packaged result against these.
"""
import math
from dataclasses import dataclass

# Shared colours, sRGB 0..1 (the renderer's studio light darkens the shaded faces).
COLOURS = {
    "outline": (0.09, 0.13, 0.13),
    "white": (0.93, 0.95, 0.95),
    "black": (0.05, 0.06, 0.06),
    "clown_orange": (1.0, 0.42, 0.06),
    "jelly_bell": (0.86, 0.80, 0.98),
    "jelly_gonad": (0.62, 0.36, 0.80),
    "jelly_arm": (0.76, 0.64, 0.92),
    "shark_slate": (0.44, 0.46, 0.70),
    "shark_belly": (0.86, 0.88, 0.92),
    "octopus_red": (0.70, 0.22, 0.22),
    "octopus_light": (0.86, 0.48, 0.46),
    "eye_gold": (0.96, 0.82, 0.30),
    "frame": (0.16, 0.20, 0.20),
    "plinth": (0.36, 0.24, 0.10),
    "sand": (0.90, 0.80, 0.56),
    "reef_water": (0.10, 0.62, 0.60),
    "coral_pink": (0.94, 0.52, 0.44),
    "coral_orange": (1.0, 0.50, 0.12),
    "jelly_water": (0.32, 0.06, 0.50),
    "tunnel_water": (0.20, 0.48, 0.92),
    "walkway": (0.55, 0.58, 0.58),
    "den_water": (0.30, 0.30, 0.62),
    "rock": (0.50, 0.54, 0.54),
    "gravel": (0.40, 0.44, 0.44),
}


@dataclass(frozen=True)
class Icon:
    name: str        # the model's empty and the packaged image name
    group: str       # "tank" or "species": the guards compare icons within a group
    target: str      # the object the icon is packaged into
    slot: str        # "image0" (a species' only image) or "tail" (after the aquarium's own images, in tank order)
    cell: tuple      # (w, h) px the window gives it
    elevation: float  # camera elevation, degrees
    azimuth: float    # camera azimuth, degrees (135 is the game's own view)
    ramps: tuple     # palette ramps the quantiser may use; the first is the identity ramp


SPECIES_CELL = (20, 20)
TANK_CELL = (24, 24)
SIDE_ON = (12.0, 15.0)    # a species' camera: a little above and ahead of side on
GAME_VIEW = (30.0, 135.0)  # a tank's camera: the game's projection

ICONS = (
    Icon("tank_reef", "tank", "zoo.ride.aquarium", "tail", TANK_CELL, *GAME_VIEW, (15, 8, 14, 2, 0)),
    Icon("tank_jellyfish", "tank", "zoo.ride.aquarium", "tail", TANK_CELL, *GAME_VIEW, (12, 0)),
    Icon("tank_shark_tunnel", "tank", "zoo.ride.aquarium", "tail", TANK_CELL, *GAME_VIEW, (10,)),
    Icon("tank_octopus_den", "tank", "zoo.ride.aquarium", "tail", TANK_CELL, *GAME_VIEW, (9, 0, 4)),
    Icon("clownfish", "species", "zoo.animal.clownfish", "image0", SPECIES_CELL, *SIDE_ON, (14, 0)),
    Icon("moon_jelly", "species", "zoo.animal.moon_jelly", "image0", SPECIES_CELL, 24.0, 15.0, (12,)),
    Icon("blacktip_reef_shark", "species", "zoo.animal.blacktip_reef_shark", "image0", SPECIES_CELL, *SIDE_ON, (9, 0)),
    Icon("giant_pacific_octopus", "species", "zoo.animal.giant_pacific_octopus", "image0", SPECIES_CELL, 20.0, 15.0,
         (4, 0)),
)

# The order TankKind numbers the tanks (zoo/aquarium/TankKind.h): the aquarium's tail icons follow it.
TANK_ORDER = ("tank_reef", "tank_jellyfish", "tank_shark_tunnel", "tank_octopus_den")


def icon(name: str) -> Icon:
    return next(i for i in ICONS if i.name == name)


# ---- part constructors: dicts the model and the sheet both read -------------------------------------------------

def ell(name, radii, loc, colour, rot=(0.0, 0.0, 0.0)):
    return {"kind": "ellipsoid", "name": name, "radii": radii, "loc": loc, "colour": colour, "rot": rot}


def box(name, size, loc, colour):
    return {"kind": "box", "name": name, "size": size, "loc": loc, "colour": colour}


def cyl(name, radius, depth, loc, colour, vertices=16):
    return {"kind": "cylinder", "name": name, "radius": radius, "depth": depth, "loc": loc, "colour": colour,
            "vertices": vertices}


def fin(name, points, y, thickness, colour):
    """A flat fin: polygon `points` in the x-z plane, `thickness` thick about y."""
    return {"kind": "prism", "name": name, "points": points, "y": y, "thickness": thickness, "colour": colour}


def arch(name, inner, outer, length, z, colour, x=0.0, segments=12):
    """Half an annulus about the x axis, standing on z: a tunnel `length` long centred at x."""
    return {"kind": "arch", "name": name, "inner": inner, "outer": outer, "length": length, "z": z, "x": x,
            "colour": colour, "segments": segments}


# ---- species ----------------------------------------------------------------------------------------------------

def clownfish():
    parts = [ell("body", (10.0, 3.5, 6.0), (0.0, 0.0, 0.0), "clown_orange"),
             fin("tail", [(-8.5, 0.0), (-14.0, 5.0), (-12.5, 0.0), (-14.0, -5.0)], 0.0, 1.0, "clown_orange"),
             fin("dorsal", [(-6.0, 4.5), (-2.0, 7.5), (3.0, 7.0), (5.0, 4.0)], 0.0, 1.0, "clown_orange"),
             ell("eye", (1.2, 0.7, 1.2), (7.6, -2.3, 1.4), "black")]
    # Three white bands with black edges: the black disc a little wider than the white one shows as an edge.
    for i, (x, scale) in enumerate(((4.2, 0.9), (-0.5, 1.0), (-6.2, 0.70))):
        parts.append(ell(f"band{i}_edge", (2.0, 3.65 * scale + 0.15, 6.05 * scale + 0.15), (x, 0.0, 0.0), "black"))
        parts.append(ell(f"band{i}", (1.3, 3.75 * scale + 0.2, 6.1 * scale + 0.2), (x, 0.0, 0.0), "white"))
    return parts


def moon_jelly():
    parts = [ell("bell", (8.0, 8.0, 4.2), (0.0, 0.0, 3.0), "jelly_bell")]
    for i in range(4):
        a = math.radians(45.0 + 90.0 * i)
        parts.append(ell(f"gonad{i}", (1.7, 1.7, 1.0), (3.4 * math.cos(a), 3.4 * math.sin(a), 6.3), "jelly_gonad"))
    for i, (x, y) in enumerate(((1.5, -1.0), (-1.5, -1.0), (1.0, 1.5), (-1.0, 1.5))):
        parts.append(ell(f"arm{i}", (0.9, 0.9, 5.5), (x, y, -3.5), "jelly_arm"))
    for i in range(8):
        a = math.radians(22.5 + 45.0 * i)
        parts.append(cyl(f"tentacle{i}", 0.35, 4.0, (7.2 * math.cos(a), 7.2 * math.sin(a), 0.2), "jelly_arm", 4))
    return parts


def blacktip_reef_shark():
    return [ell("body", (13.0, 3.6, 4.0), (0.0, 0.0, 0.0), "shark_slate"),
            ell("belly", (11.0, 3.2, 2.6), (1.0, -0.2, -1.6), "shark_belly"),
            fin("dorsal", [(-2.0, 3.0), (-3.2, 9.0), (4.0, 3.0)], 0.0, 1.0, "shark_slate"),
            fin("dorsal_tip", [(-2.4, 7.0), (-3.2, 9.0), (-1.0, 7.0)], 0.0, 1.3, "black"),
            fin("tail_upper", [(-11.0, 0.5), (-18.0, 7.5), (-15.0, 0.0)], 0.0, 1.0, "shark_slate"),
            fin("tail_upper_tip", [(-16.2, 5.5), (-18.0, 7.5), (-16.8, 4.4)], 0.0, 1.3, "black"),
            fin("tail_lower", [(-11.0, -0.5), (-16.0, -5.0), (-15.0, 0.0)], 0.0, 1.0, "shark_slate"),
            fin("pectoral", [(4.0, -2.0), (0.0, -7.0), (1.5, -2.0)], -3.0, 0.8, "shark_slate"),
            fin("pectoral_tip", [(0.8, -5.8), (0.0, -7.0), (1.0, -6.0)], -3.2, 1.0, "black"),
            ell("eye", (0.9, 0.5, 0.9), (9.0, -2.9, 1.0), "black")]


def giant_pacific_octopus():
    parts = [ell("mantle", (5.0, 5.0, 6.5), (-1.5, 0.0, 8.0), "octopus_red", rot=(0.0, -0.35, 0.0)),
             ell("head", (4.6, 4.8, 3.8), (1.2, 0.0, 3.2), "octopus_red"),
             ell("eye", (1.3, 1.0, 1.3), (3.8, -3.3, 4.4), "eye_gold"),
             ell("pupil", (0.9, 0.6, 0.5), (4.1, -3.9, 4.4), "black")]
    # Six arms hanging below the head and curling out to either side, seen side on: a chain of overlapping beads
    # that thins to the tip. The near arms (y < 0) have light tips, the suckers' colour.
    for i, (side, depth, reach) in enumerate(((1, -2.5, 1.0), (-1, -2.5, 0.9), (1, 0.0, 0.8), (-1, 0.0, 1.05),
                                              (1, 2.5, 0.7), (-1, 2.5, 0.75))):
        for j in range(8):
            t = j / 7.0
            angle = math.radians(-100.0 + 230.0 * t)  # down, out, then curling back up at the tip
            radius = 3.0 + 5.5 * t * reach
            x = 1.0 + side * (2.0 + radius * (0.5 + 0.5 * math.cos(angle))) * reach
            z = 0.5 + radius * 0.55 * math.sin(angle) - 1.5 * (1 - t)
            size = 1.7 - 1.0 * t
            colour = "octopus_light" if j >= 6 and depth < 0 else "octopus_red"
            parts.append(ell(f"arm{i}_{j}", (size, size, size), (x, depth, z), colour))
    return parts


# ---- tanks ------------------------------------------------------------------------------------------------------

def _glass_box(length, depth, height, water, floor):
    """A frame tank: a plinth, a floor, water on the two far walls, and a dark frame of rims and posts."""
    hx, hy = length / 2.0, depth / 2.0
    top = 1.5 + height
    parts = [box("plinth", (length + 1.0, depth + 1.0, 2.0), (0.0, 0.0, -1.0), "plinth"),
             box("floor", (length, depth, 1.5), (0.0, 0.0, 0.75), floor),
             box("wall_back", (length, 0.8, height), (0.0, -hy + 0.4, 1.5 + height / 2.0), water),
             box("wall_left", (0.8, depth, height), (-hx + 0.4, 0.0, 1.5 + height / 2.0), water)]
    for i, (x, y) in enumerate(((-hx, -hy), (hx, -hy), (-hx, hy), (hx, hy))):
        parts.append(box(f"post{i}", (0.8, 0.8, height + 1.5), (x, y, (height + 1.5) / 2.0), "frame"))
    for i, y in enumerate((-hy, hy)):
        parts.append(box(f"rim_x{i}", (length + 0.8, 0.8, 0.8), (0.0, y, top), "frame"))
    for i, x in enumerate((-hx, hx)):
        parts.append(box(f"rim_y{i}", (0.8, depth + 0.8, 0.8), (x, 0.0, top), "frame"))
    return parts


def tank_reef():
    return _glass_box(16.0, 12.0, 12.0, "reef_water", "sand") + [
        ell("coral0", (2.6, 2.0, 3.6), (-4.0, -3.0, 3.6), "coral_pink"),
        ell("coral1", (2.2, 2.0, 2.6), (2.0, -3.8, 2.8), "coral_orange"),
        ell("coral2", (1.8, 1.8, 4.2), (-1.0, -4.4, 4.6), "coral_pink"),
        ell("coral3", (2.0, 1.6, 2.2), (-5.5, 2.0, 2.6), "coral_orange"),
        ell("fish0", (2.0, 0.9, 1.3), (3.0, 0.0, 8.0), "clown_orange"),
    ]


def tank_jellyfish():
    parts = [cyl("base", 7.0, 2.0, (0.0, 0.0, 1.0), "plinth"),
             cyl("water", 6.0, 16.0, (0.0, 0.0, 10.0), "jelly_water"),
             cyl("cap", 6.6, 1.2, (0.0, 0.0, 18.4), "frame")]
    # Jellies drift against the front of the column, toward the camera (+x, +y).
    for i, (angle, z) in enumerate(((45.0, 5.5), (20.0, 11.0), (70.0, 14.5))):
        a = math.radians(angle)
        parts.append(ell(f"jelly{i}", (1.9, 1.9, 1.5), (5.4 * math.cos(a), 5.4 * math.sin(a), z), "jelly_bell"))
    return parts


def tank_shark_tunnel():
    return [box("walkway", (18.0, 9.0, 1.0), (0.0, 0.0, 0.5), "walkway"),
            arch("tunnel", 6.0, 7.6, 18.0, 1.0, "tunnel_water"),
            arch("ring_near", 5.8, 7.9, 1.0, 1.0, "frame", x=8.6),
            arch("ring_far", 5.8, 7.9, 1.0, 1.0, "frame", x=-8.6),
            ell("shark", (5.0, 2.0, 1.4), (0.5, 0.0, 8.9), "black"),
            fin("shark_fin", [(-0.5, 9.8), (0.5, 12.6), (2.4, 9.8)], 0.0, 1.0, "black"),
            fin("shark_tail", [(-4.0, 8.9), (-6.8, 11.2), (-6.0, 8.9)], 0.0, 1.0, "black")]


def tank_octopus_den():
    return _glass_box(16.0, 12.0, 7.0, "den_water", "gravel") + [
        ell("rock", (5.5, 4.5, 6.0), (-2.5, -2.0, 4.0), "rock"),
        ell("hole", (2.0, 2.0, 2.4), (1.6, 1.0, 4.0), "black"),
        ell("arm0", (1.6, 1.6, 1.3), (3.0, 2.4, 2.8), "octopus_red"),
        ell("arm1", (1.5, 1.5, 1.2), (4.6, 3.6, 2.4), "octopus_red"),
        ell("arm2", (1.3, 1.3, 1.2), (5.9, 4.3, 3.0), "octopus_red"),
        ell("arm3", (1.1, 1.1, 1.1), (6.5, 4.6, 4.3), "octopus_light"),
    ]


BUILDERS = {
    "tank_reef": tank_reef,
    "tank_jellyfish": tank_jellyfish,
    "tank_shark_tunnel": tank_shark_tunnel,
    "tank_octopus_den": tank_octopus_den,
    "clownfish": clownfish,
    "moon_jelly": moon_jelly,
    "blacktip_reef_shark": blacktip_reef_shark,
    "giant_pacific_octopus": giant_pacific_octopus,
}


def parts(name: str) -> list:
    return BUILDERS[name]()
