"""Flamingo (M10 final, D-2001): soft pink egg body, saturated pink wing coverts with a black flight-feather band
along the rear of the folded wing, two long pink legs, S-curved neck and a pale bill with a black hooked tip
(D-1205). Faces -x. About 36 units tall, 24 long. The idle pose stands on one leg. The black band and tip give the
small sprite a light/dark structure that survives zoom 2 (D-2008).

Wade (D-3652): a wader's swim slot holds its pose in shallows. The whole bird stands WADE_DEPTH units lower, so the
water surface (z = 0, where render_sprites cuts every mesh) crosses the legs at the shins, below the backward bend: the
feet and lower shins are gone, the body and the upper legs stand clear. A small ring of pale ripple sits on the surface
round the shins. The eight-frame cycle is a slow wading step: the legs swing a little in turn, the body bobs with
them, the neck sways and the ripple breathes. The land frames are
unchanged: the rig empty sits at the origin and the ripple is hidden for them."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

PINK = (1.0, 0.3, 0.4)
PINK_DARK = (0.92, 0.16, 0.3)
FLIGHT = (0.05, 0.04, 0.05)
LEG = (0.98, 0.42, 0.48)
BEAK_TIP = (0.05, 0.04, 0.05)
BEAK = (0.97, 0.86, 0.8)
HIP_Z = 17.0
HIPS = {"leg_l": -2.4, "leg_r": 2.4}
BODY_C = (1.0, 0, 21.0)

TIP_BASE_X, TIP_LENGTH = -4.4, 2.4  # bill tip box: base face x and length, in the head's frame
CHICK_TIP_SHARE = 0.5
RIPPLE = (0.86, 0.94, 0.98)  # the ring of broken water round the shins, as the swimmers' foam
RIPPLE_DARK = (0.52, 0.72, 0.84)  # its shaded inner edge
WADE_DEPTH = 5.5  # the shallows reach this far up the 17-unit legs: the lower third, the shins
RIPPLE_C = (1.0, 0, 0)  # under the hips, between the legs
RIPPLE_R = (8.0, 7.0)  # the ring round both legs, a little longer than wide, as wide as the body at sprite size
WADE_STEP = 12.0  # degrees each leg swings in the wading step


def build():
    pink, dark, leg = material("fl_pink", PINK), material("fl_dark", PINK_DARK), material("fl_leg", LEG)
    tip, beak, flight = material("fl_tip", BEAK_TIP), material("fl_beak", BEAK), material("fl_flight", FLIGHT)
    foam, foam_dark = material("fl_ripple", RIPPLE), material("fl_ripple_dark", RIPPLE_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole bird: lowered into the shallows to wade, at the origin on land
    ellipsoid("body", (8.0, 4.6, 5.4), BODY_C, pink, rig, segments=10, rings=6)
    ellipsoid("wing", (5.6, 1.0, 3.4), (2.6, 0, 21.4), dark, rig)  # folded wing, outside the body hull
    box("flight_feathers", (5.0, 9.6, 2.2), (6.4, 0, 21.4), flight, rig)  # black primaries at the back of the wing
    for name, sy in HIPS.items():
        hip = empty(name, (1.0, sy, HIP_Z), rig)
        box(name + "_thigh", (1.6, 1.6, HIP_Z), (0, 0, -HIP_Z / 2), leg, hip)
        box(name + "_foot", (4.0, 1.8, 1.0), (-1.2, 0, -HIP_Z + 0.5), leg, hip)
    base = empty("neck", (-6.0, 0, 24.0), rig)
    box("neck_low", (2.6, 2.6, 6.0), (-0.6, 0, 3.0), pink, base)
    mid = empty("neck_mid", (-0.6, 0, 6.0), base)
    box("neck_up", (2.4, 2.4, 6.0), (-1.2, 0, 3.0), pink, mid)
    head = empty("head", (-1.2, 0, 6.2), mid)
    ellipsoid("head_mesh", (2.6, 2.0, 2.2), (-0.6, 0, 0.6), pink, head, segments=8, rings=5)
    box("beak_base", (3.0, 1.8, 1.6), (-3.2, 0, 0.4), beak, head)
    box("beak_tip", (TIP_LENGTH, 1.9, 1.5), (TIP_BASE_X - TIP_LENGTH / 2, 0, -0.1), tip, head)
    tail = empty("tail", (8.5, 0, 22.0), rig)
    box("tail_mesh", (4.0, 2.4, 1.6), (1.6, 0, -0.6), flight, tail)
    ripple = empty("ripple", RIPPLE_C, root)
    ellipsoid("ripple_ring", (RIPPLE_R[0], RIPPLE_R[1], 0.8), (0, 0, 0), foam, ripple, segments=16, rings=4)
    ellipsoid("ripple_inner", (RIPPLE_R[0] - 2.0, RIPPLE_R[1] - 1.8, 1.0), (0, 0, 0), foam_dark, ripple, segments=16,
              rings=4)


def juvenile(objs):
    """Chick proportions (D-2007): a bigger head on the same legs; feet stay on the ground. The black bill tip is
    shorter (base kept), as a chick's bill is, so its end never thins to a sub-pixel corner at chick size."""
    objs["head"].scale = (1.2, 1.2, 1.2)
    tip = objs["beak_tip"]
    length = TIP_LENGTH * CHICK_TIP_SHARE
    tip.scale = (length, tip.scale[1], tip.scale[2])
    tip.location = (TIP_BASE_X - length / 2, tip.location[1], tip.location[2])


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def pose_wade(objs, t):
    """Standing in the shallows to the shins: a slow wading step, the neck swaying, the ripple breathing with the
    step."""
    set_visible(objs, "ripple", True)
    objs["rig"].location = (0, 0, -WADE_DEPTH + 0.3 * math.sin(2 * t))
    swing = WADE_STEP * math.sin(t)
    set_pitch(objs["leg_l"], swing)
    set_pitch(objs["leg_r"], -swing)
    # the idle's neck sway, half as large again: a steeper reach tips the bill, and its black tip (the chick's most)
    # thins below a pixel at sprite size
    set_pitch(objs["neck"], 6.0 * math.sin(t))
    set_pitch(objs["neck_mid"], -4.5 * math.sin(t))
    objs["ripple"].scale = (1.0 + 0.08 * math.sin(2 * t), 1.0 + 0.08 * math.sin(2 * t), 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck, mid, head = objs["neck"], objs["neck_mid"], objs["head"]
    objs["rig"].location = (0, 0, 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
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
    elif animation == "swim":
        pose_wade(objs, t)
    else:
        raise KeyError(animation)
