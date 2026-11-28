"""The M28 display species' window icons (spec docs/zoo/specs/2026-11-28-m28-display-species-batch2.md, S2): the
Madagascar!, JungleWorld, Mouse House and World of Darkness animals, each a display-only species whose only art is
this icon. display_icon_parts.py merges these into its one parts list (ICONS, COLOURS, BUILDERS, DISPLAY_SPECIES), so
the model, the packager and the guards see one asset. Pure Python, no bpy; the style and conventions are M27's: x is
the animal's forward (right in the icon), z up, -y the side the camera sees.

Each species is drawn by the tell the spec pins for it. The tree dwellers share branches and hanging tails, so their
poses differ on purpose: the red-ruffed lemur clings to an upright trunk, the tree kangaroo sits upright on a branch,
the langur walks along one, the gibbon swings from one arm, the sloth hangs beneath, the slow loris grips a slanting
branch face on, and the aye-aye crouches with its plume of a tail raised. The three bats are three poses: the
Rodrigues fruit bat hangs head down with its wings half open, the Egyptian fruit bat flies with its wings raised, and
the vampire bat stands on all fours, wings folded, elbows high.
"""
import math

try:  # Blender imports the models as a package; the guards put models/ on the path
    from models.aquarium_icon_parts import SIDE_ON, SPECIES_CELL, box, ell, fin
    from models.house_icon_parts import HouseIcon, species_icon_name
except ImportError:
    from aquarium_icon_parts import SIDE_ON, SPECIES_CELL, box, ell, fin
    from house_icon_parts import HouseIcon, species_icon_name

# sRGB 0..1, as display_icon_parts.COLOURS (which already holds white, black, wood and eye_gold).
COLOURS = {
    "lemur_red": (0.80, 0.10, 0.02),
    "bark": (0.34, 0.32, 0.28),
    "sifaka_cream": (0.94, 0.90, 0.80),
    "sifaka_maroon": (0.50, 0.14, 0.10),
    "sifaka_crown": (0.30, 0.18, 0.10),
    "fosa": (0.66, 0.42, 0.20),
    "fosa_dark": (0.42, 0.25, 0.11),
    "fosa_belly": (0.82, 0.62, 0.38),
    "radiated_shell": (0.02, 0.015, 0.01),
    "radiated_star": (0.92, 0.84, 0.44),
    "radiated_skin": (0.80, 0.70, 0.40),
    "cham_green": (0.22, 0.80, 0.24),
    "cham_teal": (0.08, 0.66, 0.70),
    "cham_stripe": (0.86, 0.96, 0.84),
    "cham_red": (0.90, 0.24, 0.10),
    "ape_black": (0.05, 0.05, 0.06),
    "gibbon_face": (0.26, 0.24, 0.22),
    "langur_sheen": (0.24, 0.26, 0.40),
    "tapir_white": (0.90, 0.90, 0.88),
    "gharial": (0.42, 0.48, 0.26),
    "gharial_dark": (0.24, 0.28, 0.18),
    "gharial_pale": (0.78, 0.80, 0.56),
    "tk_red": (0.60, 0.22, 0.08),
    "tk_gold": (0.98, 0.76, 0.34),
    "bat_dark": (0.20, 0.16, 0.12),
    "bat_wing": (0.06, 0.05, 0.04),
    "rodrigues_gold": (0.78, 0.52, 0.16),
    "egbat": (0.66, 0.52, 0.34),
    "egbat_wing": (0.38, 0.28, 0.18),
    "vamp": (0.30, 0.21, 0.15),
    "vamp_face": (0.74, 0.46, 0.40),
    "mole_pink": (0.96, 0.68, 0.60),
    "mole_fold": (0.74, 0.42, 0.36),
    "mole_teeth": (0.98, 0.90, 0.52),
    "cloud": (0.42, 0.36, 0.28),
    "cloud_light": (0.64, 0.58, 0.48),
    "chin_grey": (0.60, 0.62, 0.66),
    "chin_light": (0.88, 0.88, 0.90),
    "chin_ear": (0.80, 0.64, 0.66),
    "shrew": (0.50, 0.42, 0.32),
    "shrew_dark": (0.26, 0.20, 0.14),
    "ayeaye": (0.14, 0.11, 0.08),
    "ayeaye_grizzle": (0.46, 0.42, 0.36),
    "ayeaye_eye": (1.0, 0.62, 0.08),
    "ayeaye_finger": (0.82, 0.76, 0.66),
    "loris": (0.58, 0.46, 0.32),
    "loris_dark": (0.22, 0.14, 0.08),
    "loris_face": (0.92, 0.86, 0.72),
    "sandcat": (0.88, 0.76, 0.54),
    "sandcat_pale": (0.96, 0.92, 0.80),
    "sandcat_dark": (0.24, 0.17, 0.10),
    "sloth": (0.50, 0.42, 0.30),
    "sloth_light": (0.74, 0.66, 0.50),
    "sloth_mask": (0.16, 0.12, 0.08),
}

# The spec's pinned ids (zoo.animal.<id>), each with the display kind it is likely shown in (for the review sheet;
# the display block itself is S1's).
DISPLAY_SPECIES = {
    "red_ruffed_lemur": "habitatCase",
    "coquerels_sifaka": "habitatCase",
    "fosa": "habitatCase",
    "radiated_tortoise": "terrarium",
    "panther_chameleon": "terrarium",
    "white_cheeked_gibbon": "habitatCase",
    "ebony_langur": "habitatCase",
    "malayan_tapir": "habitatCase",
    "indian_gharial": "terrarium",
    "matschies_tree_kangaroo": "habitatCase",
    "rodrigues_fruit_bat": "habitatCase",
    "naked_mole_rat": "nocturnalCase",
    "giant_cloud_rat": "habitatCase",
    "chinchilla": "habitatCase",
    "giant_elephant_shrew": "habitatCase",
    "aye_aye": "nocturnalCase",
    "slow_loris": "nocturnalCase",
    "common_vampire_bat": "nocturnalCase",
    "egyptian_fruit_bat": "nocturnalCase",
    "sand_cat": "nocturnalCase",
    "two_toed_sloth": "nocturnalCase",
}

def _species(species, ramps, elevation=SIDE_ON[0], azimuth=SIDE_ON[1]):
    """An M28 icon: image 0 of zoo.animal.<species>, as M27's (display_icon_parts._species)."""
    return HouseIcon(species_icon_name(species), "species", (f"zoo.animal.{species}",), "image0", SPECIES_CELL,
                     elevation, azimuth, ramps)


