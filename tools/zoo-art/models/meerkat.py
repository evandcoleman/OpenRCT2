"""Placeholder meerkat: slim sandy body, dark eye patches, banded dark-tipped tail. Faces -x. About 12 units long
on all fours; the idle pose is the upright sentry stance (about 22 units tall) propped on its tail."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.72, 0.56, 0.36)
FUR_PALE = (0.86, 0.75, 0.55)
DARK = (0.22, 0.14, 0.08)
HIP = (5.0, 0.0, 5.0)  # pivot of the upper body (hips)


def build():
    fur, pale, dark = material("mk_fur", FUR), material("mk_pale", FUR_PALE), material("mk_dark", DARK)
    root = model_root()
    body = empty("torso", HIP, root)  # everything above the hips pivots together
    ellipsoid("body", (7.0, 3.2, 3.2), (-4.0, 0, 1.5), fur, body, segments=10, rings=6)
    ellipsoid("belly", (4.6, 2.2, 2.4), (-5.0, 0, 0.6), pale, body, segments=8, rings=5)
    head = empty("head", (-9.5, 0, 2.5), body)
    ellipsoid("head_mesh", (2.8, 2.2, 2.4), (-1.0, 0, 0.6), pale, head, segments=8, rings=5)
    box("snout", (2.2, 1.6, 1.6), (-3.6, 0, 0.0), pale, head)
    box("nose", (0.8, 1.0, 1.0), (-4.8, 0, 0.1), dark, head)
    for sy in (-1, 1):
        box(f"patch_{sy}", (1.8, 0.9, 1.7), (-2.2, sy * 2.0, 1.3), dark, head)
        box(f"ear_{sy}", (1.0, 0.9, 1.0), (0.4, sy * 1.8, 2.4), dark, head)
    for name, sy in (("arm_l", -2.2), ("arm_r", 2.2)):
        arm = empty(name, (-7.5, sy, 1.5), body)
        box(name + "_mesh", (1.4, 1.2, 4.6), (0, 0, -2.3), fur, arm)
    for name, sy in (("leg_hl", -2.2), ("leg_hr", 2.2)):
        leg = empty(name, (HIP[0], sy, HIP[2]), root)
        box(name + "_mesh", (2.4, 1.6, HIP[2]), (0, 0, -HIP[2] / 2), fur, leg)
        box(name + "_foot", (3.4, 1.6, 0.8), (-0.6, 0, -HIP[2] + 0.4), dark, leg)
    tail = empty("tail", (6.0, 0, 3.5), root)
    box("tail_mesh", (8.0, 1.4, 1.2), (4.0, 0, -2.5), fur, tail)
    box("tail_tip", (2.0, 1.5, 1.3), (8.6, 0, -2.5), dark, tail)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    torso, head, tail = objs["torso"], objs["head"], objs["tail"]
    for name in ("leg_hl", "leg_hr", "arm_l", "arm_r"):
        set_pitch(objs[name], 0)
    set_pitch(torso, 0)
    set_pitch(head, 0)
    set_pitch(tail, 0)
    torso.location = HIP
    if animation == "walk":
        swing = 30.0 * math.sin(t)
        for name, sign in (("arm_l", 1), ("leg_hr", 1), ("arm_r", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(head, 4.0 * math.sin(2 * t))
    elif animation == "idle":
        # sentry: torso rises to ~70 degrees; arms hang loose; the head scans left and right
        set_pitch(torso, 70.0)
        set_pitch(head, -50.0 + 6.0 * math.sin(t))
        set_pitch(tail, 3.0)
        for name in ("arm_l", "arm_r"):
            set_pitch(objs[name], -70.0 + 6.0 * math.sin(t))
        objs["head"].rotation_euler = (0.0, math.radians(-50.0 + 6.0 * math.sin(t)), math.radians(18.0 * math.sin(t)))
    elif animation == "eat":
        set_pitch(torso, -(8.0 - 3.0 * math.cos(t)))
        set_pitch(head, -(55.0 - 15.0 * math.cos(t)))
    else:
        raise KeyError(animation)
