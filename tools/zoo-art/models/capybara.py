"""Capybara (M10 final, D-2001): reddish-brown barrel body with a darker back saddle and a lighter belly, a blunt
square snout with a dark nose, small dark ears, short dark legs. Faces -x (engine direction 0). Authored in game
units. Overall length ~30 units, height ~14."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.52, 0.31, 0.15)
FUR_DARK = (0.2, 0.11, 0.05)
BELLY = (0.74, 0.55, 0.34)
EYE = (0.04, 0.03, 0.02)
LEG_TOP_Z = 4.5
HIPS = {"leg_fl": (-6.0, -3.0), "leg_fr": (-6.0, 3.0), "leg_hl": (7.0, -3.0), "leg_hr": (7.0, 3.0)}


def build():
    fur, dark, eye = material("cap_fur", FUR), material("cap_dark", FUR_DARK), material("cap_eye", EYE)
    belly = material("cap_belly", BELLY)
    root = model_root()
    body = ellipsoid("body", (11.0, 5.2, 5.2), (1.0, 0, 8.7), fur, root, segments=10, rings=6)
    # saddle and belly ride on the body so the idle breathing scales them with it
    ellipsoid("saddle", (0.84, 0.82, 0.5), (0.05, 0, 0.6), dark, body, segments=10, rings=5)
    ellipsoid("belly", (0.7, 0.8, 0.42), (-0.05, 0, -0.62), belly, body, segments=10, rings=5)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (2.6, 2.6, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, hip)
    neck = empty("head", (-9.0, 0, 9.5), root)
    ellipsoid("head_mesh", (4.6, 3.6, 3.8), (-3.2, 0, 0.5), fur, neck)
    box("snout", (3.4, 4.0, 3.6), (-7.2, 0, -0.2), fur, neck)
    box("nose", (1.2, 2.8, 1.6), (-9.0, 0, 0.4), eye, neck)
    for sy in (-1, 1):
        box(f"eye_{sy}", (1.2, 0.9, 1.1), (-4.6, sy * 3.1, 1.9), eye, neck)
        box(f"ear_{sy}", (1.6, 1.3, 1.8), (-1.6, sy * 2.6, 3.7), dark, neck)


def juvenile(objs):
    """Pup proportions (D-2007): a bigger head on the same legs; feet stay on the ground."""
    objs["head"].scale = (1.2, 1.2, 1.2)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    head, body = objs["head"], objs["body"]
    for name in HIPS:
        set_pitch(objs[name], 0)
    body.location = (1.0, 0, 8.7)
    body.scale = (11.0, 5.2, 5.2)
    head.location = (-9.0, 0, 9.5)
    set_pitch(head, 0)
    if animation == "walk":
        swing = 28.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        head.location = (-9.0, 0, 9.5 + 0.4 * abs(math.sin(t)))
    elif animation == "idle":
        breathe = 1.0 + 0.03 * math.sin(t)
        body.scale = (11.0, 5.2, 5.2 * breathe)
        set_pitch(head, 3.0 * math.sin(t))
    elif animation == "eat":
        # nod the head down to the ground and back: bob between 25 and 55 degrees
        set_pitch(head, -(40.0 - 15.0 * math.cos(t)))
    else:
        raise KeyError(animation)
