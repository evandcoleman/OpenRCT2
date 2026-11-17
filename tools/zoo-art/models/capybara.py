"""Placeholder capybara: brown barrel body, blunt head, four legs. Faces -x (engine direction 0).
Authored in game units. Overall length ~30 units, height ~14 (about 40x28 px on screen)."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.47, 0.31, 0.17)
FUR_DARK = (0.33, 0.21, 0.11)
EYE = (0.05, 0.04, 0.03)
LEG_TOP_Z = 4.5
HIPS = {"leg_fl": (-6.0, -3.0), "leg_fr": (-6.0, 3.0), "leg_hl": (7.0, -3.0), "leg_hr": (7.0, 3.0)}


def build():
    fur, dark, eye = material("cap_fur", FUR), material("cap_dark", FUR_DARK), material("cap_eye", EYE)
    root = model_root()
    ellipsoid("body", (11.0, 5.2, 5.2), (1.0, 0, 8.7), fur, root, segments=10, rings=6)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (2.6, 2.6, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, hip)
    neck = empty("head", (-9.0, 0, 9.5), root)
    ellipsoid("head_mesh", (4.6, 3.6, 3.8), (-3.2, 0, 0.5), fur, neck)
    box("snout", (3.2, 3.8, 3.2), (-7.2, 0, -0.4), fur, neck)
    box("nose", (1.0, 2.4, 1.2), (-8.9, 0, 0.1), eye, neck)
    for sy in (-1, 1):
        box(f"eye_{sy}", (1.0, 0.9, 1.0), (-4.6, sy * 3.0, 1.9), eye, neck)
        box(f"ear_{sy}", (1.5, 1.2, 1.6), (-1.6, sy * 2.6, 3.6), dark, neck)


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
