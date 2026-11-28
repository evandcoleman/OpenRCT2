"""The M27 display species' window icons (spec docs/zoo/specs/2026-11-28-m27-display-species-reptiles-birds.md, D-3730):
seven reptiles and amphibians and nine birds, each a display-only species whose only art is this icon. One parts list
that the Blender model (display_icons.py) builds and the house icon guards (house_icon_guards.py) read. Pure Python,
no bpy. The style is the M26 species icons' (house_icon_parts.py): the same part constructors, 20 x 20 cell, side-on
camera and outline, the species' colours chosen from their real counterparts and painted in palette ramps.

Each icon is its species' image 0, like a tank species' (D-3419, package_parkobj.merge_icon_entries slot "image0"),
and the object's `display.icon` is 0. While a species object does not exist the icon is staged in
art/zoo/staged/<id>/ (zoo_common.merge_target); `make_all.sh display_icons` packages into the objects once they do.

M28 adds 21 more species (display_icon_parts_m28.py), merged into ICONS, COLOURS, BUILDERS and DISPLAY_SPECIES at the
end of this module, so the one `display_icons` asset holds every display-only species' icon.
"""
import math

try:  # Blender imports the models as a package; the guards put models/ on the path
    from models import display_icon_parts_m28 as m28
    from models.aquarium_icon_parts import SIDE_ON, SPECIES_CELL, box, cyl, ell, fin
    from models.house_icon_parts import HouseIcon, Placement, species_icon_name
except ImportError:
    import display_icon_parts_m28 as m28
    from aquarium_icon_parts import SIDE_ON, SPECIES_CELL, box, cyl, ell, fin
    from house_icon_parts import HouseIcon, Placement, species_icon_name

# sRGB 0..1, as house_icon_parts.COLOURS: the renderer's studio light darkens the shaded faces.
COLOURS = {
    "white": (0.93, 0.95, 0.95),
    "black": (0.05, 0.06, 0.06),
    "wood": (0.42, 0.26, 0.10),
    "eye_gold": (0.96, 0.82, 0.30),
    # reptiles and amphibians
    "anaconda": (0.44, 0.52, 0.16),
    "anaconda_belly": (0.72, 0.70, 0.30),
    "cobra": (0.26, 0.28, 0.10),
    "cobra_band": (0.86, 0.82, 0.52),
    "cobra_throat": (0.92, 0.84, 0.50),
    "iguana": (0.36, 0.68, 1.0),
    "iguana_dark": (0.18, 0.42, 0.80),
    "iguana_crest": (0.62, 0.84, 1.0),
    "turtle_shell": (0.36, 0.44, 0.24),
    "turtle_rim": (0.72, 0.76, 0.56),
    "turtle_skin": (0.60, 0.66, 0.50),
    "turtle_pale": (0.86, 0.90, 0.72),
    "hellbender": (0.40, 0.28, 0.12),
    "hellbender_fold": (0.82, 0.66, 0.40),
    "hellbender_spot": (0.16, 0.12, 0.06),
    "frog_red": (0.94, 0.08, 0.04),
    "frog_blue": (0.06, 0.24, 0.90),
    "komodo": (0.30, 0.26, 0.20),
    "komodo_dark": (0.16, 0.13, 0.09),
    "komodo_tongue": (1.0, 0.78, 0.20),
    # birds
    "rock_orange": (1.0, 0.46, 0.0),
    "rock_grey": (0.70, 0.72, 0.72),
    "pigeon_green": (0.12, 0.54, 0.36),
    "pigeon_blue": (0.10, 0.40, 0.46),
    "pigeon_head": (0.24, 0.28, 0.30),
    "pigeon_leg": (0.70, 0.20, 0.18),
    "aracari_red": (0.86, 0.06, 0.04),
    "aracari_bill": (0.94, 0.88, 0.66),
    "lettered_back": (0.24, 0.28, 0.08),
    "lettered_belly": (0.86, 0.88, 0.40),
    "lettered_eye": (0.40, 0.56, 0.70),
    "wtbe_green": (0.30, 0.60, 0.16),
    "wtbe_pale": (0.36, 0.74, 0.72),
    "tuft_yellow": (1.0, 0.94, 0.62),
    "maleo_pink": (0.98, 0.64, 0.56),
    "maleo_face": (0.96, 0.86, 0.50),
    "maleo_leg": (0.50, 0.54, 0.54),
    "tern_slate": (0.24, 0.27, 0.30),
    "tern_red": (0.86, 0.10, 0.06),
    "tern_wattle": (1.0, 0.76, 0.20),
    "puffin_orange": (1.0, 0.44, 0.06),
    "puffin_red": (0.88, 0.12, 0.06),
    "spoonbill_pink": (1.0, 0.56, 0.62),
    "spoonbill_carmine": (0.86, 0.14, 0.22),
    "spoonbill_bill": (0.62, 0.66, 0.52),
    "spoonbill_head": (0.80, 0.78, 0.56),
    "ibis_red": (0.96, 0.14, 0.06),
    "ibis_bill": (0.60, 0.20, 0.10),
}


def _species(species, ramps, elevation=SIDE_ON[0], azimuth=SIDE_ON[1]):
    return HouseIcon(species_icon_name(species), "species", (f"zoo.animal.{species}",), "image0", SPECIES_CELL,
                     elevation, azimuth, ramps)


