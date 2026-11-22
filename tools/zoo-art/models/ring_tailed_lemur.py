"""Ring-tailed lemur (new species, A-sp): a slim grey quadruped with a pale belly and limbs, a white face with a dark
muzzle and dark eye patches, and a long tail of alternating white and black rings that it holds up in a question mark
while it walks and stands. Faces -x. About 25 units nose to rump and 11 at the shoulder; the tail adds about 30 units
of height, so the raised tail is the tallest and most legible part of the sprite at every zoom.

Each ring is one 4.2-unit tail segment, so at the adult modelScale (0.32) a ring is about 1.3 px: the bands stay
separate pixels at zoom 0. The tail is a chain of segments (each a child of the one before), so a pose bends it by
giving every joint an angle relative to its parent.

The idle pose stands on all fours with the tail up, the head looking from side to side (the readability frame is the
whole lemur, tail and face included). Eat sits on the haunches with the tail curled up behind, a hand lifting food to
the mouth and the head dipping to meet it: lemurs eat sitting and holding their food."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

# light grey (ramp 0): the colour that sets the lemur apart from the sand meerkat and the brown capybara
COAT = (0.6, 0.62, 0.62)
SADDLE = (0.52, 0.46, 0.38)  # the brownish-grey back (ramp 17)
PALE = (0.86, 0.85, 0.82)  # belly and inner limbs
WHITE = (0.97, 0.97, 0.95)  # face and the white tail rings
# muzzle, eye patches and the black tail rings; tinted toward ramp 0's teal black and kept off pure black, so a face in
# full shadow never snaps to ramp 17's dark brown (rampAllowlist [0, 17])
DARK = (0.05, 0.085, 0.085)
HANDS = (0.16, 0.16, 0.17)

HIP = (7.0, 0.0, 10.0)  # pivot of the torso (the hind hips)
HIND = {"leg_hl": -2.6, "leg_hr": 2.6}
FORE = {"arm_l": -2.4, "arm_r": 2.4}
SHOULDER = (-13.0, -1.0)  # torso-local x, z of the front legs; they reach the ground when the torso is level
HIND_LEN = HIP[2]
FORE_LEN = HIP[2] + SHOULDER[1]
TAIL_BASE = (4.0, 0.0, 1.0)  # torso-local
TAIL_SEG = 4.2
TAIL_THICK = 3.4
TAIL_RINGS = 8  # white, black, ... from the root; the tip is black
# world pitch of each tail segment (negative lifts it): up from the rump into a question mark whose hook bends back
TAIL_UP = (-30.0, -50.0, -68.0, -82.0, -88.0, -80.0, -66.0, -52.0)
# sitting: along the ground behind the rump, then up and over
TAIL_SIT = (-4.0, -18.0, -42.0, -66.0, -82.0, -86.0, -74.0, -58.0)
SIT_PITCH = 55.0
SIT_TORSO_Z = 4.9
SIT_HIND = (7.0, 2.3)  # hip x, z of the folded hind legs
SIT_HIND_PITCH = 85.0


def tail_name(i):
    return f"tail_{i}"


def build():
    coat, saddle, pale = material("lm_coat", COAT), material("lm_saddle", SADDLE), material("lm_pale", PALE)
    white, dark, hands = material("lm_white", WHITE), material("lm_dark", DARK), material("lm_hands", HANDS)
    root = model_root()
    torso = empty("torso", HIP, root)
    ellipsoid("body", (10.0, 4.4, 4.4), (-6.0, 0, 0.0), coat, torso, segments=12, rings=7)
    ellipsoid("saddle", (7.0, 3.3, 1.6), (-4.0, 0, 3.2), saddle, torso, segments=10, rings=4)
    ellipsoid("belly", (8.0, 3.4, 2.6), (-6.5, 0, -1.9), pale, torso, segments=10, rings=5)
    head = empty("head", (-17.5, 0, 3.0), torso)
    ellipsoid("head_mesh", (3.8, 3.2, 3.0), (-1.4, 0, 0.6), white, head, segments=10, rings=6)
    ellipsoid("crown", (2.6, 2.6, 1.2), (-0.4, 0, 3.0), coat, head, segments=8, rings=4)
    box("muzzle", (3.4, 1.9, 1.9), (-5.2, 0, -0.3), dark, head)
    for sy in (-1, 1):
        box(f"eye_patch_{sy}", (2.4, 1.0, 2.0), (-3.0, sy * 2.6, 1.0), dark, head)
        box(f"ear_{sy}", (1.2, 1.0, 2.0), (0.6, sy * 2.4, 3.4), white, head)
    for name, sy in FORE.items():
        arm = empty(name, (SHOULDER[0], sy, SHOULDER[1]), torso)
        box(name + "_mesh", (2.6, 2.0, FORE_LEN), (0, 0, -FORE_LEN / 2), pale, arm)
        box(name + "_hand", (2.8, 1.8, 0.9), (-0.4, 0, -FORE_LEN + 0.45), hands, arm)
    for name, sy in HIND.items():
        leg = empty(name, (HIP[0], sy, HIP[2]), root)
        box(name + "_mesh", (3.2, 2.2, HIND_LEN), (0, 0, -HIND_LEN / 2), coat, leg)
        box(name + "_foot", (3.6, 2.0, 0.9), (-0.8, 0, -HIND_LEN + 0.45), hands, leg)
    parent = empty(tail_name(0), TAIL_BASE, torso)
    for i in range(TAIL_RINGS):
        ring = dark if i % 2 else white
        # each ring overlaps the next by a little so a bend never opens a gap between them
        box(f"ring_{i}", (TAIL_SEG + 0.4, TAIL_THICK, TAIL_THICK), (TAIL_SEG / 2, 0, 0), ring, parent)
        if i + 1 < TAIL_RINGS:
            parent = empty(tail_name(i + 1), (TAIL_SEG, 0, 0), parent)


def juvenile(objs):
    """Infant proportions (D-2007): a bigger head on the same legs, so the face reads; the tail keeps all its rings."""
    objs["head"].scale = (1.3, 1.3, 1.3)


def set_tail(objs, world_pitches, torso_pitch, sway=0.0):
    """Pitch each tail segment so the chain has `world_pitches` (one per segment) under a torso pitched by
    `torso_pitch`; `sway` adds to the last three joints (the tip)."""
    previous = torso_pitch
    for i, pitch in enumerate(world_pitches):
        extra = sway if i >= len(world_pitches) - 3 else 0.0
        set_pitch(objs[tail_name(i)], pitch - previous + extra)
        previous = pitch


def reset(objs):
    objs["torso"].location = HIP
    for name in ("torso", "head", *FORE, *HIND):
        set_pitch(objs[name], 0)
    for name, sy in HIND.items():
        objs[name].location = (HIP[0], sy, HIP[2])


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs)
    if animation == "walk":
        swing = 26.0 * math.sin(t)
        for name, sign in (("arm_l", 1), ("leg_hr", 1), ("arm_r", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(objs["head"], 3.0 * math.sin(2 * t))
        set_tail(objs, TAIL_UP, 0.0, sway=4.0 * math.sin(t))
    elif animation == "idle":
        # standing, tail up; the head looks one way and then the other, the tail tip flicks
        objs["head"].rotation_euler = (0.0, 0.0, math.radians(24.0 * math.sin(t)))
        set_tail(objs, TAIL_UP, 0.0, sway=3.0 * math.sin(t))
    elif animation == "eat":
        sit(objs)
        lift = 0.5 - 0.5 * math.cos(t)  # 0 at rest, 1 with the food at the mouth
        set_pitch(objs["arm_r"], -SIT_PITCH + 20.0 + 70.0 * lift)
        set_pitch(objs["head"], -SIT_PITCH + 10.0 - 25.0 * lift)
    else:
        raise KeyError(animation)


def sit(objs):
    """On the haunches: torso raised, hind legs folded forward along the ground, hands resting on the knees."""
    torso = objs["torso"]
    set_pitch(torso, SIT_PITCH)
    torso.location = (HIP[0], 0.0, SIT_TORSO_Z)
    for name, sy in HIND.items():
        objs[name].location = (SIT_HIND[0], sy, SIT_HIND[1])
        set_pitch(objs[name], SIT_HIND_PITCH)
    for name in FORE:
        set_pitch(objs[name], -SIT_PITCH + 20.0)
    set_pitch(objs["head"], -SIT_PITCH + 10.0)
    set_tail(objs, TAIL_SIT, SIT_PITCH)
