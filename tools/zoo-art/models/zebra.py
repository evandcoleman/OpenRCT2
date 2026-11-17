"""Zebra (M10 final, D-2001): warm white hide with near-black bands, an upright black mane, black muzzle and
hooves, large ears and a black tail tuft. Faces -x. Length ~44 units, height ~35 at the mane (shoulder 26). At
0.27 one px is about 3.7 units, so the barrel carries three 6-unit bands with 4-unit gaps (about 1.6 px each):
stripes that alternate cleanly at 15 px and still leave a light/dark pattern at zoom 2 (D-1603, D-2008)."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

HIDE = (1.0, 0.98, 0.92)
STRIPE = (0.06, 0.05, 0.05)
BODY_R = (13.0, 5.4, 6.2)
BODY_C = (2.0, 0, 19.5)
LEG_TOP_Z = 15.0
HIPS = {"leg_fl": (-8.0, -3.0), "leg_fr": (-8.0, 3.0), "leg_hl": (11.0, -3.0), "leg_hr": (11.0, 3.0)}
NECK_PIVOT = (-12.0, 0, 22.0)
STRIPE_XS = (-9.0, 1.0, 11.0)
STRIPE_HALF = 3.0
HEAD = (-3.5, 0, 9.0)
EAR_X, EAR_Y, EAR_BASE_Z, EAR_HEIGHT = -0.6, 1.9, 1.9, 3.8
FOAL_EAR_SHARE = 0.6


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
        box(name + "_band", (3.1, 3.1, 2.6), (0, 0, -4.5), stripe, hip)
        box(name + "_band_low", (3.1, 3.1, 2.2), (0, 0, -9.5), stripe, hip)
        box(name + "_hoof", (3.2, 3.2, 2.0), (0, 0, -LEG_TOP_Z + 1.0), stripe, hip)
    neck = empty("neck", NECK_PIVOT, root)
    box("neck_mesh", (4.0, 4.4, 10.0), (-2.5, 0, 3.5), hide, neck)
    box("mane", (4.4, 1.6, 12.4), (-1.9, 0, 4.9), stripe, neck)
    box("neck_band", (1.8, 4.8, 3.0), (-2.5, 0, 5.4), stripe, neck)
    head = empty("head", HEAD, neck)
    box("head_mesh", (9.5, 4.2, 4.4), (-4.0, 0, 0), hide, head)
    box("muzzle", (3.2, 4.4, 3.8), (-9.0, 0, -0.6), stripe, head)
    box("head_stripe", (2.6, 4.6, 4.8), (-3.2, 0, 0), stripe, head)
    for sy in (-1, 1):
        box(f"ear_{sy}", (1.8, 1.4, EAR_HEIGHT), (EAR_X, sy * EAR_Y, EAR_BASE_Z + EAR_HEIGHT / 2), stripe, head)
    tail = empty("tail", (13.5, 0, 24.0), root)
    box("tail_mesh", (1.2, 1.2, 5.0), (1.0, 0, -2.0), hide, tail)
    box("tail_tuft", (1.8, 1.8, 3.0), (1.0, 0, -5.5), stripe, tail)


def juvenile(objs):
    """Foal proportions (D-2007): a bigger head on the same legs; feet stay on the ground. The ears are shortened
    (base kept) so their tips never thin to a sub-pixel corner at foal size."""
    objs["head"].scale = (1.2, 1.2, 1.2)
    for sy in (-1, 1):
        ear = objs[f"ear_{sy}"]
        ear.scale = (ear.scale[0], ear.scale[1], EAR_HEIGHT * FOAL_EAR_SHARE)
        ear.location = (EAR_X, sy * EAR_Y, EAR_BASE_Z + EAR_HEIGHT * FOAL_EAR_SHARE / 2)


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
