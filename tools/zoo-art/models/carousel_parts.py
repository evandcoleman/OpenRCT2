"""The zoo carousel (M22a, D-3210) as plain data. Pure Python, no bpy: `carousel.py` builds it in Blender and the guards
(carousel_guards.py) measure the packaged sprites against the same numbers, so the art and its truth cannot drift.

Game units (1 tile = 32, 1 z unit = 1 px), origin at the centre of the ride's 3x3 footprint on the ground (the track's
height). The engine paints the structure with its anchor at the centre tile's top corner, 7 units up
(MerryGoRound.cpp: height + 7, offset to the centre tile), so the sprite spec's anchorWorld is (-16, -16, 7).

Eight mount positions 45 degrees apart, two mounts each on brass poles (outer and inner ring). The mounts are the
zoo's own animals as carved figures: zebra and capybara on the even positions, flamingo and tortoise on the odd ones,
so the structure repeats every 90 degrees as the engine's 32 rotation frames require. Every mount carries its saddle
at the same height, so one rider image per mount step fits all four species. A mount bobs as it turns: 4 bobs a
revolution, the same function of the step for the structure and the riders.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import zoo_common as zc  # noqa: E402

DECK_RADIUS = 42.0        # the fixed timber deck, ground to DECK_TOP
DECK_TOP = 4.0
PLATFORM_RADIUS = 40.0    # the turning floor
PLATFORM_TOP = 7.0
COLUMN_RADIUS = 7.0
CANOPY_RIM_Z = 52.0
VALANCE_DEPTH = 3.0
CANOPY_RADIUS = 42.0
CANOPY_APEX_Z = 66.0
FINIAL_TOP = 70.0
RINGS = {"outer": 32.0, "inner": 20.0}
# The inner ring stands half a position (8 steps, 22.5 degrees) ahead of the outer, so from the front the inner rider
# is not hidden behind the outer one; both still ride on the rider frame's mount step.
RING_STEP_OFFSET = {"outer": 0, "inner": 8}
FIGURE_SCALE = 1.25       # mounts and riders, about the saddle top
SEAT_Z = 21.0             # the saddle top, every mount
BOB_UNITS = 2.0
BOB_PERIOD_STEPS = 32     # a quarter revolution
POLE_RADIUS = 0.7
POLE_AHEAD = 1.8          # the pole stands this far ahead of the saddle, where the rider holds it
CANOPY_SEGMENTS = 16
MOUNTS = {("even", "outer"): "zebra", ("even", "inner"): "capybara",
          ("odd", "outer"): "flamingo", ("odd", "inner"): "tortoise"}
RIDER_REMAP = {"outer": "primary", "inner": "secondary"}  # peep i*2 and i*2+1 (MerryGoRound.cpp PaintRiders)

# Linear RGB (Blender material colours).
COLOURS = {
    "deck": (0.20, 0.11, 0.05),
    "boards": (0.42, 0.26, 0.11),
    "cream": (0.80, 0.72, 0.52),
    "green": (0.05, 0.22, 0.06),
    "red": (0.45, 0.04, 0.02),
    "brass": (0.62, 0.42, 0.08),
    "zebra_white": (0.86, 0.84, 0.78),
    "zebra_black": (0.03, 0.03, 0.03),
    "capybara": (0.36, 0.20, 0.08),
    "capybara_dark": (0.18, 0.09, 0.04),
    "flamingo": (0.95, 0.36, 0.40),
    "flamingo_dark": (0.03, 0.03, 0.03),
    "tortoise_shell": (0.22, 0.20, 0.07),
    "tortoise_skin": (0.38, 0.34, 0.26),
    "saddle": (0.04, 0.10, 0.45),  # royal blue: no other part of the structure uses its ramp
    "skin": (0.75, 0.48, 0.32),
    "hair": (0.10, 0.06, 0.03),
    "trousers": (0.08, 0.10, 0.20),
    "shirt": (0.60, 0.60, 0.60),  # a remap channel: its shade only sets the luminance the remap keeps
}


def bob(step):
    """The mount's lift (units) at mount step `step`."""
    return BOB_UNITS * math.sin(2.0 * math.pi * step / BOB_PERIOD_STEPS)


def ring_step(step, ring):
    """The step the `ring` mount of the pair at mount step `step` actually stands at."""
    return step + RING_STEP_OFFSET[ring]


def seat(step, ring):
    """World point (x, y, z) of the saddle top of the `ring` mount of the pair at mount step `step`."""
    at = ring_step(step, ring)
    theta = math.radians(zc.carousel_step_angle(at))
    r = RINGS[ring]
    return (r * math.cos(theta), r * math.sin(theta), SEAT_Z + bob(at))


def heading_deg(step):
    """The direction a mount at `step` faces (degrees, atan2): along its travel, counter-clockwise from above."""
    return zc.carousel_step_angle(step) + 90.0


def parity(position):
    return "even" if position % 2 == 0 else "odd"


# ---- parts in the mount's own frame: origin at the saddle top, +x forward along travel, +y left, z up ----------------
# Each part: (kind, name, colour, size or radii, centre). kind: "box" or "ellipsoid". Every body stays under z 0, so the
# saddle's top is the mount's highest point at the seat and the guards can find it.