ICONS = (
    _species("red_ruffed_lemur", (13, 14, 4, 0), azimuth=20.0),
    _species("coquerels_sifaka", (0, 2, 4), azimuth=5.0),
    _species("fosa", (8, 2, 17, 0)),
    _species("radiated_tortoise", (17, 1, 0), elevation=45.0, azimuth=30.0),
    _species("panther_chameleon", (7, 15, 0, 2, 13)),
    _species("white_cheeked_gibbon", (0, 2)),
    _species("ebony_langur", (0, 9, 2)),
    _species("malayan_tapir", (0, 2)),
    _species("indian_gharial", (6, 1, 0), elevation=60.0, azimuth=15.0),
    _species("matschies_tree_kangaroo", (8, 14, 2, 0), azimuth=25.0),
    _species("rodrigues_fruit_bat", (17, 14, 2), elevation=10.0, azimuth=20.0),
    _species("naked_mole_rat", (8, 4, 2, 0)),
    _species("giant_cloud_rat", (17, 0, 2)),
    _species("chinchilla", (0, 9, 4)),
    _species("giant_elephant_shrew", (17, 2, 0)),
    _species("aye_aye", (0, 17, 14, 2), azimuth=5.0),
    _species("slow_loris", (2, 17, 0, 14), azimuth=10.0),
    _species("common_vampire_bat", (17, 0, 4, 8)),
    _species("egyptian_fruit_bat", (2, 17, 8, 0), elevation=10.0, azimuth=30.0),
    _species("sand_cat", (2, 17, 0), azimuth=35.0),
    _species("two_toed_sloth", (17, 2, 0)),
)


def chain(prefix, points, radii, colour_of):
    """Overlapping beads along `points` [(x, y, z)], radius `radii(j)`, colour `colour_of(j)`: a tail, a limb."""
    return [ell(f"{prefix}{j}", (radii(j),) * 3, p, colour_of(j)) for j, p in enumerate(points)]


def line(a, b, n):
    """`n` points from a to b inclusive."""
    return [tuple(a[k] + (b[k] - a[k]) * j / (n - 1) for k in range(3)) for j in range(n)]


def limb(prefix, a, b, radius, colour, n=None):
    """A straight limb of beads from a to b, a radius apart at most, so they overlap and render unbroken."""
    if n is None:
        n = max(2, math.ceil(math.dist(a, b) / radius) + 1)
    return chain(prefix, line(a, b, n), lambda j: radius, lambda j: colour)


# ---- Madagascar! ------------------------------------------------------------------------------------------------

def red_ruffed_lemur():
    """Clinging upright to a trunk, looking back over its shoulder: rusty red body, black face and crown with a white
    cheek ruff, black hands and feet, the long black tail hanging down and curling out at the end."""
    parts = [box("trunk", (2.6, 2.0, 16.0), (3.0, 1.6, 0.0), "bark"),
             ell("body", (2.8, 2.4, 4.6), (0.4, -0.2, 0.6), "lemur_red"),
             ell("head", (1.9, 1.8, 1.8), (0.4, -0.4, 6.0), "black"),
             ell("muzzle", (1.2, 0.9, 0.8), (-1.6, -0.6, 5.6), "black"),
             ell("ruff", (1.0, 0.6, 1.3), (1.2, -1.8, 5.4), "white"),
             ell("eye", (0.4, 0.3, 0.4), (-0.8, -2.0, 6.4), "eye_gold"),
             ell("thigh", (1.6, 1.3, 2.4), (1.0, -1.6, -3.0), "lemur_red"),
             ell("foot", (1.0, 0.8, 0.7), (2.6, -1.6, -4.6), "black")]
    parts += limb("arm", (1.4, -1.8, 3.4), (3.0, -1.4, 5.0), 0.7, "black")
    parts += limb("arm_far", (1.6, 1.0, 3.0), (3.0, 1.0, 4.2), 0.6, "black")
    parts += limb("tail", (-0.8, 0.0, -3.2), (-1.6, 0.0, -8.0), 1.1, "black")
    parts += limb("tail_end", (-1.6, 0.0, -8.0), (-4.0, 0.0, -9.6), 1.0, "black")
    return parts


def coquerels_sifaka():
    """Dancing upright, face on, arms flung up in a V and legs bent mid-hop: cream-white with maroon chest, upper arms
    and thighs, the black face under a dark crown, the long cream tail trailing to one side."""
    parts = [ell("body", (2.2, 1.8, 3.6), (0.0, 0.0, 0.0), "sifaka_cream"),
             ell("chest", (1.3, 0.6, 1.8), (0.0, -1.5, 1.0), "sifaka_maroon"),
             ell("head", (1.7, 1.6, 1.7), (0.0, -0.2, 5.0), "sifaka_cream"),
             ell("crown", (1.4, 1.2, 0.7), (0.0, 0.0, 6.3), "sifaka_crown"),
             ell("face", (1.0, 0.6, 1.1), (0.0, -1.5, 4.7), "black"),
             ell("eye_a", (0.3, 0.2, 0.3), (-0.45, -2.0, 5.0), "eye_gold"),
             ell("eye_b", (0.3, 0.2, 0.3), (0.45, -2.0, 5.0), "eye_gold")]
    for side, sx in (("a", -1.0), ("b", 1.0)):
        parts += limb(f"upper_arm_{side}", (sx * 1.8, 0.0, 2.6), (sx * 3.4, 0.0, 4.6), 0.8, "sifaka_maroon")
        parts += limb(f"forearm_{side}", (sx * 3.4, 0.0, 4.6), (sx * 4.8, 0.0, 7.4), 0.7, "sifaka_cream")
        parts.append(ell(f"hand_{side}", (0.6, 0.5, 0.6), (sx * 5.0, 0.0, 8.0), "black"))
        parts += limb(f"thigh_{side}", (sx * 1.4, 0.0, -2.4), (sx * 3.6, -0.4, -4.4), 1.1, "sifaka_maroon")
        parts += limb(f"shin_{side}", (sx * 3.6, -0.4, -4.4), (sx * 2.8, -0.4, -7.6), 0.8, "sifaka_cream")
        parts.append(ell(f"foot_{side}", (1.0, 0.8, 0.5), (sx * 2.8, -0.6, -8.0), "black"))
    parts += limb("tail", (0.6, 1.2, -2.4), (6.6, 1.2, -4.2), 0.85, "sifaka_cream")
    parts += limb("tail_end", (6.6, 1.2, -4.2), (8.0, 1.2, -2.4), 0.8, "sifaka_cream")
    return parts