# The spec's species ids (zoo.animal.<id>), each with the display kind it is shown in (for the review sheet; the
# display block itself is S1's).
DISPLAY_SPECIES = {
    "green_anaconda": "terrarium",
    "king_cobra": "terrarium",
    "blue_iguana": "terrarium",
    "fly_river_turtle": "terrarium",
    "eastern_hellbender": "terrarium",
    "poison_dart_frog": "terrarium",
    "komodo_dragon": "habitatCase",
    "andean_cock_of_the_rock": "aviaryRoom",
    "nicobar_pigeon": "aviaryRoom",
    "lettered_aracari": "aviaryRoom",
    "white_throated_bee_eater": "aviaryRoom",
    "maleo": "habitatCase",
    "inca_tern": "habitatCase",
    "tufted_puffin": "habitatCase",
    "roseate_spoonbill": "aviaryRoom",
    "scarlet_ibis": "aviaryRoom",
}

ICONS = (
    _species("green_anaconda", (5, 1, 0), elevation=55.0, azimuth=15.0),
    _species("king_cobra", (1, 2, 0), elevation=10.0, azimuth=10.0),
    _species("blue_iguana", (10, 0), elevation=22.0, azimuth=32.0),
    _species("fly_river_turtle", (6, 0), elevation=24.0, azimuth=40.0),
    _species("eastern_hellbender", (17, 2, 0), elevation=75.0, azimuth=0.0),
    _species("poison_dart_frog", (13, 10, 0), elevation=20.0, azimuth=30.0),
    _species("komodo_dragon", (17, 0, 14), elevation=62.0, azimuth=10.0),
    _species("andean_cock_of_the_rock", (14, 0, 2), azimuth=10.0),
    _species("nicobar_pigeon", (11, 15, 0, 4), azimuth=20.0),
    _species("lettered_aracari", (0, 1, 2, 13, 9), azimuth=5.0),
    _species("white_throated_bee_eater", (5, 15, 0, 2), azimuth=20.0),
    _species("maleo", (0, 8, 1), azimuth=20.0),
    _species("inca_tern", (0, 13, 14), azimuth=25.0),
    _species("tufted_puffin", (0, 14, 13, 1), elevation=8.0, azimuth=35.0),
    _species("roseate_spoonbill", (4, 13, 0, 6), azimuth=15.0),
    _species("scarlet_ibis", (13, 0), azimuth=15.0),
)


def icon(name):
    return next(i for i in ICONS if i.name == name)


def _chain(prefix, points, radii, colour_of):
    """Overlapping beads along `points` [(x, y, z)], radius `radii(j)`, colour `colour_of(j)`: a snake's body, a tail."""
    return [ell(f"{prefix}{j}", (radii(j),) * 3, p, colour_of(j)) for j, p in enumerate(points)]


# ---- reptiles and amphibians ----------------------------------------------------------------------------------------

def green_anaconda():
    """Seen from above, lying in a heavy S: olive with big black ovals, the head at the right raised a little."""
    n = 24
    pts = []
    for j in range(n):  # tail at the left, one and a half waves, the head end at the right
        t = j / (n - 1)
        pts.append((-10.0 + 19.0 * t, 5.6 * math.sin(math.radians(-90.0 + 540.0 * t)), 1.6 + 0.8 * t))
    parts = _chain("body", pts, lambda j: 1.4 + 1.4 * min(j, 6) / 6.0, lambda j: "anaconda")
    for j, (x, y, z) in enumerate(pts):
        if j % 2 == 1 and j > 2:  # the black ovals down the back
            parts.append(ell(f"spot{j}", (1.3, 1.3, 0.8), (x, y, z + 2.1), "black"))
    hx, hy, hz = pts[-1]
    parts += [ell("head", (3.2, 2.6, 1.6), (hx + 2.6, hy, hz + 0.6), "anaconda"),
              ell("stripe_a", (2.2, 0.4, 0.4), (hx + 2.4, hy - 1.7, hz + 1.2), "black"),
              ell("stripe_b", (2.2, 0.4, 0.4), (hx + 2.4, hy + 1.7, hz + 1.2), "black"),
              ell("eye_a", (0.6, 0.5, 0.5), (hx + 3.6, hy - 1.4, hz + 1.5), "eye_gold"),
              ell("eye_b", (0.6, 0.5, 0.5), (hx + 3.6, hy + 1.4, hz + 1.5), "eye_gold")]
    return parts


