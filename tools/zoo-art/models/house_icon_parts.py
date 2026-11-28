"""The exhibit houses' window icons (M26, D-3732, D-3735): four display kinds and six display species, as one parts
list that the Blender model (house_icons.py) builds and the icon guards (house_icon_guards.py) read. Pure Python, no
bpy. The style is the aquarium's (aquarium_icon_parts.py, M24b): the same part constructors, cells, cameras and outline.

  kinds    terrarium, habitatCase, nocturnalCase, aviaryRoom: a display case seen from the game's own view (its far
           walls at -x and -y, its near sides open), 24 x 24, appended to each house theme that allows it, in the
           theme's order (house_guards.THEME_KINDS);
  species  ring-tailed lemur, Nile crocodile, Humboldt penguin, scarlet macaw, gorilla, giant tortoise: side on, a
           little above, 20 x 20, appended after every other image of the species' object, whose `display.icon` points
           at it (package_parkobj.merge_icon_entries, slot "display"). Their colours follow the species' own models.

Each icon lists the palette ramps the quantiser may use. A kind's first ramp is its identity (the guards hold the kinds
HUE_GAP_MIN apart); the species are told apart by silhouette and colour mix, since several are greys and browns.
"""
import math
from dataclasses import dataclass

try:  # Blender imports the models as a package; the guards put models/ on the path
    from models.aquarium_icon_parts import GAME_VIEW, SIDE_ON, SPECIES_CELL, TANK_CELL, _glass_box, box, cyl, ell, fin
except ImportError:
    from aquarium_icon_parts import GAME_VIEW, SIDE_ON, SPECIES_CELL, TANK_CELL, _glass_box, box, cyl, ell, fin

# Colours, as the aquarium icons' (aquarium_icon_parts.COLOURS): the renderer's studio light darkens shaded faces.
COLOURS = {
    "outline": (0.09, 0.13, 0.13),
    "white": (0.93, 0.95, 0.95),
    "black": (0.05, 0.06, 0.06),
    "frame": (0.16, 0.20, 0.20),
    "plinth": (0.36, 0.24, 0.10),
    "sand": (0.90, 0.80, 0.56),
    "rock": (0.50, 0.54, 0.54),
    "wood": (0.42, 0.26, 0.10),
    "wood_light": (0.62, 0.42, 0.18),
    "eye_gold": (0.96, 0.82, 0.30),
    # kinds
    "terra_back": (0.66, 0.68, 0.12),     # ramp 1: a warm basking glow
    "cactus": (0.18, 0.56, 0.10),
    "lizard": (0.42, 0.70, 0.12),
    "case_back": (0.30, 0.54, 0.38),      # ramp 11: a green habitat backdrop
    "chips": (0.66, 0.50, 0.26),
    "night_back": (0.30, 0.08, 0.50),     # ramp 12: dusk
    "night_floor": (0.14, 0.12, 0.22),
    "moon": (1.0, 0.92, 0.30),
    "sky_back": (0.22, 0.52, 0.96),       # ramp 10: the aviary's sky
    "grass": (0.36, 0.60, 0.22),
    "bird_red": (0.90, 0.10, 0.06),
    # species (their models' colours: ring_tailed_lemur.py, nile_crocodile.py, ...)
    "lemur_coat": (0.60, 0.62, 0.62),
    "lemur_saddle": (0.52, 0.46, 0.38),
    "lemur_eye": (1.0, 0.55, 0.10),
    "croc_coat": (0.30, 0.36, 0.16),
    "croc_scute": (0.10, 0.12, 0.05),
    "croc_flank": (0.62, 0.60, 0.28),
    "croc_eye": (0.85, 0.75, 0.20),
    "penguin_pink": (0.93, 0.45, 0.48),
    "macaw_red": (0.86, 0.05, 0.04),
    "macaw_yellow": (1.0, 0.80, 0.08),
    "macaw_blue": (0.07, 0.26, 0.86),
    "macaw_bill": (0.93, 0.88, 0.76),
    "gorilla_black": (0.05, 0.05, 0.05),
    "gorilla_coat": (0.07, 0.035, 0.014),  # the brown-black body hair, browner than the limbs (gorilla.py, ramp 17)
    "gorilla_silver": (0.62, 0.66, 0.66),
    "gorilla_crown": (0.62, 0.30, 0.10),
    "tortoise_shell": (0.30, 0.24, 0.10),
    "tortoise_scute": (0.68, 0.46, 0.16),
    "tortoise_skin": (0.56, 0.50, 0.40),
}


