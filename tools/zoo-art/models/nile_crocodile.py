"""Nile crocodile (Art-croc, species round 2, D-3654, D-3660): a long, low, flat-bodied reptile that belly-crawls on
short legs splayed out to the sides, with a long tapering snout, raised eye knobs and a nostril knob, a pale row of
teeth along the closed jaws, paired dark scutes down the back running into a double crest on a long, flattened,
tapering tail. Olive-grey on top with a pale yellowish lower flank, on the olive ramps (6 and 1), so it reads as a
crocodile and not as the giant tortoise's dark olive-brown dome with ochre plates. Faces -x (engine direction 0).
Authored in game units. Snout tip to tail tip ~80 units, back ridge ~9 units high.

Land: the walk is a belly crawl (the body a little off the ground, legs paddling in diagonal pairs while the head and
the tail sway from side to side against each other); the idle is the basking gape (the upper jaw raised over a pale
mouth, the lower jaw on the ground); eat is a snap and toss.

Swim (D-3660): the crocodile floats almost wholly submerged, as it does, and the head end is the focal point: a
broad flat snout plate just breaks the surface with a raised nostril bump at its tip and two eye knobs behind it,
about a pixel higher than the back. The back and the tail show only as a dashed line of separated bumps. An S-wave
travels down the body over the eight frames (small at the head, growing to the tail tip), so the line of bumps
sweeps and the head turns with it. The water is a small oval ripple round the head (a pale teal rim round a teal
middle; no white: white foam merged into the coat on other species) and a V-wake trailing from the snout; both
breathe with the stroke. render_sprites cuts every mesh at z = 0, so the land body (sunk whole) is gone. The swim
parts are swim-only meshes (prefixed sw_), hidden on land, so the land frames are unchanged."""
import math

from models.blender_helpers import box, cylinder, ellipsoid, empty, material, model_root

COAT = (0.16, 0.2, 0.09)  # olive-grey back and tail (ramp 6)
SCUTE = (0.05, 0.065, 0.03)  # dark paired scutes and the tail crest
FLANK = (0.48, 0.46, 0.2)  # pale yellowish lower flank and throat (ramp 1)
TOOTH = (0.86, 0.84, 0.6)  # teeth and the gaping mouth's pale lining
EYE = (0.75, 0.68, 0.16)  # yellow eye knobs: the two bright points that say "crocodile" in the water
NOSTRIL = (0.03, 0.035, 0.02)
JUV_COAT = (0.32, 0.3, 0.07)  # a hatchling is olive-yellow with dark crossbands (D-2007)
FOAM = (0.3, 0.9, 0.82)  # the ripple's light teal rim and wake (ramp 15, the middle's ramp), saturated so that their
# shaded edges and blends stay teal: a dim grey-teal quantises to the coat's olive and counts as the croc rising
FOAM_DARK = (0.0, 0.16, 0.14)  # the ripple's middle: teal water (ramp 15), light enough that its shaded edges stay
# teal and never quantise to the coat's darkest olive (that would count as coat rising out of the water)

