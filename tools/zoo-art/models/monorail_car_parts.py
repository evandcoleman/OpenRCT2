"""The zoo monorail's cars (M22b, D-3206, D-3209) as plain data. Pure Python, no bpy: `monorail_car.py` builds them in
Blender and the guards (vehicle_guards.py) rasterise the same parts, so the art and its truth cannot drift.

A "giraffe line" train: tan coachwork with brown giraffe patches, a dark teal window band, a green canvas roof and
green underframe, riding on two slate-blue skid bogies that sit on top of the beam. Original design, fixed colours
(D-3208).

Car frame, game units (1 tile = 32, one z unit as long as one xy unit, as vehicle_kind.Pose has it): +x is the car's
front (the cab's nose), +y its left, +z up. The origin is the car's reference point, the engine path point the sprite
is anchored at; the bogies' running faces lie on z = -RAIL_TOP_BELOW_PATH, the beam top (D-3225). The engine spaces
mono1's cars 313776 / 8716 = 36 units apart (VehicleGeometry.cpp kSubpositionTranslationDistances), so a car is 33
units long and the cars clear each other by 3.

Every part is a convex solid given by its vertices: Blender builds each as the convex hull of its points, and the guard
rasterises the projected hull, so the two describe the same solid.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import zoo_common as zc  # noqa: E402

RAIL_Z = -float(zc.RAIL_TOP_BELOW_PATH)   # the bogies' running faces
BOGIE_X = 10.0             # bogie centres, fore and aft of the reference point
BOGIE_HALF_LENGTH = 4.0
BOGIE_HALF_WIDTH = 3.0     # the beam is 8 wide; the skids sit inside its top
BOGIE_HEIGHT = 4.0
FLOOR_Z = RAIL_Z + BOGIE_HEIGHT
SILL_Z = FLOOR_Z + 2.5     # the underframe's top, the coachwork's bottom
BODY_HALF_WIDTH = 7.0
BODY_HALF_LENGTH = 16.0
WAIST_Z = SILL_Z + 4.5     # the window band's bottom
WINDOW_TOP_Z = WAIST_Z + 4.5
EAVE_Z = SILL_Z + 10.5     # the coachwork's top, the roof's bottom
ROOF_TOP_Z = EAVE_Z + 2.5
ROOF_TOP_HALF_WIDTH = 5.0
EAVE_LIP = 1.0
PROUD = 0.3                # windows and patches stand this far off the coachwork
NOSE_X = 16.5              # the cab's nose tip
NOSE_ROOT_X = 11.0         # where the cab's nose starts to slope
NOSE_TOP_Z = SILL_Z + 4.5
NOSE_HALF_WIDTH = 5.0

# Linear RGB (Blender material colours) and the palette ramp each quantises to (zoo_palette ramps).
COLOURS = {
    "coach": (0.70, 0.50, 0.22),     # ramp 2, tan
    "patch": (0.20, 0.085, 0.025),   # ramp 2 dark / 17, giraffe brown
    "roof": (0.05, 0.20, 0.07),      # ramp 11, green canvas
    "frame": (0.035, 0.12, 0.045),   # ramp 11 dark, underframe
    "glass": (0.015, 0.10, 0.11),    # ramp 15, dark teal
    "lamp": (0.90, 0.82, 0.55),      # ramp 2 light
    "bogie": (0.05, 0.06, 0.32),     # ramp 9, slate blue; the contact guard reads it, so no other part may come
}                                    # near it (a grey ramp catches the tan nose's lit faces) and even the bogie's
                                     # shadow side (about 3% of the colour) must stay nearer ramp 9 than ramp 17
RAMP_ALLOWLIST = (2, 9, 11, 15, 17)
BOGIE_RAMP = 9


def cuboid(x0, x1, y0, y1, z0, z1):
    return tuple((x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1))


def mirrored(name, colour, verts):
    """A part on the car's left side and its mirror on the right."""
    return [(f"{name}_l", colour, verts), (f"{name}_r", colour, tuple((x, -y, z) for x, y, z in verts))]


def bogies():
    return [(f"bogie_{tag}", "bogie", cuboid(cx - BOGIE_HALF_LENGTH, cx + BOGIE_HALF_LENGTH, -BOGIE_HALF_WIDTH,
                                             BOGIE_HALF_WIDTH, RAIL_Z, FLOOR_Z))
            for tag, cx in (("aft", -BOGIE_X), ("fore", BOGIE_X))]


def underframe(x0, x1):
    return [("underframe", "frame", cuboid(x0, x1, -BODY_HALF_WIDTH + 1.0, BODY_HALF_WIDTH - 1.0, FLOOR_Z, SILL_Z))]


def roof(x0, x1):
    w, t = BODY_HALF_WIDTH + PROUD, ROOF_TOP_HALF_WIDTH
    # a 1-unit lip at the eave, so the roof's outer edge is a face and not a knife edge (a knife-edge corner can
    # project between pixel centres and draw nothing)
    profile = ((-w, EAVE_Z), (w, EAVE_Z), (-w, EAVE_Z + EAVE_LIP), (w, EAVE_Z + EAVE_LIP), (-t, ROOF_TOP_Z),
               (t, ROOF_TOP_Z))
    return [("roof", "roof", tuple((x, y, z) for x in (x0, x1) for y, z in profile))]


