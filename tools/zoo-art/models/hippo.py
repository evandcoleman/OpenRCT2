"""Hippopotamus (new species, Art-hippo, D-3654): a huge low barrel on four short stumpy legs, a massive square head
with a broad muzzle, the eyes, ears and nostrils raised in bumps along the top of the head (so they clear the water
together), and a short flat tail. Purple-grey skin on the palette's slate-violet ramp (9), so it never reads as the
elephant's neutral grey (ramp 0) or the rhino's warm khaki (ramp 17); a pinkish lower jaw, lips and underside on the
dusky-pink ramp (4). Faces -x. About 85 units from muzzle to rump and 40 tall at the ears.

The walk moves the legs in diagonal pairs, the idle is the hippo's yawn (the jaw drops to show the pink mouth, the
ears flick), and the eat animation lowers the head to crop the grass with the lips.

Swim (D-3660): the classic hippo in the water. The whole animal sinks until only the bumps on top of the head (eyes,
ears, nostrils), the crown of the skull and a low hump of back clear the surface; the head tips nose-up a little so
the nostrils come level with the eyes. render_sprites cuts every mesh at z = 0, so the legs, belly and jaw are gone,
and a wide ring of pale foam lies on the surface round the long body. The eight-frame cycle is a slow walk along the
bottom: the body bobs, the head nods, the ears flick and the foam breathes with it. A calf's bigger head is carried no
higher than its mother's. The land frames are unchanged: the rig sits at the origin for them."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SKIN = (0.21, 0.18, 0.28)  # purple-grey: quantises onto the slate-violet ramp 9
SKIN_DARK = (0.10, 0.08, 0.15)  # legs, ears and the tail tuft a step darker: the shaded underside
PINK = (0.78, 0.42, 0.42)  # the lower jaw, lips and belly: dusky pink, ramp 4
MOUTH = (0.48, 0.12, 0.14)  # inside the yawning mouth
DARK = (0.03, 0.025, 0.06)  # eyes and nostrils
TUSK = (0.80, 0.42, 0.42)  # the short canine tips show pinkish-ivory against the dark mouth
FOAM = (0.45, 0.95, 1.0)  # the ring of broken water: pale sky blue, cyan enough to snap to ramp 10, not 9's lavender
FOAM_DARK = (0.0, 0.06, 0.45)  # the deep water inside the ring, a navy shadow round the body: blue enough for ramp 10, not
# the skin's ramp 9 (the grey ramp 0 is not allowed in the water: the wet back snapped to the penguin's grey)

BODY_C = (4.0, 0, 21.0)
BODY_R = (32.0, 17.0, 15.0)
BELLY_C = (4.0, 0, 13.0)
BELLY_R = (27.0, 16.2, 8.0)  # the pink underside shows as a band along the lower flanks
HIPS = {"leg_fl": (-16.0, -9.0), "leg_fr": (-16.0, 9.0), "leg_hl": (21.0, -9.0), "leg_hr": (21.0, 9.0)}
LEG_TOP_Z = 12.0  # short: the belly hangs about 6 units off the ground
LEG_W = (10.0, 9.0)
WALK_SWING = 16.0  # diagonal pairs: fore-left with hind-right, fore-right with hind-left

HEAD_PIVOT = (-24.0, 0, 27.0)  # the neck: the head pitches about it
JAW_HINGE = (-4.0, 0, -4.0)  # head frame
EYE_TOP = 10.6  # head frame: the top of the eye bumps, the head's highest point bar the ears
SWIM_Z = -34.0  # the rig's depth while swimming: the crown of the back rides about 2 units out of the water
SWIM_HEAD_PITCH = 8.0  # nose up, so the nostrils come level with the eyes
GRAZE_DROP = 8.0  # the neck lowers this far at the bottom of the graze, so the lips reach the grass
YAWN = 32.0  # degrees the jaw drops at the top of the yawn
FOAM_CENTRE_X = -14.0  # the ring runs from in front of the muzzle to behind the rump
FOAM_R = (36.0, 14.5)  # encloses the muzzle's waterline too: a sliver of snout outside it is a sub-pixel
# lowest point that a calf's frames cannot draw (the waterline guard)
CALF_HEAD_SCALE = 1.2


def _build_body(rig, skin, skin_dark, pink):
    body = ellipsoid("body", BODY_R, BODY_C, skin, rig, segments=16, rings=9)
    ellipsoid("belly", BELLY_R, BELLY_C, pink, rig, segments=16, rings=8)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (*LEG_W, LEG_TOP_Z + 2.0), (0, 0, -(LEG_TOP_Z + 2.0) / 2 + 1.0), skin_dark, hip)
    tail = empty("tail", (35.5, 0, 25.0), rig)
    box("tail_mesh", (2.0, 4.0, 8.0), (0.8, 0, -4.0), skin, tail)
    box("tail_tuft", (2.4, 4.4, 2.4), (0.8, 0, -8.6), skin_dark, tail)
    return body


def _build_head(rig, skin, skin_dark, pink, mouth, dark, tusk):
    head = empty("head", HEAD_PIVOT, rig)
    ellipsoid("cranium", (11.0, 10.5, 9.0), (-4.0, 0, 1.0), skin, head, segments=14, rings=8)
    ellipsoid("muzzle", (9.5, 11.5, 6.0), (-15.0, 0, 0.0), skin, head, segments=14, rings=8)
    for sy in (-1, 1):
        ellipsoid(f"nostril_bump_{sy}", (2.6, 2.6, 2.2), (-20.0, sy * 4.2, 4.6), skin, head, segments=8, rings=5)
        box(f"nostril_{sy}", (1.4, 1.6, 0.8), (-20.6, sy * 4.2, 6.6), dark, head)
        ellipsoid(f"eye_bump_{sy}", (2.8, 2.8, 2.6), (-5.0, sy * 6.0, 8.0), skin, head, segments=8, rings=5)
        box(f"eye_{sy}", (1.6, 1.0, 1.4), (-7.0, sy * 7.6, 8.6), dark, head)
        ear = empty(f"ear_{sy}", (2.0, sy * 5.6, 9.5), head)
        ellipsoid(f"ear_{sy}_mesh", (1.3, 1.0, 2.2), (0, 0, 1.6), skin_dark, ear, segments=8, rings=4)
    jaw = empty("jaw", JAW_HINGE, head)
    ellipsoid("jaw_mesh", (11.5, 10.8, 4.6), (-9.0, 0, -1.2), pink, jaw, segments=14, rings=7)
    box("mouth_mesh", (14.0, 15.0, 1.6), (-9.5, 0, 2.6), mouth, jaw)  # hidden by the muzzle until the jaw drops
    for sy in (-1, 1):
        box(f"tusk_{sy}", (1.6, 1.6, 3.4), (-18.0, sy * 6.4, 3.6), tusk, jaw)


def _build_foam(root, foam, foam_dark):
    ripple = empty("ripple", (FOAM_CENTRE_X, 0, 0), root)
    ellipsoid("foam", (*FOAM_R, 0.5), (0, 0, 0), foam, ripple, segments=20, rings=4)
    ellipsoid("foam_inner", (FOAM_R[0] - 2.0, FOAM_R[1] - 1.4, 0.7), (0, 0, 0), foam_dark, ripple, segments=20, rings=4)


def build():
    skin, skin_dark = material("hip_skin", SKIN), material("hip_skin_dark", SKIN_DARK)
    pink, mouth = material("hip_pink", PINK), material("hip_mouth", MOUTH)
    dark, tusk = material("hip_dark", DARK), material("hip_tusk", TUSK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole hippo: lowered into the water to swim, at the origin on land
    _build_body(rig, skin, skin_dark, pink)
    _build_head(rig, skin, skin_dark, pink, mouth, dark, tusk)
    _build_foam(root, material("hip_foam", FOAM), material("hip_foam_dark", FOAM_DARK))


def juvenile(objs):
    """Calf proportions: a bigger head on the same legs, feet on the ground."""
    objs["head"].scale = (CALF_HEAD_SCALE,) * 3


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def _set_ears(objs, degrees):
    for sy in (-1, 1):
        objs[f"ear_{sy}"].rotation_euler = (sy * math.radians(degrees), 0.0, 0.0)


def _reset(objs):
    objs["rig"].location = (0, 0, 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
    objs["head"].location = HEAD_PIVOT
    objs["body"].scale = BODY_R
    for name in HIPS:
        set_pitch(objs[name], 0)
    for name in ("head", "jaw", "tail"):
        set_pitch(objs[name], 0)
    _set_ears(objs, 0)


def pose_swim(objs, t):
    """Low in the water: eyes, ears, nostrils and a hump of back out; the body bobs and the foam breathes."""
    set_visible(objs, "ripple", True)
    objs["rig"].location = (0, 0, SWIM_Z + 0.4 * math.sin(t))
    grown = objs["head"].scale[2] - 1.0  # 0 for an adult, 0.2 for a calf: its bigger head is carried no higher
    objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - grown * EYE_TOP)
    set_pitch(objs["head"], SWIM_HEAD_PITCH + 2.0 * math.sin(t + math.pi / 2))
    _set_ears(objs, 12.0 * max(0.0, math.sin(2 * t)))  # a flick to shake off the water
    for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
        set_pitch(objs[name], sign * WALK_SWING * math.sin(t))  # under the water, cut away; kept for the truth
    swell = 0.5 + 0.5 * math.sin(t)  # the ring breathes out from its rest size, never in past it
    objs["ripple"].scale = (1.0 + 0.06 * swell, 1.0 + 0.10 * swell, 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walk":
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * WALK_SWING * math.sin(t))
        set_pitch(objs["head"], 2.0 * math.sin(2 * t))
        set_pitch(objs["tail"], 10.0 * math.sin(t))
    elif animation == "idle":
        # the yawn: the head tips up as the jaw drops wide, the ears flick, then it all closes again
        gape = 0.5 - 0.5 * math.cos(t)
        set_pitch(objs["head"], 10.0 * gape)
        set_pitch(objs["jaw"], -YAWN * gape)
        _set_ears(objs, 15.0 * gape)
        objs["body"].scale = (BODY_R[0], BODY_R[1], BODY_R[2] * (1.0 + 0.02 * gape))
    elif animation == "eat":
        # graze: the head drops to the grass and the lips crop it, then it lifts a little to chew
        reach = 0.5 - 0.5 * math.cos(t)
        objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - GRAZE_DROP * reach)  # the short neck stoops
        set_pitch(objs["head"], -(18.0 + 16.0 * reach))
        set_pitch(objs["jaw"], -6.0 * abs(math.sin(2 * t)))
    elif animation == "swim":
        pose_swim(objs, t)
    else:
        raise KeyError(animation)
