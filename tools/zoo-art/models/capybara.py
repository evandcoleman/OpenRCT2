"""Capybara (M10 final, D-2001; reshaped in M14, D-2412): a short, high, loaf-shaped barrel in one reddish-brown
with a darker back saddle, a big blocky head held level on no visible neck, a flat square muzzle with a dark nose,
small round ears on top, and short legs mostly hidden under the body. M10's long low body, light belly streaks and
small rounded head read as a lizard. Faces -x (engine direction 0). Authored in game units. Overall length ~28
units, height ~17."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.72, 0.36, 0.15)  # M14: saturated, so the coat quantises to the reddish-brown ramp, not the khaki one
FUR_DARK = (0.24, 0.11, 0.04)  # the back saddle
LEG = (0.03, 0.02, 0.01)  # M14: legs, ears and nose near black, so zoom 1 and 2 keep a true dark
BELLY = (0.62, 0.32, 0.14)  # a shade darker than the lit coat: M10's pale belly streaked the side like scales
EYE = (0.04, 0.03, 0.02)
LEG_TOP_Z = 5.0
HIPS = {"leg_fl": (-5.0, -3.2), "leg_fr": (-5.0, 3.2), "leg_hl": (5.5, -3.2), "leg_hr": (5.5, 3.2)}
BODY_C = (1.0, 0, 10.0)
BODY_R = (9.5, 6.0, 6.6)
HEAD_PIVOT = (-7.0, 0, 11.5)


def build():
    fur, dark, eye = material("cap_fur", FUR), material("cap_dark", FUR_DARK), material("cap_eye", EYE)
    leg = material("cap_leg", LEG)
    belly = material("cap_belly", BELLY)
    root = model_root()
    body = ellipsoid("body", BODY_R, BODY_C, fur, root, segments=12, rings=7)
    # saddle and belly ride on the body so the idle breathing scales them with it
    ellipsoid("saddle", (0.9, 0.96, 0.6), (0.1, 0, 0.55), dark, body, segments=10, rings=5)
    ellipsoid("belly", (0.7, 0.8, 0.42), (-0.05, 0, -0.62), belly, body, segments=10, rings=5)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (3.0, 3.0, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), leg, hip)
    neck = empty("head", HEAD_PIVOT, root)
    box("head_mesh", (7.6, 5.6, 6.0), (-3.0, 0, 0.4), fur, neck)  # a big block, about 0.4 of the body length
    box("snout", (3.2, 5.0, 4.6), (-7.6, 0, -0.4), fur, neck)  # flat, square muzzle
    box("nose", (1.0, 3.6, 1.8), (-9.4, 0, 0.6), eye, neck)
    for sy in (-1, 1):
        box(f"eye_{sy}", (1.2, 0.9, 1.1), (-4.2, sy * 2.9, 2.0), eye, neck)
        ellipsoid(f"ear_{sy}", (1.0, 0.8, 1.0), (-0.2, sy * 2.4, 3.9), leg, neck, segments=8, rings=4)


def juvenile(objs):
    """Pup proportions (D-2007): a bigger head on the same legs; feet stay on the ground."""
    objs["head"].scale = (1.2, 1.2, 1.2)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    head, body = objs["head"], objs["body"]
    for name in HIPS:
        set_pitch(objs[name], 0)
    head.location = HEAD_PIVOT
    body.location = BODY_C
    body.scale = BODY_R
    set_pitch(head, 0)
    if animation == "walk":
        swing = 28.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        head.location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] + 0.4 * abs(math.sin(t)))
    elif animation == "idle":
        breathe = 1.0 + 0.03 * math.sin(t)
        body.scale = (BODY_R[0], BODY_R[1], BODY_R[2] * breathe)
        set_pitch(head, 3.0 * math.sin(t))
    elif animation == "eat":
        # nod the head down to the ground and back: bob between 25 and 55 degrees
        set_pitch(head, -(40.0 - 15.0 * math.cos(t)))
    else:
        raise KeyError(animation)