def king_cobra():
    """Reared up with its hood spread to the viewer: banded olive-brown, the pale throat, the coils on the ground."""
    parts = [fin("hood", [(-4.0, 6.0), (-5.6, 10.0), (-4.6, 13.8), (0.0, 15.4), (4.6, 13.8), (5.6, 10.0), (4.0, 6.0),
                          (0.0, 4.0)], 0.0, 1.0, "cobra"),
             fin("throat", [(-1.2, 5.0), (-1.6, 9.0), (0.0, 10.6), (1.6, 9.0), (1.2, 5.0)], -0.6, 0.4,
                 "cobra_throat"),
             ell("head", (2.0, 1.8, 1.4), (0.0, -0.6, 16.0), "cobra"),
             ell("snout", (1.2, 1.4, 0.9), (0.0, -2.0, 15.6), "cobra"),
             ell("eye_a", (0.5, 0.4, 0.5), (-1.2, -1.6, 16.6), "black"),
             ell("eye_b", (0.5, 0.4, 0.5), (1.2, -1.6, 16.6), "black"),
             cyl("neck", 1.8, 6.0, (0.0, 0.0, 3.0), "cobra", 10)]
    for i, z in enumerate((7.0, 9.6, 12.2)):  # pale chevrons across the hood, the king cobra's bands
        parts.append(fin(f"band{i}", [(-5.0, z - 0.6), (0.0, z + 0.8), (5.0, z - 0.6), (4.8, z + 0.2), (0.0, z + 1.6),
                                      (-4.8, z + 0.2)], -0.7, 0.4, "cobra_band"))
    ring = [(5.5 * math.cos(math.radians(a)), 2.5 + 3.0 * math.sin(math.radians(a)), 1.2) for a in range(-90, 260, 25)]
    parts += _chain("coil", ring, lambda j: 1.5, lambda j: "cobra_band" if j % 3 == 2 else "cobra")
    parts.append(ell("tail", (3.0, 0.9, 0.8), (-7.5, 1.0, 0.8), "cobra", rot=(0.0, 0.0, 0.4)))
    return parts


def _sprawl(prefix, x, side, colour, claw_colour, size=1.0):
    """A lizard's leg: the upper leg out sideways from the body, the forearm down to a splayed foot."""
    return [ell(f"{prefix}_upper", (1.0 * size, 1.8 * size, 0.9 * size), (x, side * 3.4 * size, -0.6), colour,
                rot=(side * 0.4, 0.0, 0.0)),
            ell(f"{prefix}_lower", (0.9 * size, 0.9 * size, 1.4 * size), (x + 0.2, side * 4.6 * size, -2.0 * size),
                colour),
            ell(f"{prefix}_foot", (1.5 * size, 1.1 * size, 0.4 * size), (x + 0.9, side * 4.8 * size, -3.2 * size),
                claw_colour)]


def blue_iguana():
    """Three quarters from the front, propped up on its front legs with the head raised: sky blue, a tall pale spiked
    crest down the back, a dewlap, the long tail trailing out behind."""
    parts = [ell("body", (5.0, 3.0, 2.4), (0.0, 0.0, 0.6), "iguana", rot=(0.0, -0.25, 0.0)),
             ell("back", (4.6, 2.2, 1.0), (-0.2, 0.0, 2.2), "iguana_dark", rot=(0.0, -0.25, 0.0)),
             ell("head", (3.0, 2.0, 2.0), (6.4, 0.0, 4.0), "iguana", rot=(0.0, 0.15, 0.0)),
             ell("jowl", (1.6, 1.8, 1.4), (5.2, 0.0, 2.6), "iguana"),
             fin("dewlap", [(4.4, 2.6), (6.8, 2.0), (5.0, 0.0)], 0.0, 1.0, "iguana_crest"),
             ell("eye_a", (0.6, 0.5, 0.6), (7.0, -1.6, 4.8), "black"),
             ell("eye_b", (0.6, 0.5, 0.6), (7.0, 1.6, 4.8), "black")]
    spikes = [(4.8, 6.0), (3.2, 5.0), (1.6, 4.4), (0.0, 3.8), (-1.6, 3.2), (-3.2, 2.4)]
    for i, (x, z) in enumerate(spikes):
        parts.append(fin(f"spike{i}", [(x - 0.9, z - 1.4), (x - 0.2, z + 1.6), (x + 0.9, z - 1.4)], 0.0, 0.8,
                         "iguana_crest"))
    tail = [(-5.0 - 1.9 * j, 0.5 * j, -0.8 - 0.2 * j) for j in range(7)]
    parts += _chain("tail", tail, lambda j: 1.7 - 0.2 * j, lambda j: "iguana_dark" if j % 2 else "iguana")
    parts += _sprawl("leg_back_near", -3.0, -1, "iguana_dark", "iguana_dark", 0.9)
    parts += _sprawl("leg_back_far", -3.0, 1, "iguana_dark", "iguana_dark", 0.9)
    for i, side in enumerate((-1, 1)):  # the front legs straight, propping the chest up
        parts.append(ell(f"arm{i}", (0.9, 0.9, 2.4), (3.8, side * 2.6, -0.6), "iguana_dark"))
        parts.append(ell(f"hand{i}", (1.3, 1.0, 0.4), (4.6, side * 2.8, -2.8), "iguana_dark"))
    return parts