def fosa():
    """Walking side on: a low, long tawny body like a slim cat, a small round head, short legs and a tail as long as
    its body, held low."""
    parts = [ell("body", (5.0, 2.2, 2.3), (0.0, 0.0, 0.0), "fosa"),
             ell("back", (4.4, 1.9, 1.0), (0.0, 0.0, 1.5), "fosa_dark"),
             ell("belly", (3.8, 1.7, 0.9), (0.4, -0.4, -1.4), "fosa_belly"),
             ell("head", (1.9, 1.7, 1.7), (5.6, 0.0, 1.1), "fosa"),
             ell("muzzle", (1.1, 0.9, 0.8), (7.3, -0.2, 0.6), "fosa_belly"),
             ell("nose", (0.4, 0.4, 0.4), (8.3, -0.2, 0.8), "black"),
             ell("ear", (0.6, 0.4, 0.7), (5.0, -1.0, 2.9), "fosa_dark"),
             ell("eye", (0.35, 0.3, 0.35), (6.5, -1.4, 1.5), "eye_gold")]
    for i, (x, y) in enumerate(((3.4, -1.2), (3.0, 1.2), (-3.6, -1.2), (-3.2, 1.2))):
        parts.append(ell(f"leg{i}", (0.85, 0.85, 2.6), (x, y, -3.2), "fosa_dark" if y > 0 else "fosa"))
    tail = [(-5.0 - 1.0 * j, 0.0, 0.2 - 1.6 * math.sin(math.pi * j / 9.0)) for j in range(10)]
    parts += chain("tail", tail, lambda j: 1.0 - 0.03 * j, lambda j: "fosa_dark")
    return parts


def _on_dome(centre, radii, theta, phi, lift=1.02):
    """A point on an ellipsoid's surface, azimuth `theta` and elevation `phi` (radians), lifted a little off it."""
    cx, cy, cz = centre
    a, b, c = radii
    return (cx + lift * a * math.cos(phi) * math.cos(theta), cy + lift * b * math.cos(phi) * math.sin(theta),
            cz + lift * c * math.sin(phi))


def radiated_tortoise():
    """A high, dark dome seen from above and in front, each scute a bold yellow star of radiating lines; the small
    yellow head and stubby legs."""
    centre, radii = (0.0, 0.0, 1.4), (6.0, 5.0, 4.4)
    parts = [ell("shell", radii, centre, "radiated_shell"),
             ell("rim", (6.2, 5.2, 1.0), (0.0, 0.0, -1.4), "radiated_shell"),
             ell("neck", (1.8, 1.0, 1.0), (6.2, -0.4, -0.4), "radiated_skin"),
             ell("head", (1.5, 1.3, 1.1), (7.8, -0.6, 0.0), "radiated_skin"),
             ell("eye", (0.3, 0.3, 0.3), (8.4, -1.6, 0.6), "black")]
    for i, (x, y) in enumerate(((4.0, -3.6), (4.0, 3.6), (-4.0, -3.6), (-4.0, 3.6))):
        parts.append(ell(f"leg{i}", (1.3, 1.2, 1.4), (x, y, -1.8), "radiated_skin"))
    parts.append(ell("tail", (1.0, 0.6, 0.5), (-6.4, 0.0, -1.0), "radiated_skin"))
    scutes = [(-1.2, 1.2), (-0.3, 0.6), (-2.1, 0.6), (-1.2, 0.2), (0.5, 0.2), (-2.9, 0.2), (1.2, 0.9)]
    for s, (theta, phi) in enumerate(scutes):
        parts.append(ell(f"star{s}", (0.7, 0.7, 0.7), _on_dome(centre, radii, theta, phi), "radiated_star"))
        for k in range(6):  # the star's rays, on the surface
            a = 2.0 * math.pi * k / 6.0 + 0.3
            for step in (0.12, 0.24, 0.36):
                p = _on_dome(centre, radii, theta + step * math.cos(a) / max(math.cos(phi), 0.35),
                             phi + step * math.sin(a))
                parts.append(ell(f"ray{s}_{k}_{int(step * 10)}", (0.32, 0.32, 0.32), p, "radiated_star"))
    return parts


def panther_chameleon():
    """On a branch: a high-backed vivid green body with turquoise bars, a white flank stripe, the turquoise casque,
    a turret eye and the tail curled in a tight spiral below the branch."""
    parts = [box("branch", (16.0, 1.2, 1.2), (0.0, 0.0, -3.4), "wood"),
             ell("body", (4.2, 1.6, 3.0), (0.0, 0.0, 1.0), "cham_green"),
             fin("crest", [(-3.6, 3.0), (-1.0, 4.6), (2.4, 4.4), (3.6, 3.0)], 0.0, 1.0, "cham_green"),
             ell("stripe", (3.6, 0.4, 0.5), (0.2, -1.4, 0.2), "cham_stripe"),
             fin("casque", [(3.4, 0.0), (6.8, 0.6), (6.2, 2.8), (4.2, 4.8), (3.2, 3.0)], 0.0, 2.2, "cham_teal"),
             ell("lip", (1.6, 0.6, 0.4), (5.4, -1.0, 0.6), "cham_red"),
             ell("eye", (0.9, 0.6, 0.9), (5.0, -1.2, 2.2), "cham_green"),
             ell("pupil", (0.3, 0.3, 0.3), (5.3, -1.8, 2.3), "black")]
    for i, x in enumerate((-2.4, 0.0, 2.2)):  # turquoise bars down the flank
        parts.append(ell(f"bar{i}", (0.6, 0.5, 2.0), (x, -1.2, 1.4), "cham_teal"))
    parts += limb("leg_front", (2.4, -1.2, -0.8), (3.0, -1.2, -3.0), 0.55, "cham_green")
    parts += limb("leg_back", (-2.6, -1.2, -0.8), (-3.4, -1.2, -3.0), 0.55, "cham_green")
    spiral = []
    for j in range(18):  # back from the rump, down, then round in a tightening coil
        t = j / 17.0
        a = math.radians(90.0 + 560.0 * t)
        r = 3.4 * (1.0 - 0.8 * t)
        spiral.append((-6.4 + r * math.cos(a) + 2.6 * (1.0 - t) ** 3, 0.0, -2.6 + r * math.sin(a)))
    parts += chain("tail", spiral, lambda j: 0.9 - 0.03 * j, lambda j: "cham_teal" if j % 3 == 2 else "cham_green")
    return parts


# ---- JungleWorld ------------------------------------------------------------------------------------------------

