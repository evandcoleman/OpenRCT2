"""Bengal tiger (Art-tiger, round 2, D-3654): a long, low, heavy cat in saturated orange with black stripes that run
from the spine down the flanks, a white belly, a round head with white cheeks and muzzle and a dark nose, small round
dark ears, and a long tail ringed black to a black tip. The stripes and the white face are what separate it from the
lion and the red panda at native pixels: at 0.45 one px is about 2.2 units, so a stripe is a 4-unit dark band (a
pixel or two) with about two pixels of orange between bands, and the white cheeks flare a pixel either side of the muzzle.
Faces -x (engine direction 0). Authored in game units. Overall length ~44 units without the tail, shoulder ~23.

Scale (D-1601, guest 18 px ~ 1.7 m): modelScale 0.45 puts the shoulder at about 10 world units (~1.0 m) and nose to
rump at about 20 (~1.9 m), so the tiger stands a little over half a guest's height and is longer than a guest is tall;
the lion (0.3) reads dog-sized beside it, which is the lion's problem, not the tiger's.

The coat quantises to the orange ramp (14); the stripes, nose and ear backs to the dark end of ramp 17 and the face and
belly to its pale end. The red panda shares ramp 14 but is half the size, with a dark belly and banded tail.

Swim (D-3660, as the capybara's D-3610): a tiger swims with its head held up and its back awash. The rig sinks so the
crown of the back (with its stripes) rides about 3.5 units out of the water and the head, lifted on the neck, shows
the white face, nose and ears; render_sprites cuts every mesh at z = 0. A ring of pale foam, sized to the long body,
lies on the surface. The eight-frame cycle is a strong paddle: the body bobs, the head nods on the strokes and the
foam breathes with them. The land frames are unchanged: the rig empty sits at the origin for them."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.92, 0.40, 0.05)
STRIPE = (0.03, 0.02, 0.012)  # stripes, nose, ear backs, tail rings and tip
WHITE = (0.97, 0.94, 0.86)  # cheeks, muzzle, chin, belly
FOAM = (0.86, 0.94, 0.98)  # the ring of broken water round a swimmer, as the capybara's, otter's and penguin's
FOAM_DARK = (0.52, 0.72, 0.84)  # the wake's shaded inner edge
BODY_C = (2.0, 0, 16.5)
BODY_R = (15.0, 5.8, 5.6)
CHEST_C, CHEST_R = (-8.5, 0, 16.5), (6.5, 6.0, 6.4)
HAUNCH_C, HAUNCH_R = (11.0, 0, 17.0), (6.5, 6.0, 6.2)
LEG_TOP_Z = 13.5
HIPS = {"leg_fl": (-9.5, -3.1), "leg_fr": (-9.5, 3.1), "leg_hl": (11.5, -3.1), "leg_hr": (11.5, 3.1)}
NECK_PIVOT = (-13.0, 0, 19.5)
HEAD = (-5.0, 0, 2.0)  # relative to the neck pivot
TAIL_ROOT = (16.5, 0, 19.0)
TAIL_LEN = 18.0
TAIL_THICK = 2.6  # units; at 0.45 about 1.2 world units, so the tail and its rings stay joined
TAIL_DROOP = 50.0  # degrees below level: the tail hangs in a low curve
TAIL_RINGS = (0.45, 0.65, 0.82)  # shares of the tail length; the tip past 0.92 is black
# Stripes: six bands at these authored x, from the shoulder to the rump. Each is a thin disc a little wider than the
# section of every trunk ellipsoid (chest, body, haunch) it crosses, raised so its lower edge tucks inside: it shows
# from the spine down to about the flank's midline. Nine 3-unit bands dithered into a leopard's checkerboard at 0.45;
# six 4-unit bands about 5.2 apart read as stripes (a dark pixel or two, two orange between).
STRIPE_W = 4.0  # units along the body
STRIPE_XS = (-10.0, -4.8, 0.4, 5.6, 10.8, 15.6)
STRIPE_MAX_U = 0.88  # a band nearer a parent's tip than this would be a sliver of that parent: skipped there
STRIPE_SPREAD, STRIPE_DROP, STRIPE_LIFT = 1.1, 0.86, 0.25
CUB_HEAD = 1.3
CUB_TAIL_THICK = 3.8  # units; at the cub's 0.29 about 1.1 world units
SWIM_Z = -18.0  # the rig's depth while swimming: the crown of the back rides about 3.6 units out of the water
SWIM_HEAD_LIFT = 3.0  # the head is carried higher on the (submerged) neck so the face clears the water
HEAD_TOP = 7.5  # the ears' tips above the head pivot: a cub's bigger head is lifted less by its extra size
SWIM_HEAD_PITCH = 8.0  # nose up a little
SWIM_TAIL_PITCH = 30.0  # degrees down: the tail trails under the water, not along it
SWIM_TAIL_SINK = 4.0  # units the tail root drops while swimming: past the bob, its top stays under the surface
FOAM_CENTRE_X = -4.0  # midway between the nose and the rump


def add_stripes(prefix: str, parent, parent_c: tuple, parent_r: tuple, mat) -> None:
    """Dark bands round the top of an ellipsoid `parent` (authored centre `parent_c`, radii `parent_r`) wherever a
    STRIPE_XS band crosses it, in its local unit-sphere space."""
    us = [(x - parent_c[0]) / parent_r[0] for x in STRIPE_XS]
    for i, u in enumerate(u for u in us if abs(u) <= STRIPE_MAX_U):
        section = math.sqrt(max(0.0, 1.0 - u * u))
        radii = (STRIPE_W / 2 / parent_r[0], STRIPE_SPREAD * section, STRIPE_DROP * section)
        ellipsoid(f"{prefix}_stripe_{i}", radii, (u, 0, STRIPE_LIFT * section), mat, parent, segments=20, rings=10)


def build_head(neck, coat, white, dark):
    head = empty("head", HEAD, neck)
    ellipsoid("head_mesh", (4.6, 4.2, 3.9), (0.0, 0, 0.0), coat, head, segments=12, rings=7)
    ellipsoid("cheeks", (2.8, 5.2, 2.6), (-1.6, 0, -1.4), white, head, segments=12, rings=6)  # the white ruff
    box("muzzle", (3.4, 4.0, 2.8), (-4.4, 0, -1.2), white, head)
    box("nose", (1.0, 1.8, 1.2), (-6.2, 0, -0.4), dark, head)
    box("brow", (1.0, 3.0, 0.8), (-3.0, 0, 2.8), dark, head)  # the dark forehead mark between the eyes
    for sy in (-1, 1):
        ellipsoid(f"ear_{sy}", (1.0, 1.1, 1.3), (1.4, sy * 2.9, 3.6), dark, head, segments=8, rings=4)


def build():
    coat, white, dark = material("tiger_coat", COAT), material("tiger_white", WHITE), material("tiger_dark", STRIPE)
    foam, foam_dark = material("tiger_foam", FOAM), material("tiger_foam_dark", FOAM_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole tiger: lowered into the water to swim, at the origin on land
    body = ellipsoid("body", BODY_R, BODY_C, coat, rig, segments=24, rings=12)
    ellipsoid("belly", (0.72, 0.8, 0.4), (0.0, 0, -0.66), white, body, segments=10, rings=5)
    add_stripes("body", body, BODY_C, BODY_R, dark)
    chest = ellipsoid("chest", CHEST_R, CHEST_C, coat, rig, segments=20, rings=10)
    add_stripes("chest", chest, CHEST_C, CHEST_R, dark)
    haunch = ellipsoid("haunch", HAUNCH_R, HAUNCH_C, coat, rig, segments=20, rings=10)
    add_stripes("haunch", haunch, HAUNCH_C, HAUNCH_R, dark)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (3.8, 3.2, LEG_TOP_Z - 1.5), (0, 0, -(LEG_TOP_Z - 1.5) / 2), coat, hip)
        box(name + "_paw", (4.6, 3.6, 1.5), (-0.6, 0, -LEG_TOP_Z + 0.75), white, hip)
    neck = empty("neck", NECK_PIVOT, rig)
    ellipsoid("neck_mesh", (4.5, 4.4, 4.6), (0.5, 0, -1.0), coat, neck, segments=10, rings=6)
    build_head(neck, coat, white, dark)
    tail = empty("tail", TAIL_ROOT, rig)
    tail_mesh = box("tail_mesh", (TAIL_LEN, TAIL_THICK, TAIL_THICK), (TAIL_LEN / 2, 0, 0), coat, tail)
    # rings and tip ride on the tail mesh (its local unit box), so a cub's thicker tail thickens them with it
    for i, share in enumerate(TAIL_RINGS):
        box(f"tail_ring_{i}", (1.4 / TAIL_LEN, 1.15, 1.15), (share - 0.5, 0, 0), dark, tail_mesh)
    box("tail_tip", (2.4 / TAIL_LEN, 1.15, 1.15), (0.5 - 1.2 / TAIL_LEN, 0, 0), dark, tail_mesh)
    ripple = empty("ripple", (FOAM_CENTRE_X, 0, 0), root)
    ellipsoid("foam", (21.0, 8.6, 0.5), (0, 0, 0), foam, ripple, segments=18, rings=4)
    ellipsoid("foam_inner", (19.6, 7.8, 0.7), (0, 0, 0), foam_dark, ripple, segments=18, rings=4)


def juvenile(objs):
    """Cub proportions (D-2007): a bigger head on the same legs; feet stay on the ground. The tail is thickened so it
    stays at least a pixel wide at cub size."""
    objs["head"].scale = (CUB_HEAD,) * 3
    objs["tail_mesh"].scale = (TAIL_LEN, CUB_TAIL_THICK, CUB_TAIL_THICK)


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def pose_swim(objs, t):
    """Head up, back awash, paddling: the body bobs, the head nods with the strokes, the foam breathes."""
    set_visible(objs, "ripple", True)
    objs["rig"].location = (0, 0, SWIM_Z + 0.4 * math.sin(t))
    grown = objs["head"].scale[2] - 1.0  # 0 for an adult, 0.3 for a cub
    objs["neck"].location = (NECK_PIVOT[0] + 0.5, 0, NECK_PIVOT[2] + SWIM_HEAD_LIFT - grown * HEAD_TOP)
    set_pitch(objs["neck"], SWIM_HEAD_PITCH + 3.0 * math.sin(t + math.pi / 2))
    for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
        set_pitch(objs[name], sign * 35.0 * math.sin(t))  # under the water, cut away; kept for the geometry truth
    # the tail trails down from a root sunk below the haunch top, so no sliver of it breaks the surface
    objs["tail"].location = (TAIL_ROOT[0], 0, TAIL_ROOT[2] - SWIM_TAIL_SINK)
    set_pitch(objs["tail"], SWIM_TAIL_PITCH)
    objs["ripple"].scale = (1.0 + 0.04 * math.sin(t), 1.0 + 0.07 * math.sin(t), 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    neck, body, tail = objs["neck"], objs["body"], objs["tail"]
    objs["rig"].location = (0, 0, 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
    for name in HIPS:
        set_pitch(objs[name], 0)
    set_pitch(neck, 0)
    neck.location = NECK_PIVOT
    body.scale = BODY_R
    tail.location = TAIL_ROOT
    set_pitch(tail, TAIL_DROOP)
    if animation == "walk":
        swing = 24.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(neck, 3.0 * math.sin(2 * t))
        set_pitch(tail, TAIL_DROOP - 6.0 * math.sin(t))
    elif animation == "idle":
        breathe = 1.0 + 0.03 * math.sin(t)
        body.scale = (BODY_R[0], BODY_R[1], BODY_R[2] * breathe)
        set_pitch(neck, 3.0 * math.sin(t))
        set_pitch(tail, TAIL_DROOP - 12.0 * math.sin(t))  # the tip flicks
    elif animation == "eat":
        # head down to a carcass on the ground, tearing: the neck dips and tugs between 30 and 44 degrees
        set_pitch(neck, -(37.0 - 7.0 * math.cos(t)))
    elif animation == "swim":
        pose_swim(objs, t)
    else:
        raise KeyError(animation)