def fly_river_turtle():
    """Swimming, three quarters from the front: a domed olive shell with a pale rim, the long front flippers mid-stroke
    (the near one swept down and forward, the far one raised above the shell), and the fleshy pig snout."""
    parts = [ell("shell", (6.0, 5.0, 2.8), (0.0, 0.0, 0.0), "turtle_shell"),
             ell("rim", (6.4, 5.4, 1.0), (0.0, 0.0, -0.9), "turtle_rim"),
             ell("ridge", (4.4, 0.9, 0.7), (0.0, 0.0, 2.5), "turtle_rim"),
             ell("neck", (2.2, 1.8, 1.6), (6.4, 0.0, -0.2), "turtle_skin"),
             ell("head", (2.4, 2.2, 2.0), (8.2, 0.0, 0.2), "turtle_skin"),
             ell("chin", (2.0, 1.8, 0.9), (8.4, 0.0, -0.9), "turtle_pale"),
             ell("snout", (1.8, 1.4, 1.3), (10.6, 0.0, 0.5), "turtle_skin"),
             ell("snout_tip", (0.7, 1.5, 1.3), (12.2, 0.0, 0.6), "turtle_pale"),
             ell("nostril_a", (0.4, 0.4, 0.4), (12.8, -0.5, 0.8), "black"),
             ell("nostril_b", (0.4, 0.4, 0.4), (12.8, 0.5, 0.8), "black"),
             ell("eye", (0.6, 0.5, 0.6), (9.0, -1.8, 1.0), "black"),
             # the front flippers: near one down and forward, far one up over the shell
             ell("flipper_near", (5.0, 1.4, 0.6), (4.0, -6.0, -2.4), "turtle_pale", rot=(0.5, 0.35, -0.5)),
             ell("flipper_far", (4.6, 1.3, 0.6), (2.0, 5.6, 3.2), "turtle_pale", rot=(-0.7, -0.3, 0.6)),
             ell("hind_near", (2.2, 1.2, 0.5), (-5.6, -4.6, -1.0), "turtle_pale", rot=(0.0, 0.0, 0.6)),
             ell("hind_far", (2.0, 1.1, 0.5), (-5.6, 4.6, -0.6), "turtle_pale", rot=(0.0, 0.0, -0.6))]
    return parts


def eastern_hellbender():
    """Seen from straight above, splayed flat on the riverbed: a broad flat round head with tiny eyes, a wrinkled
    body edged by a lighter ridged skin fold, four legs splayed out to the sides with pale toes, a paddle tail."""
    parts = [ell("body", (6.0, 2.6, 1.2), (0.0, 0.0, 0.0), "hellbender"),
             ell("head", (3.0, 3.6, 1.0), (6.8, 0.0, 0.0), "hellbender"),
             ell("lip", (2.2, 3.2, 0.5), (7.8, 0.0, -0.4), "hellbender_fold"),
             ell("eye_a", (0.4, 0.4, 0.4), (7.4, -1.9, 0.8), "black"),
             ell("eye_b", (0.4, 0.4, 0.4), (7.4, 1.9, 0.8), "black"),
             ell("tail", (4.4, 1.6, 0.8), (-9.2, 0.0, 0.0), "hellbender"),
             ell("tail_edge", (3.8, 1.9, 0.4), (-9.6, 0.0, -0.3), "hellbender_fold")]
    for side in (-1, 1):  # the ridged fold: alternating pale and dark bumps down each flank
        for j in range(7):
            parts.append(ell(f"fold{side}_{j}", (0.9, 0.9, 0.5), (4.6 - 1.6 * j, side * 2.8, -0.1),
                             "hellbender_fold" if j % 2 == 0 else "hellbender_spot"))
    for i, (x, y) in enumerate(((2.4, -0.8), (-1.6, 0.9), (-4.0, -0.5), (0.4, 0.2))):
        parts.append(ell(f"spot{i}", (0.9, 0.7, 0.3), (x, y, 1.0), "hellbender_spot"))
    # legs splayed out at 45 degrees: front legs forward and out, hind legs back and out
    for i, (x, side, ang) in enumerate(((3.4, -1, 0.7), (3.4, 1, -0.7), (-3.6, -1, -0.7), (-3.6, 1, 0.7))):
        dx = 1.0 if x > 0 else -1.0
        parts.append(ell(f"leg{i}", (2.6, 0.9, 0.6), (x + dx * 1.4, side * 4.4, -0.2), "hellbender",
                         rot=(0.0, 0.0, ang)))
        parts.append(ell(f"foot{i}", (1.2, 1.2, 0.4), (x + dx * 2.8, side * 6.2, -0.3), "hellbender_fold"))
    return parts


def poison_dart_frog():
    """Sitting up, three quarters from the front: a strawberry-red body with black spots, bright blue legs."""
    parts = [ell("body", (3.6, 3.0, 2.8), (0.0, 0.0, 2.6), "frog_red", rot=(0.0, -0.45, 0.0)),
             ell("head", (2.4, 2.8, 1.8), (3.2, 0.0, 4.4), "frog_red"),
             ell("snout", (1.4, 1.8, 1.2), (4.8, 0.0, 4.0), "frog_red"),
             ell("eye_a", (0.9, 0.8, 0.9), (3.4, -1.9, 5.6), "black"),
             ell("eye_b", (0.9, 0.8, 0.9), (3.4, 1.9, 5.6), "black"),
             ell("arm_a", (0.7, 0.7, 1.8), (3.4, -1.8, 1.4), "frog_blue"),
             ell("arm_b", (0.7, 0.7, 1.8), (3.4, 1.8, 1.4), "frog_blue"),
             ell("hand_a", (1.0, 0.9, 0.3), (4.0, -2.0, 0.2), "frog_blue"),
             ell("hand_b", (1.0, 0.9, 0.3), (4.0, 2.0, 0.2), "frog_blue")]
    for side in (-1, 1):  # the folded hind legs: thigh, shin and long foot on the ground
        parts.append(ell(f"thigh{side}", (2.6, 1.2, 1.4), (-1.0, side * 2.8, 1.4), "frog_blue",
                         rot=(0.0, 0.3, 0.0)))
        parts.append(ell(f"shin{side}", (2.2, 0.9, 0.9), (0.4, side * 3.6, 0.7), "frog_blue"))
        parts.append(ell(f"foot{side}", (1.8, 1.0, 0.3), (1.8, side * 4.0, 0.0), "frog_blue"))
    for i, (x, y, z) in enumerate(((-0.6, -1.8, 4.2), (-2.4, -0.6, 3.2), (0.8, -2.6, 2.4), (-1.8, -2.4, 1.6))):
        parts.append(ell(f"spot{i}", (0.6, 0.6, 0.6), (x, y, z), "black"))
    return parts