def white_cheeked_gibbon():
    """Swinging from one long arm under a branch: black all over, the white cheeks, the other long arm reaching out,
    legs drawn up; no tail."""
    parts = [box("branch", (7.0, 1.0, 1.0), (-2.0, 0.0, 10.0), "wood"),
             ell("body", (1.9, 1.8, 3.2), (0.0, 0.0, 0.4), "ape_black", rot=(0.0, 0.3, 0.0)),
             ell("head", (1.6, 1.5, 1.6), (1.4, 0.0, 4.6), "ape_black"),
             ell("cheek", (1.0, 0.4, 1.2), (2.2, -1.4, 4.4), "white"),
             ell("face", (0.6, 0.3, 0.6), (2.9, -1.3, 4.9), "gibbon_face"),
             ell("crest", (1.0, 1.0, 0.6), (1.0, 0.0, 6.0), "ape_black")]
    parts += limb("arm_up", (-0.4, -0.6, 3.2), (-2.2, -0.6, 9.8), 0.65, "ape_black")
    parts += limb("arm_out", (0.8, 0.6, 3.0), (6.4, 0.6, 4.8), 0.6, "ape_black")
    parts += limb("thigh", (-0.4, -1.0, -2.4), (2.0, -1.0, -3.6), 0.9, "ape_black")
    parts += limb("shin", (2.0, -1.0, -3.6), (0.6, -1.0, -6.0), 0.75, "ape_black")
    parts += limb("leg_far", (-0.8, 1.0, -2.4), (0.8, 1.0, -5.0), 0.8, "ape_black")
    return parts


def ebony_langur():
    """Walking along a branch on slim limbs: glossy black with a blue sheen, a pointed crown, a grey face and the long
    tail hanging far below."""
    parts = [box("branch", (12.0, 1.2, 1.2), (0.0, 0.0, -4.2), "wood"),
             ell("body", (3.6, 1.6, 1.8), (0.0, 0.0, 0.8), "ape_black", rot=(0.0, -0.15, 0.0)),
             ell("sheen", (2.8, 1.2, 0.7), (-0.2, 0.0, 2.2), "langur_sheen"),
             ell("head", (1.4, 1.3, 1.4), (4.4, 0.0, 2.4), "ape_black"),
             fin("crown", [(3.4, 3.2), (4.0, 5.0), (5.0, 3.4)], 0.0, 1.2, "ape_black"),
             ell("face", (0.6, 0.4, 0.7), (5.4, -0.8, 2.2), "gibbon_face")]
    parts += limb("arm_near", (3.0, -1.2, 0.4), (4.2, -1.2, -3.4), 0.5, "ape_black")
    parts += limb("arm_far", (2.6, 1.2, 0.4), (2.4, 1.2, -3.4), 0.45, "ape_black")
    parts += limb("leg_near", (-2.8, -1.2, 0.4), (-2.0, -1.2, -3.4), 0.55, "ape_black")
    parts += limb("leg_far", (-3.2, 1.2, 0.4), (-3.8, 1.2, -3.4), 0.5, "ape_black")
    parts += limb("tail_root", (-3.4, 0.0, 0.6), (-5.0, 0.0, -1.4), 0.55, "ape_black")
    parts += limb("tail", (-5.0, 0.0, -1.4), (-5.4, 0.0, -11.0), 0.55, "ape_black")
    return parts


def malayan_tapir():
    """Side on, mid-stride with its head low: a bulky body on sturdy legs, black at the front and on the legs, the
    broad white saddle over the back and rump, the short trunk drooping from the snout."""
    parts = [ell("saddle", (5.0, 3.2, 3.2), (-2.0, 0.0, 0.8), "tapir_white"),
             ell("front", (3.0, 3.1, 3.2), (2.6, 0.0, 0.6), "ape_black"),
             ell("head", (2.4, 1.7, 1.8), (6.4, 0.0, -1.2), "ape_black", rot=(0.0, 0.5, 0.0)),
             ell("trunk", (1.4, 0.8, 0.8), (8.4, 0.0, -3.0), "ape_black", rot=(0.0, 1.0, 0.0)),
             ell("ear", (0.6, 0.4, 0.9), (5.0, -1.2, 1.4), "ape_black"),
             ell("ear_rim", (0.5, 0.3, 0.3), (5.0, -1.4, 2.2), "tapir_white"),
             ell("eye", (0.3, 0.3, 0.3), (6.8, -1.5, -0.6), "gibbon_face"),
             ell("haunch", (2.0, 2.4, 2.2), (-5.0, -0.8, -0.6), "ape_black")]
    legs = (("fore_near", (3.6, -1.6, -1.6), (4.0, -1.6, -7.6)), ("fore_far", (2.6, 1.6, -1.6), (2.4, 1.6, -7.6)),
            ("hind_near", (-4.8, -1.6, -1.6), (-5.2, -1.6, -7.6)), ("hind_far", (-3.8, 1.6, -1.6), (-3.6, 1.6, -7.6)))
    for name, a, b in legs:  # straight and apart, so the belly shows clear between them
        parts += limb(name, a, b, 0.9, "ape_black")
    return parts


def indian_gharial():
    """Seen from above, basking along a gentle S: a long olive-grey body with dark cross bands, a pale underside at
    the near edge, splayed legs, the tapering tail and the very long, very thin snout ending in its knob."""
    # (x, y, radius) along the spine, tail tip to snout tip; the snout points at the near right corner
    spine = [(-12.0, 7.0, 0.5), (-8.0, 5.6, 1.2), (-4.0, 3.0, 2.2), (0.0, 1.0, 3.0), (3.2, -0.6, 2.3),
             (5.0, -1.5, 1.6), (6.6, -2.3, 0.65), (13.0, -5.6, 0.55)]
    pts = []
    for (x0, y0, r0), (x1, y1, r1) in zip(spine, spine[1:]):
        n = max(2, math.ceil(math.dist((x0, y0), (x1, y1)) / (0.5 * min(r0, r1))))
        pts += [(x0 + (x1 - x0) * j / n, y0 + (y1 - y0) * j / n, r0 + (r1 - r0) * j / n) for j in range(n)]
    pts.append(spine[-1])
    parts = [ell(f"under{j}", (r, r, 0.55 * r), (x, y - 0.2 * r, -0.3 * r), "gharial_pale")
             for j, (x, y, r) in enumerate(pts) if r > 0.6]
    parts += [ell(f"spine{j}", (r, r, 0.6 * r), (x, y, 0.0), "gharial") for j, (x, y, r) in enumerate(pts)]
    for i, (x, y) in enumerate(((-6.0, 4.4), (-2.6, 2.3), (0.8, 0.6))):  # dark bands across the back
        parts.append(ell(f"band{i}", (0.6, 1.6, 0.4), (x, y, 1.3), "gharial_dark"))
    for i, (x, y, px, py) in enumerate(((3.0, -0.5, 1.2, 2.6), (-3.4, 2.7, 1.2, 2.6))):  # splayed legs, both sides
        parts.append(ell(f"leg{i}a", (1.5, 1.2, 0.7), (x + 1.2 * px, y + 1.2 * py, -0.4), "gharial"))
        parts.append(ell(f"leg{i}b", (1.5, 1.2, 0.7), (x - 1.2 * px, y - 1.2 * py, -0.4), "gharial"))
    parts += [ell("eye_a", (0.45, 0.45, 0.4), (4.8, -0.7, 1.0), "eye_gold"),
              ell("eye_b", (0.45, 0.45, 0.4), (5.4, -2.2, 1.0), "eye_gold"),
              ell("ghara", (1.0, 1.0, 0.7), (13.2, -5.7, 0.2), "gharial_dark")]
    return parts


