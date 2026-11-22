"""Polar bear (Art-polar_bear, round 2 species, D-3654, D-3660): a big, long-bodied bear in one cream-white coat, the
rump carried a little higher than the shoulders, thick pillar legs on broad paws, and the long neck reaching forward
to a small, narrow head with a straight muzzle, a black nose, black eyes and small round ears. The long neck and the
small low head are what tell it from the other big animals at native pixels; the coat is what tells it from the
elephant (grey) and the lion (tawny). Faces -x (engine direction 0). Authored in game units. Overall length ~50 units
(nose to rump), shoulder ~26, rump ~28. At modelScale 0.33 (the lion's is 0.3) its opaque top is 12.6 against the
lion's 11.6 (mane included) and it is longer and much bulkier, as a male polar bear is beside a lion.

Colour: the coat is white whose sides quantise to ramp 0's pale cool greys, with a cream cap along the top of the
back, shoulders, rump, neck and head (ramp 17's palest shades), so the bear reads as a cream-white animal in cold
light instead of a yellow blob or a flat white shape; the belly, the throat and the inner legs carry a darker cool
shade as their own material, so the shadow holds in every view whatever the studio light does. A warmer coat let
its mid-tones fall into ramp 17's beiges, which read as dirt and put the bear within dE 9 of a meerkat pup.

Swim (D-3660): the bear swims low, the way it does in a pool: only the crown of the back and rump, the top of the
long neck and the head (eyes, ears, black nose) clear the surface. render_sprites cuts every mesh at z = 0, so the
legs and the body below the back are gone. The forepaws paddle under the water (cut away), the body bobs, the head
nods with the strokes, and a ring of foam, sized to the long body, breathes with them. The foam is drawn in pale
water blue (ramp 10), not white: a white ring round a white bear would swallow it."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.96, 0.95, 0.90)  # white: the coat's sides quantise to ramp 0's pale cool greys
CREAM = (0.99, 0.95, 0.80)  # the sunlit top of the back, neck and head: ramp 17's palest shades
SHADE = (0.50, 0.60, 0.64)  # cool grey: belly, throat and inner flanks (ramp 0), the cold shadow of a white coat
DARK = (0.03, 0.03, 0.04)  # nose, eyes, the lips' line
FOAM = (0.56, 0.86, 1.0)  # broken water, pale blue (ramp 10) so it never merges with the white coat
FOAM_DARK = (0.30, 0.58, 0.92)  # the wake's shaded inner edge
BODY_C = (1.0, 0, 18.6)
BODY_R = (17.0, 8.2, 8.4)
LEG_TOP_Z = 15.0
LEG_W = (6.4, 5.4)
HIPS = {"leg_fl": (-10.0, -3.6), "leg_fr": (-10.0, 3.6), "leg_hl": (12.0, -3.6), "leg_hr": (12.0, 3.6)}
NECK_PIVOT = (-13.0, 0, 21.0)
NECK_C = (-5.0, 0, -0.5)  # relative to the neck pivot: the long neck reaching forward and a little down
HEAD = (-10.5, 0, -1.6)  # relative to the neck pivot
SWIM_Z = -25.2  # the rig's depth while swimming: the crown of the back rides ~2 units out of the water
SWIM_PITCH = 6.0  # chest up, rump down: the head and shoulders ride highest, as a swimming bear's do
SWIM_NECK_LIFT = 4.4  # the neck is carried higher under the water, so the head rides out of it
SWIM_NECK_PITCH = 12.0  # nose up a little
HEAD_TOP = 6.0  # the ears' tips above the head centre: a cub's bigger head is lifted less by its extra size
FOAM_CENTRE_X = -5.0  # the visible bear is the head, neck and back: the ring centres on them


def build():
    coat, shade, dark = material("pb_coat", COAT), material("pb_shade", SHADE), material("pb_dark", DARK)
    cream = material("pb_cream", CREAM)
    foam, foam_dark = material("pb_foam", FOAM), material("pb_foam_dark", FOAM_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole bear: lowered into the water to swim, at the origin on land
    body = ellipsoid("body", BODY_R, BODY_C, coat, rig, segments=14, rings=8)
    # the cool underside rides on the body, so the idle breathing scales it with it
    ellipsoid("belly", (0.82, 0.86, 0.42), (0.0, 0, -0.62), shade, body, segments=12, rings=5)
    ellipsoid("back_cap", (0.88, 0.74, 0.4), (0.0, 0, 0.66), cream, body, segments=12, rings=5)
    ellipsoid("shoulders", (8.0, 7.4, 8.4), (-9.0, 0, 18.0), coat, rig, segments=12, rings=7)
    ellipsoid("rump", (8.4, 7.6, 8.8), (11.0, 0, 19.6), coat, rig, segments=12, rings=7)
    ellipsoid("shoulder_cap", (7.0, 5.6, 3.2), (-9.0, 0, 23.6), cream, rig, segments=10, rings=5)
    ellipsoid("rump_cap", (7.4, 5.8, 3.2), (11.0, 0, 25.5), cream, rig, segments=10, rings=5)
    ellipsoid("tail", (2.2, 1.8, 1.8), (19.0, 0, 22.0), coat, rig, segments=8, rings=4)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (LEG_W[0], LEG_W[1], LEG_TOP_Z - 1.0), (0, 0, -(LEG_TOP_Z - 1.0) / 2), coat, hip)
        box(name + "_inner", (LEG_W[0] - 0.6, 0.6, LEG_TOP_Z - 5.0), (0, -hy / abs(hy) * (LEG_W[1] / 2 - 0.2),
                                                                         -(LEG_TOP_Z - 5.0) / 2 - 1.0), shade, hip)
        box(name + "_paw", (7.0, 5.8, 2.2), (-0.6, 0, -LEG_TOP_Z + 1.0), coat, hip)
    neck = empty("neck", NECK_PIVOT, rig)
    ellipsoid("neck_mesh", (8.0, 4.8, 5.4), NECK_C, coat, neck, segments=12, rings=6)
    ellipsoid("neck_cap", (7.2, 3.8, 2.6), (NECK_C[0], 0, NECK_C[2] + 3.0), cream, neck, segments=10, rings=4)
    ellipsoid("throat", (6.0, 3.6, 2.6), (NECK_C[0] - 1.0, 0, NECK_C[2] - 2.8), shade, neck, segments=10, rings=4)
    head = empty("head", HEAD, neck)
    ellipsoid("head_mesh", (4.4, 3.4, 3.4), (0.0, 0, 0.4), coat, head, segments=10, rings=6)
    ellipsoid("head_cap", (3.6, 2.4, 1.6), (0.0, 0, 2.6), cream, head, segments=8, rings=4)
    box("muzzle", (4.8, 3.0, 2.8), (-4.6, 0, -0.6), coat, head)
    box("nose", (1.2, 2.2, 1.6), (-7.2, 0, -0.1), dark, head)
    box("mouth", (3.0, 2.6, 0.5), (-5.2, 0, -1.9), dark, head)
    for sy in (-1, 1):
        box(f"eye_{sy}", (1.0, 0.8, 1.0), (-2.2, sy * 2.6, 1.4), dark, head)
        ellipsoid(f"ear_{sy}", (1.0, 1.0, 1.1), (1.8, sy * 2.4, 3.2), coat, head, segments=8, rings=4)
    ripple = empty("ripple", (FOAM_CENTRE_X, 0, 0), root)
    ellipsoid("foam", (24.0, 10.8, 0.5), (0, 0, 0), foam, ripple, segments=18, rings=4)
    ellipsoid("foam_inner", (22.4, 9.6, 0.7), (0, 0, 0), foam_dark, ripple, segments=18, rings=4)


def juvenile(objs):
    """Cub proportions (D-2007): a bigger head on the same legs; feet stay on the ground."""
    objs["head"].scale = (1.35, 1.35, 1.35)


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def reset(objs):
    objs["rig"].location = (0, 0, 0)
    set_pitch(objs["rig"], 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
    for name in HIPS:
        set_pitch(objs[name], 0)
    objs["neck"].location = NECK_PIVOT
    set_pitch(objs["neck"], 0)
    set_pitch(objs["head"], 0)
    objs["body"].scale = BODY_R


def pose_swim(objs, t):
    """Low in the water, paddling: the body bobs, the head nods with the strokes, the foam breathes."""
    set_visible(objs, "ripple", True)
    objs["rig"].location = (0, 0, SWIM_Z + 0.4 * math.sin(t))
    set_pitch(objs["rig"], SWIM_PITCH)
    grown = objs["head"].scale[2] - 1.0  # 0 for an adult, 0.35 for a cub
    neck = objs["neck"]
    neck.location = (NECK_PIVOT[0], 0, NECK_PIVOT[2] + SWIM_NECK_LIFT - grown * HEAD_TOP)
    set_pitch(neck, SWIM_NECK_PITCH + 3.0 * math.sin(t + math.pi / 2))
    for name, sign in (("leg_fl", 1), ("leg_fr", -1)):
        set_pitch(objs[name], sign * 40.0 * math.sin(t))  # the forepaws paddle, under the water and cut away
    for name in ("leg_hl", "leg_hr"):
        set_pitch(objs[name], -50.0)  # the hind legs trail
    objs["ripple"].scale = (1.0 + 0.04 * math.sin(t), 1.0 + 0.08 * math.sin(t), 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs)
    neck, body = objs["neck"], objs["body"]
    if animation == "walk":
        swing = 28.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(neck, -4.0 + 4.0 * math.sin(2 * t))  # the low head swings with the lumbering gait
    elif animation == "idle":
        breathe = 1.0 + 0.03 * math.sin(t)
        body.scale = (BODY_R[0], BODY_R[1], BODY_R[2] * breathe)
        set_pitch(neck, 6.0 * math.sin(t))  # lifts the nose to the wind and lowers it
    elif animation == "eat":
        # head down to the ration on the ground, tearing: the neck dips and tugs between 30 and 44 degrees
        set_pitch(neck, -(37.0 - 7.0 * math.cos(t)))
    elif animation == "swim":
        pose_swim(objs, t)
    else:
        raise KeyError(animation)