def windows(x_starts, length):
    y = BODY_HALF_WIDTH + PROUD
    out = []
    for i, x0 in enumerate(x_starts):
        out += mirrored(f"window_{i}", "glass", cuboid(x0, x0 + length, BODY_HALF_WIDTH - 0.5, y, WAIST_Z, WINDOW_TOP_Z))
    return out


# Giraffe patches on the coachwork below the windows: (x0, x1, z0, z1), irregular on purpose; the right side shows
# the same patches mirrored front to back, so the pattern does not repeat when the car turns about.
PATCHES = ((-14.5, -11.0, 0.8, 3.6), (-9.5, -6.5, 0.4, 2.8), (-5.0, -1.0, 1.2, 4.0), (0.5, 3.0, 0.3, 2.5),
           (4.5, 8.0, 1.0, 3.8), (9.5, 12.5, 0.5, 3.0))


def patches(x_limit):
    y0, y1 = BODY_HALF_WIDTH - 0.5, BODY_HALF_WIDTH + PROUD
    out = []
    for i, (x0, x1, z0, z1) in enumerate(PATCHES):
        if x1 > x_limit:
            continue
        out.append((f"patch_{i}_l", "patch", cuboid(x0, x1, y0, y1, SILL_Z + z0, SILL_Z + z1)))
        out.append((f"patch_{i}_r", "patch", cuboid(-x1, -x0, -y1, -y0, SILL_Z + z0, SILL_Z + z1)))
    return out


MIDDLE_WINDOWS = tuple(-13.25 + 5.5 * i for i in range(5))  # symmetric fore and aft


def middle_car():
    """The passenger car: symmetric fore and aft, so it reads the same turned half a revolution."""
    half = BODY_HALF_LENGTH
    end = [("end_fore", "frame", cuboid(half, half + 0.5, -3.0, 3.0, SILL_Z + 1.0, EAVE_Z - 1.0)),
           ("end_aft", "frame", cuboid(-half - 0.5, -half, -3.0, 3.0, SILL_Z + 1.0, EAVE_Z - 1.0))]
    return (bogies() + underframe(-half + 1.0, half - 1.0)
            + [("coach", "coach", cuboid(-half, half, -BODY_HALF_WIDTH, BODY_HALF_WIDTH, SILL_Z, EAVE_Z))]
            + end + roof(-half - PROUD, half + PROUD) + windows(MIDDLE_WINDOWS, 4.5) + patches(half))


def nose_profile():
    """(x, z) of the cab nose's upper edge: the roof line at NOSE_ROOT_X sloping down to the tip."""
    return (NOSE_ROOT_X, EAVE_Z), (NOSE_X, NOSE_TOP_Z)


def front_cab():
    """The driving cab: the passenger body with a sloped nose toward +x, a windscreen on the slope and a lamp."""
    half = BODY_HALF_LENGTH
    (rx, rz), (tx, tz) = nose_profile()
    nose = tuple([(rx, y, z) for y in (-BODY_HALF_WIDTH, BODY_HALF_WIDTH) for z in (SILL_Z, rz)]
                 + [(tx, y, z) for y in (-NOSE_HALF_WIDTH, NOSE_HALF_WIDTH) for z in (SILL_Z, tz)])
    # the windscreen: a thin slab on the nose's slope, PROUD off it, between 20% and 80% of the way down
    dx, dz = tx - rx, tz - rz
    length = (dx * dx + dz * dz) ** 0.5
    nx, nz = -dz / length * PROUD, dx / length * PROUD    # outward normal: the slope falls forward, so up and forward
    screen = []
    for t in (0.2, 0.8):
        x, z = rx + dx * t, rz + dz * t
        hw = BODY_HALF_WIDTH + (NOSE_HALF_WIDTH - BODY_HALF_WIDTH) * t - 1.0
        for y in (-hw, hw):
            screen += [(x, y, z), (x + nx, y, z + nz)]
    lamp = cuboid(tx, tx + 0.5, -1.2, 1.2, SILL_Z + 1.0, SILL_Z + 2.5)
    return (bogies() + underframe(-half + 1.0, tx - 1.5)
            + [("coach", "coach", cuboid(-half, rx, -BODY_HALF_WIDTH, BODY_HALF_WIDTH, SILL_Z, EAVE_Z)),
               ("nose", "coach", nose), ("windscreen", "glass", tuple(screen)), ("lamp", "lamp", lamp),
               ("end_aft", "frame", cuboid(-half - 0.5, -half, -3.0, 3.0, SILL_Z + 1.0, EAVE_Z - 1.0))]
            + roof(-half - PROUD, rx + PROUD) + windows((-14.0, -8.5, -3.0, 2.5), 4.5) + patches(rx))


CARS = {"front": front_cab, "middle": middle_car}


def car_parts(car):
    """[(name, colour, vertices)] of the car `car` ("front" or "middle")."""
    return CARS[car]()