def matschies_tree_kangaroo():
    """Sitting upright on a branch: reddish-brown back and head, the golden belly, face and feet, round ears, and the
    thick golden tail hanging straight down."""
    parts = [box("branch", (9.0, 1.2, 1.2), (0.0, 0.0, -3.6), "wood"),
             ell("body", (2.8, 2.6, 3.8), (0.0, 0.0, 0.8), "tk_red"),
             ell("belly", (1.9, 2.1, 2.9), (1.0, -0.6, 0.4), "tk_gold"),
             ell("head", (1.9, 1.8, 1.8), (0.8, 0.0, 5.4), "tk_red"),
             ell("face", (1.1, 0.9, 1.0), (2.3, -0.6, 5.0), "tk_gold"),
             ell("nose", (0.35, 0.3, 0.3), (3.3, -0.6, 5.2), "black"),
             ell("eye", (0.35, 0.3, 0.35), (1.9, -1.7, 5.8), "black"),
             ell("ear_a", (0.75, 0.4, 0.75), (0.0, -1.0, 7.2), "tk_red"),
             ell("ear_b", (0.75, 0.4, 0.75), (0.6, 1.0, 7.2), "tk_red"),
             ell("foot", (1.8, 0.8, 0.6), (1.8, -1.2, -2.6), "tk_gold"),
             ell("thigh", (1.8, 1.0, 1.4), (0.8, -1.6, -1.6), "tk_red")]
    parts += limb("arm", (1.6, -1.8, 2.4), (2.6, -1.8, -2.6), 0.6, "tk_red")
    parts += limb("tail", (-1.6, 0.0, -2.4), (-1.9, 0.0, -9.0), 1.0, "tk_gold")
    return parts


def rodrigues_fruit_bat():
    """Wings spread wide and arched, face on, the dark membrane stretched between the long finger bones: a dark body,
    the golden-brown mantle and head, the fox-like muzzle and pointed ears, feet trailing below."""
    parts = [ell("body", (1.8, 1.4, 3.2), (0.0, 0.0, 0.0), "bat_dark"),
             ell("mantle", (2.0, 1.5, 1.4), (0.0, -0.1, 2.6), "rodrigues_gold"),
             ell("head", (1.7, 1.5, 1.6), (0.0, -0.4, 5.6), "rodrigues_gold"),
             ell("muzzle", (0.8, 1.4, 0.8), (0.0, -2.0, 5.0), "bat_dark"),
             ell("nose", (0.35, 0.3, 0.3), (0.0, -3.0, 5.0), "black"),
             ell("eye_a", (0.3, 0.3, 0.3), (-0.6, -1.5, 5.8), "black"),
             ell("eye_b", (0.3, 0.3, 0.3), (0.6, -1.5, 5.8), "black")]
    for side, sx in (("a", -1.0), ("b", 1.0)):
        parts.append(fin(f"ear_{side}", [(sx * 0.4, 6.8), (sx * 1.2, 9.0), (sx * 1.7, 6.2)], -0.3, 0.5, "bat_dark"))
        parts.append(ell(f"foot_{side}", (0.35, 0.35, 0.9), (sx * 0.7, 0.0, -3.6), "bat_dark"))
        wing = [(sx * 0.8, 3.0), (sx * 3.6, 4.4), (sx * 6.2, 4.8), (sx * 11.0, 1.2), (sx * 9.6, -0.6),
                (sx * 8.2, 0.2), (sx * 6.8, -2.0), (sx * 5.0, -0.8), (sx * 3.2, -2.8), (sx * 0.8, -2.2)]
        parts.append(fin(f"wing_{side}", wing, 0.4, 0.5, "bat_wing"))
        parts += limb(f"arm_{side}", (sx * 0.8, -0.1, 3.0), (sx * 6.2, -0.1, 4.8), 0.35, "bat_dark")
        for k, tip in enumerate(((11.0, 1.2), (8.2, 0.2), (6.8, -2.0))):
            parts += limb(f"finger{k}_{side}", (sx * 6.2, -0.1, 4.8), (sx * tip[0], -0.1, tip[1]), 0.25, "bat_dark")
    return parts


# ---- Mouse House ------------------------------------------------------------------------------------------------

def naked_mole_rat():
    """A plump pink tube of a body with darker wrinkle folds, tiny legs, a small blind head and the big yellowish buck
    teeth jutting forward and down."""
    tube = line((-4.4, 0.0, 0.0), (2.4, 0.0, 0.2), 7)
    parts = chain("body", tube, lambda j: 2.5, lambda j: "mole_pink")
    for i, x in enumerate((-3.2, -1.2, 0.8)):
        parts.append(ell(f"fold{i}", (0.3, 2.56, 2.56), (x, 0.0, 0.05 + 0.03 * x), "mole_fold"))
    parts += [ell("head", (2.1, 1.9, 1.9), (4.4, 0.0, 0.2), "mole_pink"),
              ell("snout", (1.1, 1.2, 1.1), (6.0, 0.0, -0.3), "mole_pink"),
              ell("eye", (0.25, 0.2, 0.25), (4.8, -1.8, 0.9), "black"),
              ell("mouth", (0.6, 0.9, 0.5), (6.4, -0.3, -1.3), "mole_fold"),
              fin("teeth", [(6.6, 0.0), (8.6, -0.8), (8.6, -3.4), (7.4, -3.2), (6.4, -1.2)], -0.3, 1.6, "mole_teeth"),
              ell("tail", (1.4, 0.5, 0.5), (-7.4, 0.0, -0.8), "mole_fold", rot=(0.0, -0.3, 0.0))]
    for i, (x, y) in enumerate(((2.6, -1.4), (2.2, 1.4), (-3.2, -1.4), (-3.6, 1.4))):
        parts.append(ell(f"leg{i}", (0.8, 0.7, 1.1), (x, y, -2.4), "mole_pink"))
    return parts