@dataclass(frozen=True)
class HouseIcon:
    name: str          # the model's empty; the packaged image is images/icon_<name>.png
    group: str         # "kind" or "species": the guards compare icons within a group
    targets: tuple     # the objects the icon is packaged into
    slot: str          # "tail" (a house's kind icons, after its own images) or "display" (a species, after all else)
    cell: tuple
    elevation: float
    azimuth: float
    ramps: tuple       # palette ramps the quantiser may use; a kind's first is its identity


@dataclass(frozen=True)
class Placement:
    """One icon packaged into one target: what render_sprites.render_icons and the packager read."""
    name: str
    group: str
    target: str
    slot: str
    cell: tuple
    elevation: float
    azimuth: float
    ramps: tuple


# D-3732: which themes allow each kind, and each theme's kinds in order (house_guards.THEME_KINDS mirrors it).
THEME_KINDS = {
    "reptile": ("terrarium", "habitatCase"),
    "bird": ("aviaryRoom", "habitatCase"),
    "nocturnal": ("nocturnalCase", "terrarium"),
    "small_mammal": ("habitatCase", "nocturnalCase"),
    "jungle": ("habitatCase", "terrarium", "aviaryRoom"),
}
KIND_ORDER = ("terrarium", "habitatCase", "nocturnalCase", "aviaryRoom")  # DisplayKind 4..7


def kind_icon_name(kind):
    return f"kind_{kind}"


def species_icon_name(species):
    return f"display_{species}"


def _kind(kind, ramps):
    targets = tuple(f"zoo.ride.house_{t}" for t, kinds in THEME_KINDS.items() if kind in kinds)
    return HouseIcon(kind_icon_name(kind), "kind", targets, "tail", TANK_CELL, *GAME_VIEW, ramps)


def _species(species, ramps, elevation=SIDE_ON[0], azimuth=SIDE_ON[1]):
    return HouseIcon(species_icon_name(species), "species", (f"zoo.animal.{species}",), "display", SPECIES_CELL,
                     elevation, azimuth, ramps)


# D-3735: the species with a display block, and the kind each is shown in (for the sheet; the block is track A's).
DISPLAY_SPECIES = {
    "ring_tailed_lemur": "habitatCase",
    "nile_crocodile": "terrarium",
    "humboldt_penguin": "habitatCase",
    "scarlet_macaw": "aviaryRoom",
    "gorilla": "habitatCase",
    "giant_tortoise": "terrarium",
}

ICONS = (
    _kind("terrarium", (1, 2, 7, 0, 17)),
    _kind("habitatCase", (11, 2, 0, 17)),
    _kind("nocturnalCase", (12, 1, 0, 9, 2)),
    _kind("aviaryRoom", (10, 5, 13, 0, 2)),
    _species("ring_tailed_lemur", (0, 17, 14)),
    _species("nile_crocodile", (6, 1, 0), elevation=40.0, azimuth=55.0),
    _species("humboldt_penguin", (0, 4, 8), elevation=10.0, azimuth=55.0),
    _species("scarlet_macaw", (13, 1, 10, 0, 2), azimuth=25.0),
    _species("gorilla", (0, 17, 2), elevation=10.0, azimuth=20.0),
    _species("giant_tortoise", (2, 17, 0), elevation=18.0),
)


def icon(name):
    return next(i for i in ICONS if i.name == name)