def komodo_dragon():
    """Seen from above: a heavy dark grey-brown body on legs splayed out to the sides, the long flat head with the
    yellow forked tongue flicking out, and the long thick tail curled round beside it so the whole lizard fits the cell."""
    parts = [ell("body", (6.0, 3.6, 2.6), (0.0, 0.0, 0.6), "komodo"),
             ell("belly", (5.4, 3.2, 1.4), (0.2, 0.0, -0.8), "komodo_dark"),
             ell("neck", (3.0, 2.4, 2.0), (5.8, 0.0, 1.0), "komodo"),
             ell("head", (3.2, 2.0, 1.5), (8.8, 0.0, 1.0), "komodo"),
             ell("brow", (1.4, 1.8, 0.6), (8.4, 0.0, 2.2), "komodo_dark"),
             ell("eye_a", (0.6, 0.5, 0.6), (8.8, -1.7, 1.8), "black"),
             ell("eye_b", (0.6, 0.5, 0.6), (8.8, 1.7, 1.8), "black"),
             # the forked tongue, flat in the ground plane so it shows from above: a stem and two tips
             ell("tongue", (1.6, 0.7, 0.4), (12.8, 0.0, 0.8), "komodo_tongue"),
             ell("tongue_a", (1.4, 0.6, 0.4), (14.8, -1.0, 0.8), "komodo_tongue", rot=(0.0, 0.0, -0.6)),
             ell("tongue_b", (1.4, 0.6, 0.4), (14.8, 1.0, 0.8), "komodo_tongue", rot=(0.0, 0.0, 0.6))]
    tail = [(-5.0 + 6.0 * math.cos(math.radians(90.0 + 30.0 * j)), -6.0 + 6.0 * math.sin(math.radians(90.0 + 30.0 * j)), 0.2 - 0.15 * j) for j in range(9)]
    parts += _chain("tail", tail, lambda j: 2.6 - 0.22 * j, lambda j: "komodo")
    for i, (x, side) in enumerate(((3.6, -1), (-3.4, -1), (3.6, 1), (-3.4, 1))):
        dx = 1.0 if x > 0 else -1.0
        parts.append(ell(f"leg{i}", (1.2, 2.4, 1.0), (x, side * 4.2, -0.4), "komodo", rot=(0.0, 0.0, -side * dx * 0.5)))
        parts.append(ell(f"foot{i}", (1.6, 1.2, 0.5), (x + dx * 1.4, side * 6.2, -0.8), "komodo_dark"))
    return parts


# ---- birds ----------------------------------------------------------------------------------------------------------

def _branch(x0=-7.0, x1=7.0, z=-5.0):
    return box("branch", (x1 - x0, 1.4, 1.4), ((x0 + x1) / 2.0, 0.0, z), "wood")


def andean_cock_of_the_rock():
    """Perched: blazing orange, the half-disc crest that hides the bill, black wings with the pale grey tertials."""
    return [_branch(x0=-5.0, x1=5.0),
            ell("body", (3.4, 2.8, 3.6), (0.0, 0.0, 0.0), "rock_orange", rot=(0.0, -0.3, 0.0)),
            ell("head", (2.4, 2.2, 2.2), (2.0, 0.0, 4.2), "rock_orange"),
            fin("crest", [(0.0, 4.0), (0.6, 6.8), (2.4, 8.4), (4.6, 8.0), (6.0, 6.2), (6.2, 4.0), (5.2, 2.8),
                          (3.0, 2.6)], 0.0, 1.6, "rock_orange"),
            ell("eye", (0.5, 0.4, 0.5), (3.4, -1.6, 4.8), "eye_gold"),
            ell("wing", (2.6, 0.9, 2.2), (-1.8, -2.3, -0.2), "black", rot=(0.0, -0.35, 0.0)),
            ell("tertials", (1.4, 0.7, 1.2), (-1.4, -2.8, 0.4), "rock_grey", rot=(0.0, -0.35, 0.0)),
            fin("tail", [(-3.0, -1.6), (-5.6, -5.6), (-4.4, -6.4), (-2.0, -2.8)], 0.0, 1.4, "black"),
            ell("foot", (0.9, 0.6, 0.5), (0.4, -0.8, -3.9), "rock_orange")]