BODY_C = (1.0, 0, 4.4)
BODY_R = (12.5, 6.0, 3.4)
NECK_C = (-12.0, 0, 4.4)
HEAD_PIVOT = (-14.0, 0, 4.4)
JAW_PIVOT = (-1.0, 0, -0.4)  # the hinge, relative to the head
LEG_TOP_Z = 3.0
HIPS = {"leg_fl": (-8.0, -1, 4.4), "leg_fr": (-8.0, 1, 4.4), "leg_hl": (8.5, -1, 5.0), "leg_hr": (8.5, 1, 5.0)}
TAIL_ROOT = (13.0, 0, 4.2)
TAIL_SEGMENTS = ((9.0, 4.4, 4.0), (9.0, 3.4, 3.0), (8.0, 2.4, 2.2), (8.0, 1.6, 1.6))  # (length, width, height)
TAIL_DROOP = 2.2  # degrees per segment: the tail sags until its tip just rests on the ground
SCUTE_XS = (-8.0, -5.0, -2.0, 1.0, 4.0, 7.0, 10.0)
SWIM_Z = -9.5  # the rig's depth while swimming: the whole land body, scutes and crest included, is under the water
# Swim-only parts (prefixed sw_, hidden on land so the land frames are unchanged). Heights are above the water, adult.
PLATE_TOP = 1.2  # the broad snout plate just breaks the surface
PLATE_REL_TOP = 2.2  # its top relative to the head pivot, at head scale 1
EYE_REL = (-4.0, 2.1, 3.0)  # the eye knobs behind the plate: tops 5.2 above the pivot (4.2 out of the water, about
# 2 units over the back bumps); higher breaks the 0.6 rise rule in views 0 and 3, where the head stacks in a column
EYE_R = (2.2, 1.5, 2.2)  # on the plate, not hanging over its sides (that stacks the head in a column)
NOSTRIL_REL = (-18.8, 0, 2.6)  # the nostril bump at the plate's tip
NOSTRIL_R = (1.8, 1.6, 1.6)
# The back and the tail show as separated bumps along an S-wave that travels down the body over the 8 frames; each
# bump is (x, length, width), half above and half below the water, 2 units out. The line starts a little behind the
# head (x -2), so no bump projects under the head's own pixel columns (that would read as the head rising, water_guards
# low_in_water measures each column's full span).
BUMPS = ((-2.0, 3.4, 3.2), (5.5, 3.4, 3.2), (13.0, 3.2, 3.0), (20.5, 3.0, 2.8), (28.0, 3.0, 2.6), (35.5, 2.9, 2.6),
         (43.0, 2.9, 2.6))
BUMP_HALF_HEIGHT = 2.0
WAVE_LENGTH = 70.0
WAVE_AMP = (0.8, 5.0)  # sideways sway at the head, and how much more by the tail tip
WAVE_SPAN = (-20.0, 70.0)  # the amplitude grows from the first x over this length
# The water: a small oval ripple round the head (a pale teal rim round a teal middle, both ramp 15; no white)
# and a V-wake trailing from the snout, its arms hidden under the oval's middle and showing behind it.
OVAL_X = -22.0
OVAL_R = (15.0, 8.0)
OVAL_RIM = 2.2  # ~0.6 px: a thinner rim drops out at the oval's ends
OVAL_Z = (0.1, 0.18)  # rim, middle: flat and thin, so their shaded sides are under a pixel
WAKE_TIP_X = -34.0
WAKE_LEN = 32.0
WAKE_WIDTH = 5.0  # ~1.35 px at 0.27: thinner arms drop out at their ends
WAKE_ANGLE = 27.0  # degrees each side of the heading
WAKE_Z = 0.15  # under the oval's middle, over its rim
JUV_BUMP = 1.8  # a hatchling's bumps are bigger so they stay a pixel at 0.17
JUV_OVAL = 1.4  # and its head ripple wider, so the water still reads beside the bigger bumps (two tone groups)
JUV_EYE_Z = 0.7  # its eye knobs lower: its bigger head would otherwise lift them past 0.6 of its standing height
JUV_FACE = (1.0, 0.7, 0.55)  # and its whole swim face flatter and narrower, for the same reason
JUV_THICKEN = 1.5  # a hatchling's crest, legs and knobs are thickened so they stay a pixel wide at 0.17
JUV_TAIL_THICKEN = 2.0  # and its tail more, so the tip does not drop out


def rotate(obj, pitch=0.0, yaw=0.0):
    """Pitch about y (positive raises a -x snout and drops a +x tail, as set_pitch) then yaw about z (positive turns
    a -x snout towards -y)."""
    obj.rotation_euler = (0.0, math.radians(pitch), math.radians(yaw))


def back_top(x, y):
    """The body ellipsoid's top surface height at (x, y), in authored units."""
    k = 1 - ((x - BODY_C[0]) / BODY_R[0]) ** 2 - (y / BODY_R[1]) ** 2
    return BODY_C[2] + BODY_R[2] * math.sqrt(max(0.05, k))


def build_legs(rig, coat, flank):
    for name, (hx, side, hz) in HIPS.items():
        hip = empty(name, (hx, side * 4.6, hz - 1.4), rig)
        box(name + "_upper", (3.0, 4.0, 2.2), (0, side * 1.8, 0.0), coat, hip)  # splayed out to the side
        box(name + "_lower", (2.6, 2.2, LEG_TOP_Z), (0, side * 3.8, -1.4), coat, hip)
        box(name + "_foot", (4.2, 3.0, 0.8), (-0.9, side * 4.2, -(hz - 1.4) + 0.4), flank, hip)