def placements():
    """Every (icon, target) in render and packaging order: per target, the kinds follow the theme's order."""
    out = []
    for theme, kinds in THEME_KINDS.items():
        for kind in kinds:
            i = icon(kind_icon_name(kind))
            out.append(Placement(i.name, i.group, f"zoo.ride.house_{theme}", i.slot, i.cell, i.elevation, i.azimuth,
                                 i.ramps))
    for i in ICONS:
        if i.group == "species":
            out.append(Placement(i.name, i.group, i.targets[0], i.slot, i.cell, i.elevation, i.azimuth, i.ramps))
    return out


# ---- kinds --------------------------------------------------------------------------------------------------------

def kind_terrarium():
    """A glass case glowing with a basking lamp: sand, a rock, a cactus, a lizard on the rock."""
    return _glass_box(22.0, 10.0, 7.0, "terra_back", "sand") + [
        ell("rock", (4.5, 2.8, 2.4), (-3.0, -1.5, 2.2), "rock"),
        cyl("cactus", 1.6, 5.4, (-8.0, 1.5, 4.2), "cactus", 10),
        cyl("cactus_arm", 1.0, 2.4, (-6.2, 1.5, 5.4), "cactus", 8),
        box("cactus_elbow", (2.4, 1.8, 1.4), (-6.8, 1.5, 4.0), "cactus"),
        ell("lizard", (3.0, 1.0, 0.8), (-2.0, -1.2, 4.8), "lizard"),
        ell("lizard_tail", (2.2, 0.6, 0.5), (-5.6, -2.0, 4.4), "lizard", rot=(0.0, 0.0, 0.5)),
        ell("dune", (5.0, 3.5, 1.4), (6.0, 1.0, 1.5), "sand"),
        box("lamp", (5.0, 2.0, 1.4), (2.0, -1.0, 9.6), "frame"),
    ]


def kind_habitat_case():
    """A planted case: wood chips, a log, a burrow under a stump."""
    return _glass_box(15.0, 15.0, 11.0, "case_back", "chips") + [
        cyl("stump", 2.4, 6.0, (-4.5, -2.5, 4.5), "wood", 10),
        ell("burrow", (1.8, 1.2, 1.4), (-3.0, 0.2, 2.0), "black"),
        box("log", (10.0, 2.6, 2.6), (2.0, 2.5, 2.8), "wood_light"),
        ell("log_end", (0.3, 1.3, 1.3), (7.1, 2.5, 2.8), "sand"),
        ell("bush", (3.0, 2.0, 3.0), (5.0, -3.5, 4.5), "grass"),
    ]


def kind_nocturnal_case():
    """A dark case under a moon: a branch with eyes shining on it."""
    return _glass_box(14.0, 10.0, 13.0, "night_back", "night_floor") + [
        ell("moon", (2.6, 0.5, 2.6), (-2.0, -4.3, 9.0), "moon"),
        box("branch", (11.0, 1.4, 1.4), (0.5, 0.0, 5.0), "wood"),
        box("branch_fork", (1.4, 1.4, 4.0), (4.5, 0.0, 3.0), "wood"),
        ell("animal", (2.2, 1.6, 1.8), (1.5, 0.5, 7.4), "night_floor"),
        ell("eye_a", (0.8, 0.5, 0.8), (2.6, 2.0, 7.9), "eye_gold"),
        ell("eye_b", (0.8, 0.5, 0.8), (3.6, 1.0, 7.9), "eye_gold"),
    ]


