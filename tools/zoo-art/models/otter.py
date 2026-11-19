"""Asian small-clawed otter (M21b, D-3118): a long, low body in dark chocolate brown with a cream throat, cheeks and
chin, a broad flat head with small round ears and a dark nose, short dark legs, and a thick tail that tapers to a point.
Faces -x. About 28 units nose to tail tip, 10 high on all fours. The idle pose sits up on the haunches with the tail
flat behind (the alert otter), which also gives the readability frame its height; eat crouches and nibbles from the
forepaws.

Swim (M21b, D-3117): the whole animal lies in the water with its back, head and the root of the tail above the
surface; render_sprites cuts every mesh at z = 0, so only that shows, inside a ring of pale foam that sits on the
surface. The eight-frame cycle paddles for five frames, then dives (head down, back arched, the tail flicks up) and
comes up again, so a swimming otter visibly dives without leaving its tile. Everything below the surface is cut, so
the legs are hidden while it swims."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.3, 0.155, 0.06)  # dark chocolate: quantises to the brown ramp, well darker than the capybara's coat
COAT_DARK = (0.05, 0.03, 0.015)  # legs, tail tip and the back line
CREAM = (0.95, 0.84, 0.62)  # throat, cheeks and chin
NOSE = (0.03, 0.02, 0.015)
FOAM = (0.86, 0.94, 0.98)  # the ring of broken water round a swimmer
FOAM_DARK = (0.52, 0.72, 0.84)  # the wake's shaded inner edge

HIP = (5.0, 0.0, 4.0)  # the torso pivots here when it sits up
LEG_TOP_Z = 3.6
FORE = {"leg_fl": (-6.0, -2.6), "leg_fr": (-6.0, 2.6)}
HIND = {"leg_hl": (4.5, -2.8), "leg_hr": (4.5, 2.8)}
TAIL_BASE = (9.0, 0.0, 4.2)
SWIM_Z = -5.0  # the body's resting depth: the back rides about 3.5 units out of the water
DIVE_FRAMES = (5, 6, 7)


def build():
    coat, dark, cream = material("ot_coat", COAT), material("ot_dark", COAT_DARK), material("ot_cream", CREAM)
    nose = material("ot_nose", NOSE)
    foam, foam_dark = material("ot_foam", FOAM), material("ot_foam_dark", FOAM_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole otter: lowered and pitched for swimming
    torso = empty("torso", HIP, rig)
    ellipsoid("body", (8.6, 4.4, 3.8), (-4.4, 0, 2.0), coat, torso, segments=12, rings=7)
    ellipsoid("back_line", (6.4, 2.0, 1.0), (-3.6, 0, 5.0), dark, torso, segments=10, rings=4)
    ellipsoid("chest", (6.4, 3.7, 2.9), (-8.6, 0, 0.9), cream, torso, segments=10, rings=5)  # a bib: neck to belly
    neck = empty("head", (-12.4, 0, 3.2), torso)
    ellipsoid("head_mesh", (3.8, 3.4, 3.0), (-1.4, 0, 0.6), coat, neck, segments=10, rings=6)
    ellipsoid("cheeks", (3.0, 3.5, 2.0), (-2.6, 0, -0.4), cream, neck, segments=8, rings=5)
    box("nose", (1.2, 1.8, 1.2), (-5.4, 0, 0.6), nose, neck)
    for sy in (-1, 1):
        box(f"eye_{sy}", (1.0, 0.8, 1.0), (-3.2, sy * 2.2, 1.9), nose, neck)
        ellipsoid(f"ear_{sy}", (1.0, 0.8, 1.0), (-0.4, sy * 2.8, 2.8), dark, neck, segments=6, rings=4)
    for name, (hx, hy) in FORE.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (2.2, 2.0, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, hip)
    for name, (hx, hy) in HIND.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (2.6, 2.0, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, hip)
    tail = empty("tail", TAIL_BASE, rig)
    # boxes, not ellipsoids: a pointed tip projects to a sub-pixel sliver the raster drops (verify_sprites, 1 px)
    box("tail_root", (6.4, 3.8, 3.0), (2.8, 0, -0.6), coat, tail)
    tip = empty("tail_tip", (5.8, 0, -0.9), tail)
    box("tail_tip_mesh", (4.6, 2.6, 2.0), (2.2, 0, -0.1), dark, tip)
    ripple = empty("ripple", (0, 0, 0), root)
    ellipsoid("foam", (14.5, 6.4, 0.5), (0.0, 0, 0), foam, ripple, segments=16, rings=4)
    ellipsoid("foam_inner", (13.2, 5.6, 0.7), (0.0, 0, 0), foam_dark, ripple, segments=16, rings=4)


def juvenile(objs):
    """Pup proportions (D-2007): a bigger head and a shorter tail; feet stay on the ground."""
    objs["head"].scale = (1.25, 1.25, 1.25)
    objs["tail_tip"].scale = (0.7, 1.0, 1.0)


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def reset(objs):
    objs["rig"].location = (0, 0, 0)
    set_pitch(objs["rig"], 0)
    objs["torso"].location = HIP
    set_pitch(objs["torso"], 0)
    set_pitch(objs["head"], 0)
    set_pitch(objs["tail"], 0)
    set_pitch(objs["tail_tip"], 0)
    for name in list(FORE) + list(HIND):
        set_pitch(objs[name], 0)
    objs["ripple"].scale = (1, 1, 1)
    for name in ("leg_fl", "leg_fr", "leg_hl", "leg_hr"):
        set_visible(objs, name, True)
    set_visible(objs, "ripple", False)


def pose_walk(objs, t):
    """A bounding lope: the legs swing in diagonal pairs and the back flexes."""
    swing = 30.0 * math.sin(t)
    for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
        set_pitch(objs[name], sign * swing)
    set_pitch(objs["torso"], 2.5 * math.sin(2 * t))
    set_pitch(objs["head"], -2.0 * math.sin(2 * t))
    set_pitch(objs["tail"], 6.0 * math.sin(t))


def pose_idle(objs, t):
    """Sits up on the haunches, forepaws tucked, head turning a little; the tail lies flat behind."""
    set_pitch(objs["torso"], 62.0)
    set_pitch(objs["head"], -58.0 + 4.0 * math.sin(t))
    for name in FORE:
        set_pitch(objs[name], 0)
        set_visible(objs, name, False)  # tucked against the chest
    set_pitch(objs["tail"], -4.0)


def pose_eat(objs, t):
    """Crouched, head down to the forepaws, chewing."""
    set_pitch(objs["torso"], 8.0)
    set_pitch(objs["head"], -(30.0 - 10.0 * math.cos(t)))
    for name in FORE:
        set_pitch(objs[name], 35.0)


def pose_swim(objs, frame, frames):
    """Paddles on the surface, then dives and resurfaces (DIVE_FRAMES); the foam ring breathes with the strokes."""
    t = 2 * math.pi * frame / frames
    rig = objs["rig"]
    set_visible(objs, "ripple", True)
    for name in list(FORE) + list(HIND):
        set_pitch(objs[name], 40.0 * math.sin(t + (0 if name in ("leg_fl", "leg_hr") else math.pi)))
    if frame in DIVE_FRAMES:
        k = DIVE_FRAMES.index(frame)
        dip = (0.6, 1.0, 0.5)[k]
        rig.location = (-1.0 * dip, 0, SWIM_Z - 0.6 * dip)
        set_pitch(rig, -14.0 * dip)  # head down
        set_pitch(objs["head"], -18.0 * dip)
        set_pitch(objs["tail"], -32.0 * dip)  # the tail comes up as the back rolls under
        objs["ripple"].scale = (1.0 + 0.12 * dip, 1.0 + 0.2 * dip, 1.0)
    else:
        bob = 0.35 * math.sin(2 * t)
        rig.location = (0, 0, SWIM_Z + bob)
        set_pitch(rig, 0)
        set_pitch(objs["head"], 10.0)  # head held up out of the water
        set_pitch(objs["tail"], -2.0)
        objs["ripple"].scale = (1.0 + 0.04 * math.sin(t), 1.0 + 0.06 * math.sin(t), 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs)
    if animation == "walk":
        pose_walk(objs, t)
    elif animation == "idle":
        pose_idle(objs, t)
    elif animation == "eat":
        pose_eat(objs, t)
    elif animation == "swim":
        pose_swim(objs, frame, frames)
    else:
        raise KeyError(animation)