def build_head(rig, coat, flank, tooth, eye, nostril, scute):
    head = empty("head", HEAD_PIVOT, rig)
    box("skull", (6.5, 5.6, 3.0), (-2.6, 0, 0.6), coat, head)
    box("snout", (12.5, 3.8, 1.8), (-11.8, 0, 0.5), coat, head)
    ellipsoid("snout_tip", (2.4, 2.4, 1.0), (-18.2, 0, 0.6), coat, head, segments=10, rings=5)
    ellipsoid("nostril", (1.3, 1.4, 1.0), (-18.6, 0, 1.4), nostril, head, segments=8, rings=4)
    for sy in (-1, 1):
        ellipsoid(f"eye_{sy}", (1.8, 1.5, 1.7), (-3.8, sy * 2.0, 2.4), eye, head, segments=8, rings=4)
    ellipsoid("brow", (1.4, 2.4, 0.9), (-2.4, 0, 2.2), scute, head, segments=8, rings=4)
    box("teeth", (13.0, 4.1, 0.5), (-10.8, 0, -0.45), tooth, head)
    box("mouth", (12.0, 3.4, 0.6), (-9.8, 0, -0.2), tooth, head)
    jaw = empty("jaw", JAW_PIVOT, head)
    box("jaw_mesh", (19.0, 4.4, 1.4), (-9.0, 0, -0.9), coat, jaw)
    box("throat", (12.0, 4.6, 0.8), (-5.0, 0, -1.4), flank, jaw)
    return head


def build_tail(rig, coat, scute):
    parent, loc = rig, TAIL_ROOT
    for i, (length, width, height) in enumerate(TAIL_SEGMENTS):
        seg = empty(f"tail_{i}", loc, parent)
        box(f"tail_{i}_mesh", (length + 1.0, width, height), (length / 2, 0, 0), coat, seg)
        if i < 2:  # the double crest where the tail is still broad, then one crest to the tip
            for sy in (-1, 1):
                box(f"tail_{i}_crest_{sy}", (length, 0.7, 1.2), (length / 2, sy * width * 0.3, height / 2 + 0.4),
                    scute, seg)
        else:
            box(f"tail_{i}_crest", (length, 0.8, 1.2), (length / 2, 0, height / 2 + 0.4), scute, seg)
        box(f"tail_{i}_band", (1.4, width + 0.2, height + 0.2), (length * 0.6, 0, 0.05), scute, seg)
        parent, loc = seg, (length, 0, 0)


