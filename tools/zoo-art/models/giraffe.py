"""Giraffe (new species, A-giraffe): the roster's tallest animal. A short sloping barrel on four long legs, a long
neck leaning forward with a chestnut mane, a small head with two dark-tipped ossicones and sideways ears. Tan coat
with chestnut patches, cream lower legs, dark hooves and a dark tail tuft. Faces -x. Shoulder ~56 units, poll ~100
(about 2.5x the zebra's height, so it towers over it at any zoom). At 0.27 one px is about 3.7 units, so each patch is
a ~4-unit disc (about 1.1 px) with tan gaps of 3+ units between them: the coat stays a tan/chestnut check at zoom 0
and a mottled tan at zoom 2. The walk is a pace (both legs of a side swing together), unlike the zebra's trot, and the
eat animation browses high with the neck near vertical and the muzzle tipped up."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.86, 0.58, 0.24)
PATCH = (0.30, 0.13, 0.03)
CREAM = (0.96, 0.88, 0.66)
DARK = (0.07, 0.045, 0.03)

TORSO = (0.0, 0, 49.0)
TORSO_PITCH = 7.0  # the back slopes down from withers to rump
BODY_R = (14.0, 6.6, 8.6)
WITHERS = ((-8.5, 0, 5.5), (7.0, 5.6, 6.2))  # a hump over the shoulders, in the torso frame
HIPS = {"leg_fl": (-9.0, -3.2, 46.0), "leg_fr": (-9.0, 3.2, 46.0),
        "leg_hl": (9.5, -3.2, 44.0), "leg_hr": (9.5, 3.2, 44.0)}
LEG_W = 3.6
CREAM_H = 14.0  # cream lower leg above the hoof
HOOF_H = 2.4

NECK_PIVOT = (-11.0, 0, 54.0)
NECK_LEAN = -28.0  # degrees; negative tips the neck's top toward -x (forward)
NECK_LEN = 44.0
HEAD_DROOP = 8.0  # the head points slightly nose-down when the neck leans
OSSICONE_H, OSSICONE_Z = 4.6, 2.4
CALF_OSSICONE_SHARE = 0.55

# patch discs on the barrel: (x, angle around the long axis in degrees, 0 = straight up); mirrored to both flanks
BODY_PATCHES = ((-9.5, 40), (-3.0, 30), (3.5, 40), (10.0, 35), (-6.5, 80), (0.5, 75), (7.0, 82),
                (-10.0, 118), (-3.5, 115), (3.5, 120), (10.0, 112))
PATCH_R, PATCH_INSET = 3.2, 2.5  # a sphere of radius 3.2 sunk 2.5 into the hide shows a ~4-unit disc
NECK_PATCH_ZS = (6.0, 14.5, 23.0, 31.5)  # along the neck, staggered on front/back faces by half a step


def _barrel_point(x: float, angle_deg: float, side: int) -> tuple:
    k = math.sqrt(max(0.0, 1.0 - (x / BODY_R[0]) ** 2))
    a = math.radians(angle_deg)
    inset = PATCH_INSET
    return (x, side * (BODY_R[1] * k - inset) * math.sin(a), (BODY_R[2] * k - inset) * math.cos(a))


def _build_torso(root, coat, patch):
    torso = empty("torso", TORSO, root)
    ellipsoid("body", BODY_R, (0, 0, 0), coat, torso, segments=14, rings=8)
    ellipsoid("withers", WITHERS[1], WITHERS[0], coat, torso, segments=10, rings=6)
    for i, (x, angle) in enumerate(BODY_PATCHES):
        for side in (-1, 1):
            ellipsoid(f"patch_{i}_{side}", (PATCH_R, PATCH_R, PATCH_R), _barrel_point(x, angle, side), patch, torso,
                      segments=8, rings=5)
    return torso


def _build_legs(root, coat, cream, dark, patch):
    for name, (hx, hy, hz) in HIPS.items():
        hip = empty(name, (hx, hy, hz), root)
        upper = hz - CREAM_H
        box(name + "_mesh", (LEG_W, LEG_W, upper), (0, 0, -upper / 2), coat, hip)
        box(name + "_patch", (LEG_W + 0.5, LEG_W + 0.5, 4.0), (0, 0, -9.0), patch, hip)
        box(name + "_cream", (LEG_W - 0.2, LEG_W - 0.2, CREAM_H - HOOF_H), (0, 0, -hz + HOOF_H + (CREAM_H - HOOF_H) / 2),
            cream, hip)
        box(name + "_hoof", (LEG_W + 0.4, LEG_W + 0.4, HOOF_H), (0, 0, -hz + HOOF_H / 2), dark, hip)


def _build_neck(root, coat, patch, dark, cream):
    neck = empty("neck", NECK_PIVOT, root)
    box("neck_low", (7.0, 5.2, 22.0), (0, 0, 9.0), coat, neck)
    box("neck_high", (5.0, 4.0, 24.0), (-0.4, 0, 31.0), coat, neck)
    box("mane", (1.8, 1.6, NECK_LEN - 2.0), (3.0, 0, NECK_LEN / 2), patch, neck)  # crest on the neck's back edge
    for i, z in enumerate(NECK_PATCH_ZS):
        half_w = 2.7 if z < 20 else 2.1
        box(f"neck_patch_l{i}", (4.0, 0.6, 4.2), (-0.3, -half_w - 0.2, z), patch, neck)
        box(f"neck_patch_r{i}", (4.0, 0.6, 4.2), (-0.3, half_w + 0.2, z + 4.2), patch, neck)
        front = -3.6 if z < 20 else -2.7
        box(f"neck_patch_f{i}", (0.6, 3.6, 3.8), (front, 0, z + 2.1), patch, neck)
    head = empty("head", (-0.6, 0, NECK_LEN), neck)
    box("head_mesh", (10.0, 4.4, 4.8), (-3.8, 0, 0.8), coat, head)
    box("muzzle", (3.6, 4.0, 3.8), (-9.8, 0, 0.2), dark, head)
    box("cheek", (3.0, 4.8, 3.0), (-1.2, 0, -0.4), cream, head)
    for sy in (-1, 1):
        oss = empty(f"ossicone_{sy}", (-0.8, sy * 1.3, OSSICONE_Z), head)
        box(f"ossicone_{sy}_mesh", (1.5, 1.5, OSSICONE_H), (0, 0, OSSICONE_H / 2), coat, oss)
        box(f"ossicone_{sy}_tip", (2.0, 2.0, 1.4), (0, 0, OSSICONE_H + 0.2), dark, oss)
        box(f"ear_{sy}", (1.6, 3.6, 1.2), (0.8, sy * 3.6, 2.2), coat, head)
    tail = empty("tail", (13.6, 0, 50.0), root)
    box("tail_mesh", (1.2, 1.2, 16.0), (0.6, 0, -8.0), coat, tail)
    box("tail_tuft", (2.2, 2.2, 5.0), (0.6, 0, -17.5), dark, tail)


def build():
    coat, patch = material("gir_coat", COAT), material("gir_patch", PATCH)
    cream, dark = material("gir_cream", CREAM), material("gir_dark", DARK)
    root = model_root()
    _build_torso(root, coat, patch)
    _build_legs(root, coat, cream, dark, patch)
    _build_neck(root, coat, patch, dark, cream)


def juvenile(objs):
    """Calf proportions: a bigger head on the same legs; feet stay on the ground. The ossicones are short tufts (base
    kept), as a calf's are, so they never thin to a sub-pixel spike at calf size."""
    objs["head"].scale = (1.25, 1.25, 1.25)
    for sy in (-1, 1):
        objs[f"ossicone_{sy}"].scale = (1.0, 1.0, CALF_OSSICONE_SHARE)