def giant_cloud_rat():
    """On all fours on a thick branch: a round, coarse grey-brown body flecked paler, small round ears, a blunt face
    and the long bushy tail drooping off the branch behind."""
    parts = [box("branch", (12.0, 1.6, 1.6), (-0.6, 0.0, -3.8), "wood"),
             ell("body", (3.8, 3.0, 3.2), (0.0, 0.0, 0.6), "cloud"),
             ell("head", (1.9, 1.7, 1.7), (4.0, 0.0, 1.8), "cloud"),
             ell("snout", (1.0, 0.9, 0.9), (5.6, -0.2, 1.4), "cloud_light"),
             ell("nose", (0.35, 0.35, 0.35), (6.5, -0.2, 1.5), "black"),
             ell("eye", (0.35, 0.3, 0.35), (4.8, -1.4, 2.4), "black"),
             ell("ear", (0.7, 0.4, 0.7), (3.2, -1.0, 3.6), "cloud_light")]
    for i, (x, z) in enumerate(((-1.6, 2.8), (0.8, 3.2), (-2.6, 0.8), (0.2, 1.6), (1.8, 0.8))):  # coarse flecks
        parts.append(ell(f"fleck{i}", (0.7, 0.4, 0.5), (x, -2.8, z), "cloud_light"))
    for i, (x, y) in enumerate(((2.6, -1.4), (-2.4, -1.4))):
        parts.append(ell(f"leg{i}", (0.8, 0.7, 1.4), (x, y, -2.4), "cloud"))
    tail = [(-3.6 - 0.75 * j, 0.0, 0.0 - 0.55 * j + 0.012 * j * j) for j in range(12)]
    parts += chain("tail", tail, lambda j: 1.1 + 0.05 * j, lambda j: "cloud_light" if j % 4 == 0 else "cloud")
    return parts


def chinchilla():
    """Sitting up on its haunches: a soft silver-grey ball of fur with a pale belly, the big round pink-lined ears
    and the bushy tail curled up behind its back."""
    parts = [ell("body", (2.8, 2.6, 3.0), (0.0, 0.0, 0.2), "chin_grey"),
             ell("haunch", (2.6, 2.5, 2.0), (-0.6, 0.0, -2.0), "chin_grey"),
             ell("belly", (1.6, 2.0, 2.4), (1.4, -0.6, -0.2), "chin_light"),
             ell("head", (2.0, 1.9, 1.9), (1.8, 0.0, 3.8), "chin_grey"),
             ell("nose", (0.35, 0.3, 0.3), (3.8, -0.4, 3.6), "chin_ear"),
             ell("eye", (0.4, 0.3, 0.4), (2.6, -1.6, 4.2), "black"),
             ell("ear_far", (1.3, 0.4, 1.5), (1.4, 0.8, 6.6), "chin_grey", rot=(0.0, -0.4, 0.0)),
             ell("ear", (1.4, 0.4, 1.6), (0.8, -0.8, 6.4), "chin_grey", rot=(0.0, -0.4, 0.0)),
             ell("ear_lining", (1.0, 0.3, 1.2), (0.8, -1.1, 6.4), "chin_ear", rot=(0.0, -0.4, 0.0)),
             ell("paw", (0.6, 0.5, 0.5), (2.6, -1.0, 1.0), "chin_light"),
             ell("foot", (1.6, 0.8, 0.5), (1.0, -1.0, -3.8), "chin_grey")]
    tail = [(-2.6 - 2.4 * math.sin(math.radians(20.0 * j)), 0.6, -2.6 + 1.0 * j) for j in range(8)]
    parts += chain("tail", tail, lambda j: 1.1 + 0.05 * j, lambda j: "chin_grey" if j % 2 else "chin_light")
    return parts


def giant_elephant_shrew():
    """Up on long legs with its back arched: grey-brown with a darker stripe, the big ears and ringed eye, and the long
    flexible snout bending down; a thin tail behind."""
    parts = [ell("body", (4.2, 2.2, 2.8), (0.0, 0.0, 1.0), "shrew", rot=(0.0, 0.1, 0.0)),
             ell("stripe", (3.6, 1.1, 0.8), (-0.4, 0.0, 3.2), "shrew_dark"),
             ell("head", (1.8, 1.5, 1.7), (4.6, 0.0, 2.2), "shrew"),
             ell("eye_ring", (0.7, 0.3, 0.7), (5.0, -1.4, 2.7), "white"),
             ell("eye", (0.4, 0.3, 0.4), (5.1, -1.6, 2.7), "black"),
             ell("ear", (0.9, 0.3, 1.5), (3.6, -0.6, 4.8), "shrew_dark", rot=(0.0, -0.3, 0.0))]
    snout = [(6.0 + 0.8 * j, 0.0, 2.0 - 0.09 * j * j) for j in range(6)]
    parts += chain("snout", snout, lambda j: 0.7 - 0.05 * j, lambda j: "shrew_dark" if j == 5 else "shrew")
    parts += limb("hind_near", (-2.4, -1.1, -0.6), (-1.8, -1.1, -5.2), 0.7, "shrew_dark")
    parts += limb("hind_far", (-2.8, 1.1, -0.6), (-3.4, 1.1, -5.2), 0.6, "shrew_dark")
    parts += limb("fore_near", (2.6, -1.1, -0.2), (3.2, -1.1, -5.2), 0.6, "shrew_dark")
    parts += limb("fore_far", (2.2, 1.1, -0.2), (2.0, 1.1, -5.2), 0.55, "shrew_dark")
    parts += limb("tail", (-4.0, 0.0, 0.4), (-7.6, 0.0, -2.6), 0.5, "shrew_dark")
    return parts


# ---- World of Darkness ------------------------------------------------------------------------------------------

