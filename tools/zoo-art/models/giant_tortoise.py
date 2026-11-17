"""Placeholder giant tortoise: high olive-brown dome shell with darker scutes, thick pillar legs, small head on a
short neck. Faces -x. About 28 units long, 15 tall: a slow, low, round silhouette."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SHELL = (0.45, 0.42, 0.2)
SCUTE = (0.3, 0.27, 0.12)
SKIN = (0.58, 0.52, 0.34)
EYE = (0.05, 0.04, 0.03)
LEG_TOP_Z = 5.0
HIPS = {"leg_fl": (-6.5, -6.0), "leg_fr": (-6.5, 6.0), "leg_hl": (6.5, -6.0), "leg_hr": (6.5, 6.0)}
SHELL_C = (1.0, 0, 8.0)
SHELL_R = (11.0, 9.0, 8.0)


def build():
    shell, scute, skin, eye = (material("tt_shell", SHELL), material("tt_scute", SCUTE),
                               material("tt_skin", SKIN), material("tt_eye", EYE))
    root = model_root()
    ellipsoid("shell", SHELL_R, SHELL_C, shell, root, segments=12, rings=7)
    # darker scutes: flattened plates just proud of the dome (centre plate + four around it)
    ellipsoid("scute_c", (4.2, 4.2, 1.0), (SHELL_C[0], 0, SHELL_C[2] + SHELL_R[2] + 0.2), scute, root, segments=8, rings=4)
    for i, (sx, sy) in enumerate(((-5.5, 0), (7.0, 0), (1.0, -6.4), (1.0, 6.4))):
        kz = math.sqrt(max(0.1, 1 - (sx / SHELL_R[0]) ** 2 - (sy / SHELL_R[1]) ** 2))
        ellipsoid(f"scute_{i}", (3.2, 3.2, 1.0), (SHELL_C[0] + sx, sy, SHELL_C[2] + SHELL_R[2] * kz + 0.2), scute, root,
                  segments=8, rings=4)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (4.0, 3.4, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), skin, hip)
    neck = empty("head", (-11.5, 0, 8.0), root)
    box("neck_mesh", (4.0, 3.4, 3.4), (-1.0, 0, 0), skin, neck)
    ellipsoid("head_mesh", (3.0, 2.4, 2.4), (-4.0, 0, 0.4), skin, neck, segments=8, rings=5)
    for sy in (-1, 1):
        box(f"eye_{sy}", (0.9, 0.7, 0.9), (-5.2, sy * 1.9, 1.0), eye, neck)
    tail = empty("tail", (12.0, 0, 3.0), root)
    box("tail_mesh", (3.0, 1.6, 1.6), (1.5, 0, 0), skin, tail)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    head = objs["head"]
    for name in HIPS:
        set_pitch(objs[name], 0)
    head.location = (-11.5, 0, 8.0)
    set_pitch(head, 0)
    if animation == "walk":
        swing = 18.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        head.location = (-11.5 - 0.8 * (0.5 + 0.5 * math.sin(t)), 0, 8.0)
    elif animation == "idle":
        # neck extends and retracts a little
        head.location = (-11.5 - 1.2 * (0.5 - 0.5 * math.cos(t)), 0, 8.0 + 0.4 * math.sin(t))
    elif animation == "eat":
        set_pitch(head, -(30.0 - 12.0 * math.cos(t)))
        head.location = (-12.5, 0, 7.0)
    else:
        raise KeyError(animation)