def _reset(objs):
    for name, loc in HIPS.items():
        set_pitch(objs[name], 0)
        objs[name].location = loc
    set_pitch(objs["torso"], TORSO_PITCH)
    set_pitch(objs["tail"], 0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck, head = objs["neck"], objs["head"]
    _reset(objs)
    if animation == "walk":
        # a pace: both legs of one side swing together (the zebra trots with diagonal pairs)
        swing = 18.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hl", 1), ("leg_fr", -1), ("leg_hr", -1)):
            set_pitch(objs[name], sign * swing)
        lean = NECK_LEAN + 4.0 * math.sin(2 * t)
        set_pitch(neck, lean)
        set_pitch(head, -lean - HEAD_DROOP)
        set_pitch(objs["tail"], 6.0 * math.sin(t))
    elif animation == "idle":
        lean = NECK_LEAN + 2.5 * math.sin(t)
        set_pitch(neck, lean)
        set_pitch(head, -lean - HEAD_DROOP + 4.0 * math.sin(t))
        set_pitch(objs["tail"], 10.0 * math.sin(t))
    elif animation == "eat":
        # browse high: the neck stands near vertical and the muzzle tips up into the canopy, nibbling
        lean = -8.0 + 2.0 * math.sin(t)
        set_pitch(neck, lean)
        set_pitch(head, -lean + 22.0 + 6.0 * math.sin(2 * t))
        set_pitch(objs["tail"], 6.0 * math.sin(t))
    else:
        raise KeyError(animation)