def _zebra():
    parts = [("ellipsoid", "body", "zebra_white", (6.0, 2.3, 2.7), (0.0, 0.0, -2.9)),
             ("ellipsoid", "neck", "zebra_white", (1.8, 1.4, 3.0), (4.6, 0.0, 0.8)),
             ("ellipsoid", "head", "zebra_white", (2.6, 1.3, 1.4), (6.8, 0.0, 3.4)),
             ("box", "mane", "zebra_black", (2.4, 0.8, 1.2), (4.0, 0.0, 2.6)),
             ("box", "muzzle", "zebra_black", (1.0, 1.2, 1.2), (8.9, 0.0, 3.0)),
             ("box", "tail", "zebra_black", (1.6, 0.6, 0.6), (-6.4, 0.0, -1.2))]
    parts += [("ellipsoid", f"stripe{i}", "zebra_black", (0.55, 2.4, 2.75), (x, 0.0, -2.9))
              for i, x in enumerate((-3.4, -1.0, 1.4, 3.6))]
    parts += [("box", f"leg{i}", "zebra_white", (0.9, 0.9, 5.5), (x, y, -6.0))
              for i, (x, y) in enumerate(((-4.0, 1.2), (-4.0, -1.2)))]
    parts += [("box", f"foreleg{i}", "zebra_white", (3.6, 0.9, 0.9), (5.4, y, -4.6))  # prancing, tucked forward
              for i, y in enumerate((1.2, -1.2))]
    return parts


def _capybara():
    return [("ellipsoid", "body", "capybara", (5.6, 3.0, 3.1), (0.0, 0.0, -3.2)),
            ("ellipsoid", "head", "capybara", (2.6, 1.8, 2.0), (5.6, 0.0, -0.8)),
            ("box", "nose", "capybara_dark", (1.0, 2.0, 1.6), (7.9, 0.0, -1.0)),
            ("box", "ear0", "capybara_dark", (0.6, 0.6, 0.8), (4.8, 1.2, 1.2)),
            ("box", "ear1", "capybara_dark", (0.6, 0.6, 0.8), (4.8, -1.2, 1.2))] + [
        ("box", f"leg{i}", "capybara_dark", (1.2, 1.2, 3.4), (x, y, -6.4))
        for i, (x, y) in enumerate(((-3.2, 1.6), (-3.2, -1.6), (3.0, 1.6), (3.0, -1.6)))]


def _flamingo():
    return [("ellipsoid", "body", "flamingo", (4.6, 2.5, 2.4), (0.0, 0.0, -2.5)),
            ("ellipsoid", "tail", "flamingo_dark", (1.4, 1.6, 0.9), (-4.4, 0.0, -1.4)),
            ("box", "neck0", "flamingo", (1.1, 1.1, 4.0), (4.0, 0.0, 0.6)),
            ("box", "neck1", "flamingo", (1.1, 1.1, 3.6), (3.2, 0.0, 4.2)),
            ("ellipsoid", "head", "flamingo", (1.5, 1.0, 1.1), (4.4, 0.0, 6.6)),
            ("box", "beak", "flamingo_dark", (1.6, 0.8, 0.8), (6.2, 0.0, 6.0)),
            ("box", "leg0", "flamingo", (0.6, 0.6, 7.0), (0.0, 1.0, -7.2)),
            ("box", "leg1", "flamingo", (3.0, 0.6, 0.6), (1.4, -1.0, -4.6))]


def _tortoise():
    return [("ellipsoid", "shell", "tortoise_shell", (5.8, 4.4, 3.6), (0.0, 0.0, -3.7)),
            ("ellipsoid", "rim", "tortoise_skin", (6.0, 4.6, 0.8), (0.0, 0.0, -6.0)),
            ("ellipsoid", "head", "tortoise_skin", (1.8, 1.4, 1.4), (6.6, 0.0, -4.8))] + [
        ("box", f"leg{i}", "tortoise_skin", (1.6, 1.6, 3.0), (x, y, -7.2))
        for i, (x, y) in enumerate(((-3.4, 2.8), (-3.4, -2.8), (3.4, 2.8), (3.4, -2.8)))]


SPECIES_PARTS = {"zebra": _zebra, "capybara": _capybara, "flamingo": _flamingo, "tortoise": _tortoise}
SADDLE = ("box", "saddle", "saddle", (3.2, 3.4, 0.8), (0.0, 0.0, -0.4))


def mount_parts(species):
    return SPECIES_PARTS[species]() + [SADDLE]


def rider_parts():
    """A seated guest astride the saddle, holding the pole just ahead of it (x = POLE_AHEAD)."""
    return [("box", "torso", "shirt", (2.4, 3.0, 4.6), (-0.6, 0.0, 3.6)),
            ("ellipsoid", "head", "skin", (1.7, 1.7, 1.8), (-0.4, 0.0, 7.7)),
            ("ellipsoid", "hair", "hair", (1.8, 1.8, 0.9), (-0.6, 0.0, 8.8)),
            ("box", "thigh0", "trousers", (3.0, 1.2, 1.2), (0.4, 1.9, 0.6)),
            ("box", "thigh1", "trousers", (3.0, 1.2, 1.2), (0.4, -1.9, 0.6)),
            ("box", "shin0", "trousers", (1.1, 1.1, 3.4), (1.6, 2.2, -1.4)),
            ("box", "shin1", "trousers", (1.1, 1.1, 3.4), (1.6, -2.2, -1.4)),
            ("box", "arm0", "skin", (2.0, 0.8, 0.8), (0.4, 1.4, 4.8)),
            ("box", "arm1", "skin", (2.0, 0.8, 0.8), (0.4, -1.4, 4.8))]