def aye_aye():
    """Sitting face on on a branch: dark shaggy body, the pale grizzled face with big orange eyes, the huge black ears
    spread wide either side, one hand held out with its long, thin, bony middle finger (exaggerated so it reads), the
    bushy dark tail hanging behind."""
    parts = [box("branch", (12.0, 1.2, 1.2), (0.0, 0.8, -4.6), "wood"),
             ell("body", (2.6, 2.0, 3.0), (0.0, 0.0, -1.2), "ayeaye"),
             ell("grizzle", (2.0, 0.6, 2.0), (0.0, -1.7, -0.8), "ayeaye_grizzle"),
             ell("head", (2.0, 1.7, 1.8), (0.0, -0.4, 2.8), "ayeaye_grizzle"),
             ell("snout", (0.8, 0.8, 0.7), (0.0, -2.0, 2.0), "ayeaye_grizzle"),
             ell("nose", (0.35, 0.3, 0.3), (0.0, -2.7, 2.2), "ayeaye")]
    for side, sx in (("a", -1.0), ("b", 1.0)):
        parts += [ell(f"ear_{side}", (2.0, 0.4, 2.5), (sx * 3.0, 0.2, 4.6), "ayeaye", rot=(0.0, sx * 0.5, 0.0)),
                  ell(f"eye_{side}", (0.7, 0.3, 0.7), (sx * 0.9, -1.8, 3.2), "ayeaye_eye"),
                  ell(f"pupil_{side}", (0.3, 0.2, 0.3), (sx * 0.9, -2.1, 3.2), "black"),
                  ell(f"foot_{side}", (0.9, 0.8, 0.6), (sx * 1.4, -0.6, -4.0), "ayeaye")]
    parts += limb("arm", (2.0, -1.2, -0.4), (4.4, -1.6, -1.0), 0.6, "ayeaye")
    parts.append(ell("hand", (0.7, 0.5, 0.6), (4.8, -1.6, -1.0), "ayeaye"))
    parts += limb("finger", (5.2, -1.8, -0.8), (9.6, -1.8, 0.6), 0.32, "ayeaye_finger")
    parts += limb("finger_tip", (9.6, -1.8, 0.6), (10.2, -1.8, 0.0), 0.3, "ayeaye_finger")
    tail = [(-2.6 - 0.8 * math.sin(math.radians(15.0 * j)), 1.2, -3.0 - 0.9 * j) for j in range(9)]
    parts += chain("tail", tail, lambda j: 1.3 + 0.06 * j, lambda j: "ayeaye")
    return parts


def slow_loris():
    """Clinging to a slanting branch, its round face turned to the viewer: tan-grey fur, the huge round eyes ringed
    dark with a pale stripe between them, small dark ears, hands and feet gripping the branch; no tail."""
    parts = limb("branch", (-5.0, 1.2, -5.0), (5.0, 1.2, 5.0), 0.8, "wood")
    parts += [ell("body", (2.0, 1.6, 3.0), (-1.0, -0.4, -1.0), "loris", rot=(0.0, 0.78, 0.0)),
              ell("stripe", (0.7, 0.6, 3.0), (-1.2, 0.4, -0.4), "loris_dark", rot=(0.0, 0.78, 0.0)),
              ell("head", (2.8, 2.0, 2.5), (1.4, -1.2, 2.8), "loris"),
              ell("face", (2.4, 0.6, 2.0), (1.4, -2.8, 2.7), "loris_face"),
              ell("ear_a", (0.6, 0.3, 0.6), (-0.6, -1.0, 5.0), "loris_dark"),
              ell("ear_b", (0.6, 0.3, 0.6), (3.4, -1.0, 5.0), "loris_dark"),
              ell("blaze", (0.35, 0.2, 1.6), (1.4, -3.6, 3.0), "white"),
              ell("nose", (0.4, 0.2, 0.3), (1.4, -3.6, 1.3), "loris_dark")]
    for side, x in (("a", 0.3), ("b", 2.5)):  # the big eyes: dark ring, gold eye
        parts += [ell(f"ring_{side}", (1.2, 0.3, 1.3), (x, -3.4, 2.9), "loris_dark"),
                  ell(f"eye_{side}", (0.6, 0.2, 0.6), (x, -3.7, 3.0), "eye_gold")]
    parts += limb("arm_near", (2.4, -1.6, 0.8), (4.2, 0.2, 3.8), 0.6, "loris")
    parts += limb("arm_far", (0.2, -0.6, 1.2), (2.4, 0.4, 2.2), 0.55, "loris")
    parts += limb("leg_near", (-1.8, -1.6, -2.6), (-1.6, 0.2, -1.8), 0.7, "loris")
    parts += limb("leg_far", (-2.6, -1.0, -2.0), (-4.2, 0.2, -4.0), 0.65, "loris")
    return parts


def common_vampire_bat():
    """Standing on all fours on the ground, side on: dark brown, the folded wings making sharp elbows above its back,
    small pointed ears and a pinkish snub face."""
    parts = [ell("body", (2.6, 1.6, 1.8), (0.0, 0.0, 0.6), "vamp", rot=(0.0, -0.2, 0.0)),
             ell("head", (1.4, 1.3, 1.3), (3.2, 0.0, 1.8), "vamp"),
             ell("face", (0.7, 0.6, 0.6), (4.4, -0.4, 1.6), "vamp_face"),
             ell("eye", (0.3, 0.3, 0.3), (3.8, -1.1, 2.3), "black"),
             fin("ear", [(2.6, 2.6), (2.8, 4.6), (3.6, 2.8)], -0.6, 0.5, "vamp"),
             fin("ear_far", [(3.2, 2.6), (3.8, 4.4), (4.2, 2.6)], 0.6, 0.5, "vamp"),
             fin("membrane", [(-1.6, 0.8), (0.6, 5.0), (2.6, -2.0), (0.0, -0.2)], -1.4, 0.4, "bat_wing")]
    parts += limb("forearm", (3.2, -1.6, -3.0), (0.6, -1.6, 5.4), 0.4, "vamp")
    parts += limb("upper_arm", (0.6, -1.6, 5.4), (1.8, -1.4, 1.4), 0.4, "vamp")
    parts += limb("forearm_far", (3.8, 1.6, -3.0), (1.6, 1.6, 5.0), 0.35, "vamp")
    parts += limb("leg", (-2.0, -1.2, -0.2), (-3.6, -1.2, -3.0), 0.45, "vamp")
    parts += [ell("thumb", (0.6, 0.4, 0.3), (3.6, -1.6, -3.2), "vamp_face"),
              ell("foot", (0.7, 0.4, 0.3), (-3.8, -1.2, -3.2), "vamp")]
    return parts