def nicobar_pigeon():
    """Standing: a plump green body, the grey head with its long hackles down the neck, and the short white tail."""
    parts = [ell("body", (4.4, 3.0, 3.2), (0.0, 0.0, 0.0), "pigeon_green", rot=(0.0, 0.15, 0.0)),
             ell("wing", (3.6, 0.8, 2.2), (-0.6, -2.4, 0.4), "pigeon_blue", rot=(0.0, 0.15, 0.0)),
             ell("head", (1.8, 1.7, 1.8), (4.0, 0.0, 4.6), "pigeon_head"),
             ell("bill", (1.2, 0.5, 0.5), (5.9, 0.0, 4.4), "black"),
             ell("knob", (0.6, 0.4, 0.5), (5.2, 0.0, 5.1), "black"),
             ell("eye", (0.4, 0.3, 0.4), (4.6, -1.5, 5.0), "white"),
             fin("tail", [(-3.6, 0.6), (-7.4, 0.0), (-7.6, -1.6), (-3.8, -1.2)], 0.0, 2.0, "white"),
             cyl("leg_a", 0.4, 3.0, (0.8, -0.8, -4.0), "pigeon_leg", 6),
             cyl("leg_b", 0.4, 3.0, (-0.4, 0.8, -4.0), "pigeon_leg", 6),
             ell("toe_a", (1.0, 0.4, 0.3), (1.4, -0.8, -5.4), "pigeon_leg")]
    for i in range(5):  # hackles: long pointed feathers hanging from the nape over the shoulders
        x = 3.2 - 0.8 * i
        parts.append(fin(f"hackle{i}", [(x + 0.6, 3.6), (x - 1.2, -0.6 - 0.4 * i), (x - 0.2, 3.6)], -1.6 - 0.1 * i,
                         0.6, "pigeon_green" if i % 2 else "pigeon_blue"))
    return parts


def lettered_aracari():
    """A small toucan perched, side on: the long pale bill with the dark 'lettered' marks along its edge and a dark
    tip, the blackish head, olive-green back, yellow-green belly, red rump and a long dark tail."""
    parts = [box("branch", (6.0, 1.4, 1.4), (0.0, 0.0, -5.0), "wood"),
             ell("body", (2.8, 2.6, 3.8), (0.0, 0.0, 0.0), "lettered_back", rot=(0.0, -0.25, 0.0)),
             ell("belly", (2.2, 2.4, 3.2), (0.9, -0.5, -0.4), "lettered_belly", rot=(0.0, -0.25, 0.0)),
             ell("head", (2.2, 2.0, 2.1), (1.2, 0.0, 4.6), "black"),
             ell("throat", (1.4, 1.6, 1.2), (1.8, -0.4, 3.0), "black"),
             ell("eye_skin", (0.7, 0.4, 0.7), (2.0, -1.8, 5.0), "lettered_eye"),
             ell("eye", (0.35, 0.3, 0.35), (2.2, -2.1, 5.0), "black"),
             fin("bill_top", [(2.4, 6.2), (6.6, 5.2), (9.4, 3.4), (2.4, 4.0)], 0.0, 2.0, "aracari_bill"),
             fin("bill_low", [(2.4, 4.0), (9.4, 3.4), (7.0, 2.4), (2.4, 2.8)], 0.0, 1.8, "aracari_bill"),
             fin("bill_tip", [(7.8, 4.3), (9.4, 3.4), (8.2, 2.9)], 0.0, 2.1, "black"),
             fin("cutting_edge", [(2.4, 4.2), (8.0, 3.7), (8.0, 3.3), (2.4, 3.7)], 0.0, 2.1, "black"),
             ell("rump", (1.2, 1.4, 1.2), (-2.0, 0.0, -2.0), "aracari_red"),
             fin("tail", [(-1.8, -2.0), (-3.6, -11.0), (-2.2, -11.4), (-0.6, -3.0)], 0.0, 1.4, "lettered_back"),
             ell("foot", (0.8, 0.6, 0.5), (0.6, -0.8, -4.0), "black")]
    for i, x in enumerate((3.6, 5.0, 6.4)):  # the 'letters': dark marks rising from the edge of the upper bill
        parts.append(fin(f"letter{i}", [(x, 3.9), (x + 0.5, 3.8), (x + 0.1, 5.0 - 0.3 * i), (x - 0.3, 5.0 - 0.3 * i)],
                         0.0, 2.1, "black"))
    return parts


def white_throated_bee_eater():
    """Perched upright on a twig: a green back and wings, black cap and eye mask with a white brow, the white throat
    over a black throat band, pale blue-green below, a slim curved bill and the long tail streamers."""
    parts = [box("branch", (6.0, 1.2, 1.2), (0.0, 0.0, -4.6), "wood"),
             ell("body", (2.6, 2.4, 3.6), (0.0, 0.0, 0.0), "wtbe_green", rot=(0.0, -0.3, 0.0)),
             ell("breast", (2.0, 2.2, 3.0), (0.8, -0.4, -0.4), "wtbe_pale", rot=(0.0, -0.3, 0.0)),
             ell("head", (2.2, 2.0, 2.0), (1.3, 0.0, 4.2), "wtbe_green"),
             ell("cap", (1.9, 1.8, 0.9), (1.0, 0.0, 5.6), "black"),
             ell("brow", (1.6, 0.5, 0.4), (1.9, -1.8, 4.9), "white"),
             ell("mask", (1.8, 0.5, 0.5), (2.2, -1.9, 4.4), "black"),
             ell("throat", (1.7, 1.6, 1.2), (2.7, -1.2, 3.4), "white", rot=(0.0, -0.5, 0.0)),
             ell("band", (1.6, 1.8, 0.6), (2.5, -1.1, 2.0), "black"),
             ell("wing", (2.2, 0.7, 3.2), (-0.6, -2.2, 0.2), "wtbe_green", rot=(0.0, -0.3, 0.0)),
             ell("foot", (0.7, 0.5, 0.4), (0.4, -0.7, -3.8), "black")]
    bill = [(3.3 + 0.9 * j, -0.2, 4.1 - 0.12 * j * j) for j in range(5)]
    parts += _chain("bill", bill, lambda j: 0.65 - 0.07 * j, lambda j: "black")
    parts += [fin("tail", [(-1.6, -2.2), (-3.0, -7.6), (-1.8, -8.0), (-0.4, -2.8)], 0.0, 1.6, "wtbe_green"),
              fin("streamer", [(-2.4, -7.4), (-4.0, -13.0), (-3.4, -13.2), (-1.8, -7.8)], 0.0, 1.2, "black")]
    return parts


