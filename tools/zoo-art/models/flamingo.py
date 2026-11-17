"""Placeholder flamingo: pink egg body, two long thin legs, S-curved neck, hooked black-tipped beak. Faces -x.
About 36 units tall, 24 long. The idle pose stands on one leg."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

PINK = (1.0, 0.24, 0.32)
PINK_DARK = (0.8, 0.1, 0.18)
LEG = (1.0, 0.3, 0.36)
BEAK_TIP = (0.07, 0.05, 0.06)
BEAK = (0.97, 0.75, 0.7)
HIP_Z = 17.0
HIPS = {"leg_l": -2.4, "leg_r": 2.4}
BODY_C = (1.0, 0, 21.0)


def build():
    pink, dark, leg = material("fl_pink", PINK), material("fl_dark", PINK_DARK), material("fl_leg", LEG)
    tip, beak = material("fl_tip", BEAK_TIP), material("fl_beak", BEAK)
    root = model_root()
    ellipsoid("body", (8.0, 4.6, 5.4), BODY_C, pink, root, segments=10, rings=6)
    ellipsoid("wing", (5.4, 1.0, 3.2), (3.0, 0, 21.0), dark, root)  # darker folded wing, outside the body hull
    for name, sy in HIPS.items():
        hip = empty(name, (1.0, sy, HIP_Z), root)
        box(name + "_thigh", (1.6, 1.6, HIP_Z), (0, 0, -HIP_Z / 2), leg, hip)
        box(name + "_foot", (4.0, 1.8, 1.0), (-1.2, 0, -HIP_Z + 0.5), leg, hip)
    base = empty("neck", (-6.0, 0, 24.0), root)
    box("neck_low", (2.6, 2.6, 6.0), (-0.6, 0, 3.0), pink, base)
    mid = empty("neck_mid", (-0.6, 0, 6.0), base)
    box("neck_up", (2.4, 2.4, 6.0), (-1.2, 0, 3.0), pink, mid)
    head = empty("head", (-1.2, 0, 6.2), mid)
    ellipsoid("head_mesh", (2.6, 2.0, 2.2), (-0.6, 0, 0.6), pink, head, segments=8, rings=5)
    box("beak_base", (3.0, 1.8, 1.6), (-3.2, 0, 0.4), beak, head)
    box("beak_tip", (2.4, 1.9, 1.5), (-5.6, 0, -0.1), tip, head)
    tail = empty("tail", (8.5, 0, 22.0), root)
    box("tail_mesh", (4.0, 2.4, 1.6), (1.6, 0, -0.6), dark, tail)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck, mid, head = objs["neck"], objs["neck_mid"], objs["head"]
    for name in HIPS:
        set_pitch(objs[name], 0)
        objs[name].location = (1.0, HIPS[name], HIP_Z)
    set_pitch(neck, 0)
    set_pitch(mid, 0)
    set_pitch(head, 0)
    if animation == "walk":
        swing = 26.0 * math.sin(t)
        set_pitch(objs["leg_l"], swing)
        set_pitch(objs["leg_r"], -swing)
        set_pitch(neck, 5.0 * math.sin(2 * t))
        set_pitch(head, -6.0 * math.sin(2 * t))
    elif animation == "idle":
        # stands on the right leg; the left is tucked up (knee folded) and does not touch the ground
        set_pitch(objs["leg_l"], -75.0)
        objs["leg_l"].location = (1.0, HIPS["leg_l"], HIP_Z + 1.0)
        set_pitch(neck, 4.0 * math.sin(t))
        set_pitch(mid, -3.0 * math.sin(t))
    elif animation == "eat":
        # dip the whole neck forward to the ground and back
        k = 0.5 - 0.5 * math.cos(t)
        set_pitch(neck, -(95.0 * k))
        set_pitch(mid, -(20.0 * k))
        set_pitch(head, -(30.0 * k))
    else:
        raise KeyError(animation)