def egyptian_fruit_bat():
    """In flight, wings raised in a wide V: a tan-brown body, darker wing membranes, the long dog-like face and
    rounded ears."""
    parts = [ell("body", (1.6, 1.4, 3.0), (0.0, 0.0, 0.0), "egbat"),
             ell("head", (1.3, 1.3, 1.3), (0.0, -0.6, 3.6), "egbat"),
             ell("muzzle", (0.7, 1.4, 0.7), (0.0, -2.0, 3.2), "egbat"),
             ell("nose", (0.35, 0.3, 0.3), (0.0, -3.4, 3.3), "black"),
             ell("eye_a", (0.3, 0.3, 0.3), (-0.6, -1.6, 3.9), "black"),
             ell("eye_b", (0.3, 0.3, 0.3), (0.6, -1.6, 3.9), "black"),
             ell("ear_a", (0.4, 0.3, 0.9), (-0.8, -0.4, 5.0), "egbat_wing", rot=(0.0, -0.3, 0.0)),
             ell("ear_b", (0.4, 0.3, 0.9), (0.8, -0.4, 5.0), "egbat_wing", rot=(0.0, 0.3, 0.0)),
             ell("foot_a", (0.3, 0.3, 0.7), (-0.6, 0.0, -3.4), "egbat_wing"),
             ell("foot_b", (0.3, 0.3, 0.7), (0.6, 0.0, -3.4), "egbat_wing")]
    for side, sx in (("a", -1.0), ("b", 1.0)):
        wing = [(sx * 0.8, 2.0), (sx * 4.6, 4.8), (sx * 8.4, 8.4), (sx * 11.0, 6.4), (sx * 9.4, 3.0),
                (sx * 8.2, 3.6), (sx * 7.0, 0.6), (sx * 5.4, 1.6), (sx * 3.4, -1.4), (sx * 0.8, -1.6)]
        parts.append(fin(f"wing_{side}", wing, 0.2, 0.5, "egbat_wing"))
        parts += limb(f"arm_{side}", (sx * 0.8, -0.1, 2.0), (sx * 8.4, -0.1, 8.4), 0.3, "egbat")
    return parts


def sand_cat():
    """Standing, three quarters on: a small fluffy sandy-beige cat with a broad head, the wide-set ears tipped dark,
    a pale chin and the short dark-ringed tail."""
    parts = [ell("body", (3.2, 2.2, 2.2), (0.0, 0.0, 0.0), "sandcat"),
             ell("belly", (2.6, 1.8, 1.0), (0.4, -0.4, -1.2), "sandcat_pale"),
             ell("head", (1.9, 2.1, 1.7), (3.8, 0.0, 1.8), "sandcat"),
             ell("ruff", (1.0, 1.9, 1.2), (3.6, 0.0, 0.6), "sandcat_pale"),
             ell("muzzle", (0.8, 0.9, 0.7), (5.4, 0.0, 1.4), "sandcat_pale"),
             ell("nose", (0.25, 0.3, 0.25), (6.1, 0.0, 1.6), "sandcat_dark"),
             ell("eye_a", (0.35, 0.3, 0.35), (5.0, -0.9, 2.3), "eye_gold"),
             ell("eye_b", (0.35, 0.3, 0.35), (5.0, 0.9, 2.3), "eye_gold")]
    for side, sy in (("a", -1.0), ("b", 1.0)):  # wide-set ears, splayed out to the sides, tipped dark
        parts.append(ell(f"ear_{side}", (0.9, 1.0, 1.5), (3.4, sy * 2.2, 3.6), "sandcat", rot=(sy * 0.6, 0.0, 0.0)))
        parts.append(ell(f"tip_{side}", (0.45, 0.5, 0.55), (3.4, sy * 3.0, 4.8), "sandcat_dark"))
    for i, (x, y) in enumerate(((2.2, -1.2), (2.0, 1.2), (-2.2, -1.2), (-2.4, 1.2))):
        parts.append(ell(f"leg{i}", (0.7, 0.7, 1.6), (x, y, -2.4), "sandcat"))
    tail = [(-3.2 - 0.9 * j, 0.0, -0.2 - 0.25 * j) for j in range(6)]
    parts += chain("tail", tail, lambda j: 0.75, lambda j: "sandcat_dark" if j in (2, 4, 5) else "sandcat")
    return parts


def two_toed_sloth():
    """Hanging upside down beneath a branch by all four long limbs: shaggy brown-grey fur hanging below, the pale face
    with its dark mask turned to the viewer, hooked claws over the branch."""
    parts = [box("branch", (16.0, 1.2, 1.2), (0.0, 0.0, 4.6), "wood"),
             ell("body", (4.4, 2.6, 2.4), (0.0, 0.0, -1.4), "sloth"),
             ell("head", (1.7, 1.6, 1.6), (4.8, -0.4, -0.8), "sloth_light"),
             ell("mask", (1.0, 0.4, 0.5), (5.4, -1.7, -0.6), "sloth_mask"),
             ell("snout", (0.6, 0.5, 0.5), (6.2, -1.3, -1.2), "sloth_mask")]
    for i, x in enumerate((-3.4, -1.8, -0.2, 1.4, 3.0)):  # the shaggy coat hanging down from the belly
        parts.append(ell(f"shag{i}", (0.8, 2.0, 1.2), (x, 0.0, -3.6 - 0.3 * (i % 2)),
                         "sloth_light" if i % 2 else "sloth"))
    for name, a, b in (("arm_near", (2.8, -1.6, -0.6), (4.2, -1.6, 4.4)), ("arm_far", (2.6, 1.6, -0.6),
                                                                            (3.4, 1.6, 4.4)),
                       ("leg_near", (-2.8, -1.6, -0.6), (-4.4, -1.6, 4.4)), ("leg_far", (-2.6, 1.6, -0.6),
                                                                              (-3.6, 1.6, 4.4))):
        parts += limb(name, a, b, 0.8, "sloth")
        parts.append(ell(f"claw_{name}", (0.6, 0.4, 0.4), (b[0] + 0.6, b[1], b[2] + 1.0), "sloth_mask"))
    return parts


BUILDERS = {
    "red_ruffed_lemur": red_ruffed_lemur, "coquerels_sifaka": coquerels_sifaka, "fosa": fosa,
    "radiated_tortoise": radiated_tortoise, "panther_chameleon": panther_chameleon,
    "white_cheeked_gibbon": white_cheeked_gibbon, "ebony_langur": ebony_langur, "malayan_tapir": malayan_tapir,
    "indian_gharial": indian_gharial, "matschies_tree_kangaroo": matschies_tree_kangaroo,
    "rodrigues_fruit_bat": rodrigues_fruit_bat, "naked_mole_rat": naked_mole_rat, "giant_cloud_rat": giant_cloud_rat,
    "chinchilla": chinchilla, "giant_elephant_shrew": giant_elephant_shrew, "aye_aye": aye_aye,
    "slow_loris": slow_loris, "common_vampire_bat": common_vampire_bat, "egyptian_fruit_bat": egyptian_fruit_bat,
    "sand_cat": sand_cat, "two_toed_sloth": two_toed_sloth,
}