def maleo():
    """Walking: a large black-backed ground bird with a salmon-pink breast, bare yellow face and the black casque
    knob on the back of its head, its tail held up."""
    return [ell("body", (4.4, 3.0, 3.2), (0.0, 0.0, 0.0), "black"),
            ell("breast", (3.0, 2.6, 2.8), (2.0, -0.4, -0.4), "maleo_pink"),
            ell("neck", (1.4, 1.3, 2.2), (3.6, 0.0, 2.6), "black"),
            ell("head", (1.6, 1.5, 1.5), (4.4, 0.0, 4.8), "black"),
            ell("casque", (1.4, 1.1, 1.3), (3.4, 0.0, 6.0), "black", rot=(0.0, 0.6, 0.0)),
            ell("face", (1.0, 0.6, 0.9), (4.8, -1.2, 4.6), "maleo_face"),
            ell("eye", (0.35, 0.3, 0.35), (5.0, -1.6, 4.9), "black"),
            fin("bill", [(5.6, 5.0), (7.0, 4.5), (5.6, 4.0)], 0.0, 0.8, "maleo_face"),
            fin("tail", [(-3.6, 0.4), (-6.0, 4.0), (-4.4, 4.2), (-2.6, 1.6)], 0.0, 2.0, "black"),
            cyl("leg_a", 0.55, 3.4, (1.0, -0.8, -4.2), "maleo_leg", 6),
            cyl("leg_b", 0.55, 3.4, (-1.0, 0.8, -4.2), "maleo_leg", 6),
            ell("toe_a", (1.4, 0.5, 0.3), (1.6, -0.8, -5.8), "maleo_leg"),
            ell("toe_b", (1.4, 0.5, 0.3), (-0.4, 0.8, -5.8), "maleo_leg")]


def inca_tern():
    """Standing: dark slate grey, the long wings crossed over the tail, a red bill and feet, and the long white
    moustache curling down from its face."""
    return [ell("body", (3.8, 2.4, 2.6), (0.0, 0.0, 0.0), "tern_slate", rot=(0.0, 0.25, 0.0)),
            fin("wings", [(1.0, 1.8), (-7.0, -1.8), (-6.4, -2.6), (0.0, -0.6)], -1.6, 0.8, "black"),
            ell("head", (1.8, 1.7, 1.7), (3.4, 0.0, 3.0), "tern_slate"),
            fin("bill", [(4.6, 3.6), (8.2, 2.6), (4.6, 2.2)], 0.0, 1.2, "tern_red"),
            ell("wattle", (0.6, 0.5, 0.5), (4.8, -0.9, 2.4), "tern_wattle"),
            fin("moustache", [(4.4, 2.4), (4.0, 0.0), (2.6, -2.2), (3.4, -2.4), (5.0, -0.2), (5.4, 2.2)], -1.6, 0.6,
                "white"),
            ell("eye", (0.4, 0.3, 0.4), (3.8, -1.6, 3.5), "black"),
            cyl("leg_a", 0.5, 2.6, (0.6, -0.7, -3.0), "tern_red", 6),
            cyl("leg_b", 0.5, 2.6, (-0.6, 0.7, -3.0), "tern_red", 6),
            ell("foot", (1.2, 0.6, 0.35), (1.1, -0.7, -4.2), "tern_red")]


def tufted_puffin():
    """Standing upright, turned toward the viewer: black all over, the white face mask, the big orange-red bill, the
    long pale yellow tufts curving back from behind the eye, orange feet."""
    return [ell("body", (3.0, 2.8, 4.8), (0.0, 0.0, 0.0), "black"),
            ell("head", (2.4, 2.3, 2.3), (0.6, 0.0, 5.6), "black"),
            ell("face", (1.8, 1.8, 1.6), (1.4, -0.9, 5.4), "white"),
            ell("eye", (0.4, 0.3, 0.4), (2.0, -2.4, 6.0), "black"),
            fin("bill", [(2.8, 7.0), (4.6, 6.8), (6.8, 5.0), (6.2, 4.0), (2.8, 4.0)], 0.0, 1.9, "puffin_orange"),
            fin("bill_tip", [(4.8, 6.6), (6.8, 5.0), (6.2, 4.0), (4.8, 4.1)], 0.0, 2.0, "puffin_red"),
            fin("tuft", [(0.4, 6.8), (-1.6, 7.0), (-4.0, 5.0), (-4.8, 3.2), (-3.4, 4.2), (-1.4, 5.8), (0.6, 6.0)],
                -0.6, 2.6, "tuft_yellow"),
            ell("wing", (2.2, 0.6, 3.4), (-0.8, -2.6, 0.4), "black"),
            ell("foot_a", (1.6, 1.0, 0.5), (1.6, -1.2, -4.9), "puffin_orange"),
            ell("foot_b", (1.6, 1.0, 0.5), (1.2, 1.2, -4.9), "puffin_orange")]