def kind_aviary_room():
    """A tall room of sky behind bars: a perch with a red bird on it."""
    height, hx, hy = 18.0, 6.0, 5.0
    parts = _glass_box(2 * hx, 2 * hy, height, "sky_back", "sand") + [
        box("perch", (9.0, 1.4, 1.4), (0.0, -1.0, 11.0), "wood"),
        ell("bird", (2.2, 1.5, 1.8), (1.0, -1.0, 13.4), "bird_red"),
        ell("bird_head", (1.2, 1.2, 1.2), (2.8, -1.0, 15.2), "bird_red"),
        fin("bird_tail", [(-0.5, 12.6), (-3.4, 9.6), (-1.8, 12.2)], -1.0, 1.0, "bird_red"),
        ell("bush", (2.6, 2.0, 2.0), (-3.0, -2.5, 2.8), "grass"),
    ]
    for i, x in enumerate((-3.0, 0.0, 3.0)):  # bars down the near long side
        parts.append(box(f"bar{i}", (0.5, 0.5, height), (x, hy, 1.5 + height / 2.0), "frame"))
    return parts


# ---- species ------------------------------------------------------------------------------------------------------

def ring_tailed_lemur():
    """On all fours, its black-and-white ringed tail arched up over its back."""
    parts = [ell("body", (6.0, 2.8, 3.0), (0.0, 0.0, 0.0), "lemur_coat"),
             ell("saddle", (4.5, 2.6, 1.6), (-0.5, 0.0, 1.8), "lemur_saddle"),
             ell("head", (2.6, 2.2, 2.3), (6.6, 0.0, 1.6), "lemur_coat"),
             ell("face", (1.6, 1.4, 1.6), (7.6, -1.1, 1.3), "white"),
             ell("mask", (0.9, 0.5, 0.8), (8.0, -2.2, 1.8), "black"),
             ell("eye", (0.4, 0.3, 0.4), (8.2, -2.6, 1.9), "lemur_eye"),
             ell("muzzle", (1.4, 0.9, 0.8), (9.6, -0.6, 0.6), "black"),
             ell("ear", (0.6, 0.5, 1.0), (5.6, -1.4, 3.8), "lemur_coat")]
    for i, (x, y) in enumerate(((4.0, -1.6), (4.0, 1.6), (-4.0, -1.6), (-4.0, 1.6))):
        parts.append(ell(f"leg{i}", (1.0, 0.9, 3.0), (x, y, -3.0), "lemur_coat"))
    for j in range(14):
        # a question mark: from the rump, back, up and forward over the back, ringed black and white
        a = math.radians(270.0 - 240.0 * j / 13.0)
        parts.append(ell(f"tail{j}", (1.1, 1.0, 1.1), (-6.0 + 5.0 * math.cos(a), 0.6, 5.0 + 5.0 * math.sin(a)),
                         "black" if j % 2 else "white"))
    return parts


def nile_crocodile():
    """Low and long, seen a little from above: the tail sweeps round to keep it in the cell."""
    parts = [ell("body", (7.0, 3.6, 2.0), (0.0, 0.0, 0.0), "croc_coat"),
             ell("flank", (6.4, 3.2, 1.2), (0.0, -0.6, -0.8), "croc_flank"),
             ell("head", (3.0, 2.4, 1.6), (7.5, 0.0, 0.2), "croc_coat"),
             ell("snout", (4.5, 1.3, 0.9), (11.5, 0.0, -0.3), "croc_coat"),
             box("teeth", (5.0, 0.3, 0.4), (11.5, -1.25, -0.9), "white"),
             ell("eye", (0.7, 0.6, 0.6), (8.0, -1.4, 1.6), "croc_eye"),
             ell("eye_far", (0.7, 0.6, 0.6), (8.0, 1.4, 1.6), "croc_eye")]
    for j in range(3):
        parts.append(ell(f"scute{j}", (1.4, 1.0, 0.5), (3.5 - 3.0 * j, 0.0, 1.9), "croc_scute"))
    for i, (x, y) in enumerate(((4.0, -3.4), (4.0, 3.4), (-4.0, -3.4), (-4.0, 3.4))):
        parts.append(ell(f"leg{i}", (1.4, 1.2, 1.0), (x, y, -1.4), "croc_coat"))
    tail = ((-6.5, 0.5), (-9.0, 0.0), (-11.5, -1.5), (-12.5, -4.0), (-11.5, -6.5), (-9.0, -8.0))
    for j, (x, y) in enumerate(tail):  # behind the body, curling round toward the near side
        size = 1.9 - 0.25 * j
        parts.append(ell(f"tail{j}", (size, size, size * 0.8), (x, y, -0.2), "croc_scute" if j % 2 else "croc_coat"))
    return parts