def build():
    coat, scute, flank = material("croc_coat", COAT), material("croc_scute", SCUTE), material("croc_flank", FLANK)
    tooth, eye, nostril = material("croc_tooth", TOOTH), material("croc_eye", EYE), material("croc_nostril", NOSTRIL)
    foam, foam_dark = material("croc_foam", FOAM), material("croc_foam_dark", FOAM_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole crocodile: lowered into the water to swim, at the origin on land
    body = empty("body", (0, 0, 0), rig)  # lifted a little off the ground in the crawl
    ellipsoid("trunk", BODY_R, BODY_C, coat, body, segments=14, rings=7)
    ellipsoid("flank", (11.8, 6.1, 1.6), (BODY_C[0], 0, 2.4), flank, body, segments=14, rings=5)
    ellipsoid("neck", (5.5, 4.6, 2.8), NECK_C, coat, body, segments=10, rings=5)
    for i, x in enumerate(SCUTE_XS):
        for sy in (-1, 1):
            box(f"scute_{i}_{sy}", (1.8, 1.3, 1.4), (x, sy * 1.7, back_top(x, 1.7) + 0.3), scute, body)
    build_legs(rig, coat, flank)
    head = build_head(rig, coat, flank, tooth, eye, nostril, scute)
    build_tail(rig, coat, scute)
    build_swim_head(head, coat, eye, nostril)
    build_swim_water(root, coat, foam, foam_dark)


def build_swim_head(head, coat, eye, nostril):
    """The croc-in-water face: a broad flat snout plate, a raised nostril bump at its tip, two eye knobs behind."""
    sw = empty("sw_head", (0, 0, 0), head)
    box("sw_plate", (14.0, 5.4, 2.0), (-11.5, 0, PLATE_REL_TOP - 1.0), coat, sw)
    ellipsoid("sw_plate_tip", (3.0, 2.7, 1.0), (-18.4, 0, PLATE_REL_TOP - 1.0), coat, sw, segments=12, rings=5)
    ellipsoid("sw_nostril", NOSTRIL_R, NOSTRIL_REL, nostril, sw, segments=10, rings=5)
    for sy in (-1, 1):
        ellipsoid(f"sw_eye_{sy}", EYE_R, (EYE_REL[0], sy * EYE_REL[1], EYE_REL[2]), eye, sw, segments=10, rings=5)


def flat_oval(name, radii, half_height, mat, parent):
    obj = cylinder(name, 1.0, 1.0, (0, 0, 0), mat, parent, vertices=20)
    obj.scale = (radii[0], radii[1], 2 * half_height)
    return obj


def build_swim_water(root, coat, foam, foam_dark):
    sw = empty("sw_water", (0, 0, 0), root)
    for i, (x, length, width) in enumerate(BUMPS):
        box(f"sw_bump_{i}", (length, width, 2 * BUMP_HALF_HEIGHT), (x, 0, 0), coat, sw)
    oval = empty("sw_oval", (OVAL_X, 0, 0), sw)
    flat_oval("sw_oval_rim", OVAL_R, OVAL_Z[0], foam, oval)
    flat_oval("sw_oval_mid", (OVAL_R[0] - OVAL_RIM, OVAL_R[1] - OVAL_RIM), OVAL_Z[1], foam_dark, oval)
    for sy in (-1, 1):
        arm = empty(f"sw_wake_{sy}", (WAKE_TIP_X, 0, 0), sw)
        box(f"sw_wake_{sy}_mesh", (WAKE_LEN, WAKE_WIDTH, 2 * WAKE_Z), (WAKE_LEN / 2, 0, 0), foam, arm)


def juvenile(objs):
    """Hatchling (D-2007): a bigger head on the same legs, feet on the ground; olive-yellow with the dark crossbands
    and scutes standing out, as a young Nile crocodile is coloured."""
    objs["head"].scale = (1.25, 1.25, 1.25)
    objs["sw_head"].scale = JUV_FACE
    objs["trunk"].data.materials[0].diffuse_color = (*JUV_COAT, 1.0)
    for name, o in objs.items():
        if o.type != "MESH":
            continue
        if name.startswith(("tail_", "scute_", "eye_")) or name == "nostril":  # wider and taller
            k = JUV_TAIL_THICKEN if name.startswith("tail_") else JUV_THICKEN
            o.scale = (o.scale[0], o.scale[1] * k, o.scale[2] * k)
        elif name.startswith("leg_") and not name.endswith("_upper"):  # stouter, with the feet still on the ground
            o.scale = (o.scale[0] * JUV_THICKEN, o.scale[1] * JUV_THICKEN, o.scale[2])
        elif name.startswith("sw_bump_"):
            o.scale = tuple(c * JUV_BUMP for c in o.scale)
        elif name.startswith("sw_wake_") and name.endswith("_mesh"):  # wider arms, so their ends stay a pixel
            o.scale = (o.scale[0], o.scale[1] * JUV_THICKEN, o.scale[2])
        elif name.startswith("sw_oval_"):
            o.scale = (o.scale[0] * JUV_OVAL, o.scale[1] * JUV_OVAL, o.scale[2])
        elif name.startswith("sw_eye_"):
            o.scale = (o.scale[0], o.scale[1], o.scale[2] * JUV_EYE_Z)


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def pose_tail(objs, droop, sway, phase, lag=0.9):
    for i in range(len(TAIL_SEGMENTS)):
        rotate(objs[f"tail_{i}"], pitch=droop, yaw=sway * math.sin(phase - lag * i))


def wave(x, t):
    """The S-wave's sideways offset at x and its slope there: small at the head, growing down the tail."""
    grow = min(1.0, max(0.0, (x - WAVE_SPAN[0]) / WAVE_SPAN[1])) ** 2
    amp = WAVE_AMP[0] + WAVE_AMP[1] * grow
    phase = 2 * math.pi * x / WAVE_LENGTH - t
    return amp * math.sin(phase), amp * 2 * math.pi / WAVE_LENGTH * math.cos(phase)


LAND_FACE = ("eye_-1", "eye_1", "nostril", "brow", "skull", "snout", "snout_tip")  # replaced by the swim face


def show_swim(objs, swimming):
    set_visible(objs, "sw_head", swimming)
    set_visible(objs, "sw_water", swimming)
    for name in LAND_FACE:
        objs[name].hide_render = swimming


def pose_swim(objs, t):
    """Only the face and a dashed line of bumps out of the water; an S-wave runs down the body, the head ripple and
    the V-wake breathe with it."""
    show_swim(objs, True)
    objs["rig"].location = (0, 0, SWIM_Z)
    scale = objs["head"].scale[2]  # 1 for an adult, 1.25 for a hatchling: its bigger head is carried no higher
    head_x = HEAD_PIVOT[0]
    y, slope = wave(head_x, t)
    bob = 0.25 * math.sin(t)
    objs["head"].location = (head_x, y, PLATE_TOP - PLATE_REL_TOP * scale - SWIM_Z + bob)
    heading = math.degrees(math.atan(slope))
    rotate(objs["head"], yaw=heading)
    for name in HIPS:
        rotate(objs[name], pitch=-50.0 if name.startswith("leg_h") else -35.0)  # tucked back, under the water
    pose_tail(objs, 0.0, 0.0, 0.0)
    for i, (x, _, _) in enumerate(BUMPS):
        by, bslope = wave(x, t)
        bump = objs[f"sw_bump_{i}"]
        bump.location = (x, by, 0.0)
        rotate(bump, yaw=math.degrees(math.atan(bslope)))
    oy, _ = wave(OVAL_X, t)
    objs["sw_oval"].location = (OVAL_X, oy, 0)
    objs["sw_oval"].scale = (1.0 + 0.04 * math.sin(t), 1.0 + 0.1 * math.sin(t), 1.0)  # the ripple breathes
    rotate(objs["sw_oval"], yaw=heading)
    ty, _ = wave(WAKE_TIP_X, t)
    for sy in (-1, 1):
        arm = objs[f"sw_wake_{sy}"]
        arm.location = (WAKE_TIP_X, ty, 0)
        rotate(arm, yaw=heading - sy * (WAKE_ANGLE + 3.0 * math.sin(t)))


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    head, jaw, body = objs["head"], objs["jaw"], objs["body"]
    objs["rig"].location = (0, 0, 0)
    show_swim(objs, False)
    body.location = (0, 0, 0)
    head.location = HEAD_PIVOT
    rotate(head)
    rotate(jaw)
    for name in HIPS:
        rotate(objs[name])
    pose_tail(objs, TAIL_DROOP, 0.0, 0.0)
    if animation == "walk":
        # belly crawl: diagonal pairs paddle, the body just off the ground, head and tail sway against each other
        swing = 26.0 * math.sin(t)
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            rotate(objs[name], pitch=sign * swing)
        body.location = (0, 0, 0.3 + 0.2 * abs(math.sin(t)))
        rotate(head, yaw=5.0 * math.sin(t))
        pose_tail(objs, TAIL_DROOP, 10.0, t + math.pi)
    elif animation == "idle":
        # basking with the jaws open: the upper jaw rises over the pale mouth, the lower jaw stays on the ground
        gape = 22.0 + 4.0 * math.sin(t)
        rotate(head, pitch=gape)
        rotate(jaw, pitch=-gape)
        pose_tail(objs, TAIL_DROOP, 4.0, t)
    elif animation == "eat":
        # snap and toss: the jaws open and close on the food while the head jerks up and to the side
        # the lower jaw stays a few degrees below level, so it never dips into the ground
        lift = 4.0 + 8.0 * max(0.0, -math.sin(t)) + 24.0 * max(0.0, math.sin(t))
        rotate(head, pitch=lift, yaw=10.0 * math.sin(t))
        rotate(jaw, pitch=-lift - 3.0)
        pose_tail(objs, TAIL_DROOP, 6.0, t)
    elif animation == "swim":
        pose_swim(objs, t)
    else:
        raise KeyError(animation)