def roseate_spoonbill():
    """Wading and feeding: pink with a carmine shoulder, body level on long legs, the neck reaching forward and down
    and the long flat bill ending in its spoon held low."""
    return [ell("body", (4.2, 2.6, 2.6), (0.0, 0.0, 0.0), "spoonbill_pink", rot=(0.0, 0.1, 0.0)),
            ell("shoulder", (2.0, 0.6, 1.2), (1.0, -2.2, 0.8), "spoonbill_carmine"),
            fin("tail", [(-3.6, 0.8), (-5.8, 0.0), (-3.4, -0.8)], 0.0, 1.6, "spoonbill_carmine"),
            ell("neck", (2.8, 1.0, 1.0), (4.6, 0.0, 0.4), "spoonbill_pink", rot=(0.0, 0.35, 0.0)),
            ell("head", (1.5, 1.3, 1.3), (7.4, 0.0, -0.6), "spoonbill_head"),
            ell("eye", (0.4, 0.3, 0.4), (7.8, -1.2, -0.2), "eye_gold"),
            fin("bill", [(8.2, -0.2), (10.4, -3.0), (9.8, -3.4), (7.8, -1.2)], 0.0, 0.8, "spoonbill_bill"),
            ell("spoon", (1.2, 0.6, 1.5), (10.8, 0.0, -4.4), "spoonbill_bill", rot=(0.0, -0.5, 0.0)),
            cyl("leg_a", 0.45, 6.0, (0.6, -0.6, -5.4), "spoonbill_carmine", 6),
            cyl("leg_b", 0.45, 6.0, (-0.8, 0.6, -5.4), "spoonbill_carmine", 6),
            ell("foot_a", (1.4, 0.5, 0.3), (1.2, -0.6, -8.4), "spoonbill_carmine")]


def scarlet_ibis():
    """Standing tall on one leg: scarlet all over, black wingtips, the long S-curved neck and the long down-curved
    bill."""
    parts = [ell("body", (3.6, 2.4, 2.6), (0.0, 0.0, 0.0), "ibis_red", rot=(0.0, 0.45, 0.0)),
             fin("tips", [(-2.2, 0.4), (-4.8, -2.6), (-3.8, -2.8), (-1.6, -0.8)], -1.6, 0.6, "black"),
             ell("neck_low", (1.0, 1.0, 2.0), (2.4, 0.0, 2.6), "ibis_red", rot=(0.0, 0.4, 0.0)),
             ell("neck_high", (0.9, 0.9, 2.0), (2.6, 0.0, 5.6), "ibis_red", rot=(0.0, -0.3, 0.0)),
             ell("head", (1.4, 1.2, 1.3), (3.4, 0.0, 7.8), "ibis_red"),
             ell("eye", (0.35, 0.3, 0.35), (3.8, -1.1, 8.2), "black"),
             cyl("leg", 0.45, 6.4, (0.2, -0.4, -5.2), "ibis_red", 6),
             ell("leg_folded", (1.6, 0.45, 0.45), (-0.6, 0.6, -2.6), "ibis_red", rot=(0.0, 0.6, 0.0)),
             ell("foot", (1.4, 0.5, 0.3), (0.8, -0.4, -8.4), "ibis_red")]
    bill = [(4.8 + 0.95 * j, 0.0, 7.6 - 0.22 * j * j) for j in range(7)]
    parts += _chain("bill", bill, lambda j: 0.6 - 0.04 * j, lambda j: "ibis_bill" if j > 3 else "ibis_red")
    return parts


BUILDERS = {
    species_icon_name(name): fn for name, fn in (
        ("green_anaconda", green_anaconda), ("king_cobra", king_cobra), ("blue_iguana", blue_iguana),
        ("fly_river_turtle", fly_river_turtle), ("eastern_hellbender", eastern_hellbender),
        ("poison_dart_frog", poison_dart_frog), ("komodo_dragon", komodo_dragon),
        ("andean_cock_of_the_rock", andean_cock_of_the_rock), ("nicobar_pigeon", nicobar_pigeon),
        ("lettered_aracari", lettered_aracari), ("white_throated_bee_eater", white_throated_bee_eater), ("maleo", maleo),
        ("inca_tern", inca_tern), ("tufted_puffin", tufted_puffin), ("roseate_spoonbill", roseate_spoonbill),
        ("scarlet_ibis", scarlet_ibis))
}


# M28 (spec docs/zoo/specs/2026-11-28-m28-display-species-batch2.md, S2): 21 more display-only species, drawn in
# display_icon_parts_m28.py and merged here, after M27's, so one asset holds every display-only icon.
COLOURS = {**COLOURS, **m28.COLOURS}
DISPLAY_SPECIES = {**DISPLAY_SPECIES, **m28.DISPLAY_SPECIES}
ICONS = ICONS + m28.ICONS
BUILDERS = {**BUILDERS, **{species_icon_name(name): fn for name, fn in m28.BUILDERS.items()}}


def parts(name):
    return BUILDERS[name]()


def placements():
    """Every icon in render and packaging order (one per species, into its own object)."""
    return [Placement(i.name, i.group, i.targets[0], i.slot, i.cell, i.elevation, i.azimuth, i.ramps) for i in ICONS]
