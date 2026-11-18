"""Giant tortoise (M10 final, D-2001): a high dark olive-brown dome carrying lighter ochre scute plates (a centre
row of three, two flank plates a side) with the dark shell showing between them as seams, so the shell reads as a
patterned shell and not as a grey rock; thick pillar legs, a small head on a short neck, dusty grey skin. Faces -x.
About 28 units long, 16 tall."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SHELL = (0.2, 0.16, 0.07)
SCUTE = (0.68, 0.46, 0.16)
SKIN = (0.56, 0.5, 0.4)
EYE = (0.04, 0.03, 0.02)
LEG_TOP_Z = 5.0
HIPS = {"leg_fl": (-6.5, -6.0), "leg_fr": (-6.5, 6.0), "leg_hl": (6.5, -6.0), "leg_hr": (6.5, 6.0)}
SHELL_C = (1.0, 0, 8.0)
SHELL_R = (11.0, 9.0, 8.0)
# Scute plates (dx, dy from the shell centre, radius): a centre row of three and two flank plates a side, set just
# proud of the dome with gaps between them, so the dark shell shows as seams.
SCUTES = ((-6.2, 0.0, 3.3), (0.8, 0.0, 3.6), (7.6, 0.0, 3.0),
          (-2.5, -6.0, 3.2), (4.5, -6.0, 3.2), (-2.5, 6.0, 3.2), (4.5, 6.0, 3.2))


def build():
    shell, scute, skin, eye = (material("tt_shell", SHELL), material("tt_scute", SCUTE),
                               material("tt_skin", SKIN), material("tt_eye", EYE))
    root = model_root()
    ellipsoid("shell", SHELL_R, SHELL_C, shell, root, segments=12, rings=7)
    for i, (sx, sy, r) in enumerate(SCUTES):
        kz = math.sqrt(max(0.1, 1 - (sx / SHELL_R[0]) ** 2 - (sy / SHELL_R[1]) ** 2))
        ellipsoid(f"scute_{i}", (r, r, 1.2), (SHELL_C[0] + sx, sy, SHELL_C[2] + SHELL_R[2] * kz - 0.1), scute, root,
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


HATCHLING_SHELL = (0.12, 0.13, 0.03)  # dark olive (M14, D-2408)
HATCHLING_RIM = (0.42, 0.44, 0.12)


def juvenile(objs):
    """Hatchling (D-2007, M14 D-2408): a bigger head on the same legs; feet stay on the ground. The shell goes dark
    olive with olive scute rims, so a hatchling is a dark green-brown dome, never a tan speck beside a meerkat pup."""
    objs["head"].scale = (1.2, 1.2, 1.2)
    shell, rim = material("tt_hatch_shell", HATCHLING_SHELL), material("tt_hatch_rim", HATCHLING_RIM)
    objs["shell"].data.materials[0] = shell
    for name, obj in objs.items():
        if name.startswith("scute_"):
            obj.data.materials[0] = rim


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