def humboldt_penguin():
    """Standing, turned toward the viewer: black back and head, the white band from the eye round to the throat, the
    black breast band across the white front, pink skin at the bill's base, flippers held out."""
    return [ell("body", (3.6, 3.4, 6.2), (0.0, 0.0, 0.0), "black"),
            ell("belly", (2.6, 3.0, 5.2), (1.4, 0.0, -0.6), "white"),
            ell("band", (2.7, 3.1, 0.6), (1.5, 0.0, 2.4), "black"),
            ell("head", (2.8, 2.6, 2.6), (0.6, 0.0, 7.4), "black"),
            ell("head_band", (2.4, 2.7, 0.6), (1.0, 0.0, 5.6), "white"),
            ell("face_pink", (0.9, 0.9, 0.7), (2.8, -1.0, 7.6), "penguin_pink"),
            ell("eye", (0.4, 0.3, 0.4), (2.4, -2.0, 8.2), "white"),
            ell("bill", (2.0, 0.6, 0.6), (4.4, -0.3, 7.4), "black", rot=(0.0, 0.2, 0.0)),
            ell("flipper_near", (0.9, 0.6, 3.6), (0.0, -3.6, 1.0), "black", rot=(0.5, 0.0, 0.0)),
            ell("flipper_far", (0.9, 0.6, 3.6), (0.0, 3.6, 1.0), "black", rot=(-0.5, 0.0, 0.0)),
            ell("foot_a", (1.5, 0.9, 0.5), (1.4, -1.4, -6.2), "black"),
            ell("foot_b", (1.5, 0.9, 0.5), (1.4, 1.4, -6.2), "black")]


def scarlet_macaw():
    """Perched upright on a branch, its long tail hanging: scarlet, a yellow and blue wing, a white face."""
    return [box("branch", (12.0, 1.4, 1.4), (0.0, 0.0, -5.0), "wood"),
            ell("body", (2.6, 2.4, 4.6), (0.0, 0.0, 0.0), "macaw_red", rot=(0.0, -0.25, 0.0)),
            ell("head", (2.2, 2.0, 2.0), (1.4, 0.0, 5.2), "macaw_red"),
            ell("face", (1.0, 0.6, 1.0), (2.4, -1.4, 5.0), "white"),
            ell("eye", (0.4, 0.3, 0.4), (2.4, -1.9, 5.3), "black"),
            ell("bill", (1.2, 0.9, 1.3), (3.6, 0.0, 4.6), "macaw_bill"),
            ell("bill_tip", (0.5, 0.6, 0.9), (4.3, 0.0, 3.8), "black"),
            ell("wing", (2.2, 0.8, 3.8), (-0.8, -1.9, 0.4), "macaw_yellow", rot=(0.0, -0.3, 0.0)),
            ell("flight", (1.8, 0.8, 3.0), (-1.6, -2.1, -1.8), "macaw_blue", rot=(0.0, -0.3, 0.0)),
            fin("tail", [(-1.0, -3.0), (-3.6, -11.5), (-2.4, -11.8), (0.6, -3.4)], 0.0, 1.2, "macaw_red"),
            fin("tail_tip", [(-3.0, -9.5), (-3.6, -11.5), (-2.4, -11.8), (-2.0, -9.7)], 0.0, 1.5, "macaw_blue"),
            ell("foot", (0.8, 0.6, 0.6), (0.6, -0.8, -4.2), "black")]


