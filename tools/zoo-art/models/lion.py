"""African lion (A-lion, new species 2026-11-21): a long, low tawny cat with a deep chest, heavy forequarters and a
level back; the adult male wears a big dark-brown mane that rings the head and runs down the chest, a pale cream
muzzle with a dark nose, and a long thin tail ending in a dark tuft. The mane and the tuft are what separate it from
a big dog at native pixels: at 0.3 one px is about 3.3 units, so the mane is a 5 px dark disc around a 2 px pale
muzzle, and the tuft a dark pixel off the rump. Faces -x (engine direction 0). Authored in game units. Overall
length ~40 units without the tail, shoulder ~22, mane top ~31.

The coat is saturated tawny gold so it quantises to the khaki-tawny ramp (2), clear of the capybara's reddish-brown
(8) and the kangaroo's red-brown; the mane, tuft and nose sit on the dark end of ramps 2 and 17."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.78, 0.55, 0.22)
CREAM = (0.95, 0.86, 0.64)  # muzzle, chin and belly
MANE = (0.22, 0.11, 0.03)
DARK = (0.06, 0.04, 0.02)  # nose, tail tuft, ear backs
BODY_C = (1.5, 0, 17.0)
BODY_R = (14.0, 5.6, 5.6)
LEG_TOP_Z = 14.0
HIPS = {"leg_fl": (-9.0, -3.0), "leg_fr": (-9.0, 3.0), "leg_hl": (11.0, -3.0), "leg_hr": (11.0, 3.0)}
NECK_PIVOT = (-11.0, 0, 20.0)
HEAD = (-7.5, 0, 3.0)  # relative to the neck pivot: far enough forward that the face clears the mane
MANE_R = (5.5, 7.0, 8.0)
MANE_C = (-2.0, 0, 3.0)  # relative to the neck pivot: a ruff around the head and down the throat
TAIL_ROOT = (15.0, 0, 19.0)
TAIL_LEN = 15.0
TAIL_THICK = 2.0  # units; at 0.3 about 0.6 world units, so the side views keep the tail joined to its tuft
TAIL_DROOP = 55.0  # degrees below level: the tail hangs in a low curve
CUB_MANE_SHARE = 0.02  # a cub has no mane: shrunk to a speck inside the head
CUB_TAIL_THICK = 3.2  # units; at the cub's 0.19 about 0.6 world units, so the projected tail stays a pixel wide
CUB_TUFT_R = (3.2, 3.0, 3.0)


def build():
    coat, cream = material("lion_coat", COAT), material("lion_cream", CREAM)
    mane, dark = material("lion_mane", MANE), material("lion_dark", DARK)
    root = model_root()
    body = ellipsoid("body", BODY_R, BODY_C, coat, root, segments=12, rings=7)
    # pale belly on the body, so the idle breathing scales it with it
    ellipsoid("belly", (0.75, 0.82, 0.4), (0.0, 0, -0.66), cream, body, segments=10, rings=5)
    ellipsoid("chest", (6.0, 5.8, 7.0), (-8.0, 0, 17.5), coat, root, segments=10, rings=6)
    ellipsoid("haunch", (6.0, 5.8, 6.4), (10.0, 0, 17.5), coat, root, segments=10, rings=6)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (3.4, 3.0, LEG_TOP_Z - 1.5), (0, 0, -(LEG_TOP_Z - 1.5) / 2), coat, hip)
        box(name + "_paw", (4.2, 3.4, 1.5), (-0.6, 0, -LEG_TOP_Z + 0.75), coat, hip)
    neck = empty("neck", NECK_PIVOT, root)
    ellipsoid("mane", MANE_R, MANE_C, mane, neck, segments=12, rings=7)
    head = empty("head", HEAD, neck)
    box("head_mesh", (6.0, 5.2, 5.4), (0.0, 0, 0.0), coat, head)
    box("muzzle", (3.6, 3.6, 3.2), (-4.2, 0, -0.9), cream, head)
    box("nose", (1.0, 2.0, 1.4), (-6.2, 0, -0.1), dark, head)
    for sy in (-1, 1):
        ellipsoid(f"ear_{sy}", (1.0, 1.0, 1.2), (1.2, sy * 2.2, 3.2), dark, head, segments=8, rings=4)
    tail = empty("tail", TAIL_ROOT, root)
    box("tail_mesh", (TAIL_LEN, TAIL_THICK, TAIL_THICK), (TAIL_LEN / 2, 0, 0), coat, tail)
    ellipsoid("tail_tuft", (2.2, 1.6, 1.6), (TAIL_LEN + 1.2, 0, 0), dark, tail, segments=8, rings=4)


def juvenile(objs):
    """Cub proportions (D-2007): no mane, a bigger head on the same legs; feet stay on the ground. The tail and tuft
    are thickened so they stay at least a pixel wide at cub size instead of thinning to sub-pixel slivers."""
    objs["mane"].scale = tuple(r * CUB_MANE_SHARE for r in MANE_R)
    objs["head"].scale = (1.3, 1.3, 1.3)
    objs["tail_mesh"].scale = (TAIL_LEN, CUB_TAIL_THICK, CUB_TAIL_THICK)
    objs["tail_tuft"].scale = CUB_TUFT_R


def _tail_pitch(degrees_below):
    # set_pitch rotates about y: a positive angle takes +x toward -z, so the +x tail's tip drops by that many degrees
    return degrees_below


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck, body, tail = objs["neck"], objs["body"], objs["tail"]
    for name in HIPS:
        set_pitch(objs[name], 0)
    set_pitch(neck, 0)
    neck.location = NECK_PIVOT
    body.scale = BODY_R
    set_pitch(tail, _tail_pitch(TAIL_DROOP))
    if animation == "walk":
        swing = 24.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(neck, 3.0 * math.sin(2 * t))
        set_pitch(tail, _tail_pitch(TAIL_DROOP - 6.0 * math.sin(t)))
    elif animation == "idle":
        breathe = 1.0 + 0.03 * math.sin(t)
        body.scale = (BODY_R[0], BODY_R[1], BODY_R[2] * breathe)
        set_pitch(neck, 3.0 * math.sin(t))
        set_pitch(tail, _tail_pitch(TAIL_DROOP - 12.0 * math.sin(t)))  # the tuft flicks
    elif animation == "eat":
        # head down to a carcass on the ground, tearing: the neck dips and tugs between 30 and 44 degrees
        set_pitch(neck, -(37.0 - 7.0 * math.cos(t)))
    else:
        raise KeyError(animation)
