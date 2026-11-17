"""Placeholder zebra: pale body with dark stripe bands, black mane and muzzle, long legs. Faces -x.
Length ~44 units, height ~34 (shoulder 26). Stripes are flattened ellipsoids slightly proud of the body. At the
D-1601 scale (0.27) one px is about 3.7 units, so the body carries three 5-unit bands with 5-unit gaps and each leg
one 3.6-unit band: fewer, broader stripes that hold at 15 px (D-1603)."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

HIDE = (1.0, 1.0, 1.0)
STRIPE = (0.0, 0.0, 0.0)
BODY_R = (13.0, 5.4, 6.2)
BODY_C = (2.0, 0, 19.5)
LEG_TOP_Z = 15.0
HIPS = {"leg_fl": (-8.0, -3.0), "leg_fr": (-8.0, 3.0), "leg_hl": (11.0, -3.0), "leg_hr": (11.0, 3.0)}
NECK_PIVOT = (-12.0, 0, 22.0)
STRIPE_XS = (-9.0, 1.0, 11.0)
STRIPE_HALF = 2.5


def build():
    hide, stripe = material("zeb_hide", HIDE), material("zeb_stripe", STRIPE)
    root = model_root()
    ellipsoid("body", BODY_R, BODY_C, hide, root, segments=12, rings=7)
    for i, sx in enumerate(STRIPE_XS):
        k = math.sqrt(max(0.05, 1.0 - (sx / BODY_R[0]) ** 2))
        ellipsoid(f"stripe_{i}", (STRIPE_HALF, BODY_R[1] * k + 0.35, BODY_R[2] * k + 0.35), (BODY_C[0] + sx, 0, BODY_C[2]), stripe, root)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (2.8, 2.8, LEG_TOP_Z - 2.0), (0, 0, -(LEG_TOP_Z - 2.0) / 2 - 0.0), hide, hip)
        box(name + "_band", (3.1, 3.1, 3.6), (0, 0, -7.0), stripe, hip)
        box(name + "_hoof", (3.2, 3.2, 2.0), (0, 0, -LEG_TOP_Z + 1.0), stripe, hip)
    neck = empty("neck", NECK_PIVOT, root)
    box("neck_mesh", (4.0, 4.4, 10.0), (-2.5, 0, 3.5), hide, neck)
    box("mane", (4.2, 1.4, 11.0), (-2.5, 0, 4.2), stripe, neck)
    box("neck_band", (1.6, 4.8, 3.0), (-2.5, 0, 6.0), stripe, neck)
    head = empty("head", (-3.5, 0, 9.0), neck)
    box("head_mesh", (9.5, 4.2, 4.4), (-4.0, 0, 0), hide, head)
    box("muzzle", (3.2, 4.4, 3.8), (-9.0, 0, -0.6), stripe, head)
    box("head_stripe", (2.6, 4.6, 4.8), (-3.2, 0, 0), stripe, head)
    for sy in (-1, 1):
        box(f"ear_{sy}", (1.4, 1.4, 3.2), (-0.8, sy * 1.8, 3.6), stripe, head)
    tail = empty("tail", (13.5, 0, 24.0), root)
    box("tail_mesh", (1.2, 1.2, 7.0), (1.0, 0, -3.0), stripe, tail)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck = objs["neck"]
    for name in HIPS:
        set_pitch(objs[name], 0)
    set_pitch(neck, 0)
    objs["body"].location = BODY_C
    if animation == "walk":
        swing = 22.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(neck, 4.0 * math.sin(2 * t))
    elif animation == "idle":
        set_pitch(neck, 5.0 * math.sin(t))
        set_pitch(objs["tail"], 8.0 * math.sin(t))
    elif animation == "eat":
        # graze: neck pitches down so the muzzle meets the grass
        set_pitch(neck, -(52.0 - 6.0 * math.cos(t)))
    else:
        raise KeyError(animation)