def gorilla():
    """A silverback knuckle-walking, side on: shoulders far above the hips on long straight arms, the back sloping down
    to short bent legs, the silver saddle on it, a flat face (no snout) under the brow, the tall crest with its rusty
    crown."""
    return [ell("body", (6.0, 3.6, 3.8), (-0.6, 0.0, 1.8), "gorilla_coat", rot=(0.0, -0.45, 0.0)),
            ell("saddle", (3.6, 3.0, 1.8), (-2.2, 0.0, 3.6), "gorilla_silver", rot=(0.0, -0.45, 0.0)),
            ell("shoulders", (3.2, 3.8, 3.4), (3.4, 0.0, 5.2), "gorilla_coat"),
            ell("head", (2.2, 2.0, 2.2), (6.4, 0.0, 5.8), "gorilla_black"),
            ell("crest", (1.9, 1.6, 1.9), (5.8, 0.0, 7.8), "gorilla_crown", rot=(0.0, -0.4, 0.0)),
            ell("brow", (0.8, 2.0, 0.6), (8.0, 0.0, 6.6), "gorilla_black"),
            ell("arm_near", (1.7, 1.5, 5.4), (4.8, -2.4, -0.6), "gorilla_black"),
            ell("arm_far", (1.6, 1.4, 5.2), (5.4, 2.4, -0.6), "gorilla_black"),
            ell("knuckles", (1.7, 1.5, 0.9), (5.4, -2.4, -5.6), "gorilla_black"),
            ell("thigh_near", (2.2, 1.6, 1.8), (-4.2, -2.0, -1.2), "gorilla_black"),
            ell("shin_near", (1.4, 1.4, 2.4), (-3.4, -2.0, -3.6), "gorilla_black"),
            ell("shin_far", (1.3, 1.3, 2.3), (-2.8, 2.0, -3.6), "gorilla_black"),
            ell("foot_near", (1.8, 1.2, 0.8), (-2.8, -2.0, -5.6), "gorilla_black")]


def giant_tortoise():
    """A high domed shell of light-rimmed scutes, neck stretched out, on thick grey legs."""
    parts = [ell("shell", (7.5, 6.0, 5.0), (0.0, 0.0, 2.0), "tortoise_shell"),
             ell("rim", (7.8, 6.2, 1.2), (0.0, 0.0, -0.8), "tortoise_scute"),
             ell("neck", (2.6, 1.4, 1.4), (7.2, 0.0, 0.6), "tortoise_skin", rot=(0.0, -0.3, 0.0)),
             ell("head", (1.9, 1.5, 1.4), (9.6, 0.0, 1.6), "tortoise_skin"),
             ell("eye", (0.35, 0.3, 0.35), (10.4, -1.3, 2.0), "black")]
    for i, (x, z) in enumerate(((-3.6, 4.0), (0.0, 5.4), (3.6, 4.0), (-5.2, 1.4), (-1.8, 2.2), (1.8, 2.2),
                                (5.2, 1.4))):
        parts.append(ell(f"scute{i}", (1.5, 0.5, 1.2), (x, -5.0 + 0.5 * abs(x) / 5.0, z), "tortoise_scute"))
    for i, (x, y) in enumerate(((4.6, -3.6), (4.6, 3.6), (-4.6, -3.6), (-4.6, 3.6))):
        parts.append(ell(f"leg{i}", (1.6, 1.5, 2.2), (x, y, -2.4), "tortoise_skin"))
    return parts


BUILDERS = {
    "kind_terrarium": kind_terrarium,
    "kind_habitatCase": kind_habitat_case,
    "kind_nocturnalCase": kind_nocturnal_case,
    "kind_aviaryRoom": kind_aviary_room,
    "display_ring_tailed_lemur": ring_tailed_lemur,
    "display_nile_crocodile": nile_crocodile,
    "display_humboldt_penguin": humboldt_penguin,
    "display_scarlet_macaw": scarlet_macaw,
    "display_gorilla": gorilla,
    "display_giant_tortoise": giant_tortoise,
}


def parts(name):
    return BUILDERS[name]()
