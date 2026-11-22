"""Nile crocodile (Art-croc, species round 2, D-3654, D-3660): a long, low, flat-bodied reptile that belly-crawls on
short legs splayed out to the sides, with a long tapering snout, raised eye knobs and a nostril knob, a pale row of
teeth along the closed jaws, paired dark scutes down the back running into a double crest on a long, flattened,
tapering tail. Olive-grey on top with a pale yellowish lower flank, on the olive ramps (6 and 1), so it reads as a
crocodile and not as the giant tortoise's dark olive-brown dome with ochre plates. Faces -x (engine direction 0).
Authored in game units. Snout tip to tail tip ~80 units, back ridge ~9 units high.

Land: the walk is a belly crawl (the body a little off the ground, legs paddling in diagonal pairs while the head and
the tail sway from side to side against each other); the idle is the basking gape (the upper jaw raised over a pale
mouth, the lower jaw on the ground); eat is a snap and toss.

Swim (D-3660): the crocodile floats almost wholly submerged, as it does: only the eye knobs, the nostril knob, the
paired scutes of the back and the tip of the tail's crest clear the surface. render_sprites cuts every mesh at z = 0,
so the legs, the flanks and the jaws are gone. A narrow ripple, a pale blue rim round a solid dark teal middle (no
white: white foam merged into the coat on other species), hugs the floating line of bumps from snout to tail tip. The
eight-frame cycle is a slow tail scull: the tail sweeps side to side, the body bobs and the ripple ring breathes with
the strokes. Land frames are unchanged: the rig empty sits at the origin and the ripple is hidden for them."""
import math

from models.blender_helpers import box, cylinder, ellipsoid, empty, material, model_root

COAT = (0.16, 0.2, 0.09)  # olive-grey back and tail (ramp 6)
SCUTE = (0.05, 0.065, 0.03)  # dark paired scutes and the tail crest
FLANK = (0.48, 0.46, 0.2)  # pale yellowish lower flank and throat (ramp 1)
TOOTH = (0.86, 0.84, 0.6)  # teeth and the gaping mouth's pale lining
EYE = (0.75, 0.68, 0.16)  # yellow eye knobs: the two bright points that say "crocodile" in the water
NOSTRIL = (0.03, 0.035, 0.02)
JUV_COAT = (0.32, 0.3, 0.07)  # a hatchling is olive-yellow with dark crossbands (D-2007)
FOAM = (0.6, 0.82, 0.95)  # the ripple ring's pale blue rim (ramp 10), clear of the olive coat ramps
FOAM_DARK = (0.0, 0.07, 0.06)  # the ripple's middle: dark teal water (ramp 15), so the bumps stand out on it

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
SWIM_Z = -6.6  # the rig's depth while swimming: the back just breaks the surface, the paired scutes ride ~2.2 out
SWIM_HEAD_LIFT = 2.6  # the head rides higher than the back so the eye and nostril knobs stay out
SWIM_TAIL_RISE = 3.0  # degrees per segment upward: only the last third of the tail's crest reaches the surface
SWIM_TAIL_SWAY = 6.0  # degrees per segment: a slow scull that keeps the tip inside the ripple
# The ripple: a narrow stadium (a slab with round ends) hugging the line of bumps from the snout to the tail tip; a
# pale blue rim round a solid dark teal middle. The middle sits higher than the rim so the rim never shows through it.
FOAM_X = (-37.0, 50.0)
FOAM_HALF_WIDTH = 5.6
FOAM_RIM = 1.3
FOAM_Z = (0.2, 0.35)  # rim, middle: flat and thin, under every bump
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
    build_head(rig, coat, flank, tooth, eye, nostril, scute)
    build_tail(rig, coat, scute)
    build_ripple(root, foam, foam_dark)


def build_ripple(root, foam, foam_dark):
    centre = (FOAM_X[0] + FOAM_X[1]) / 2
    half_len = (FOAM_X[1] - FOAM_X[0]) / 2 - FOAM_HALF_WIDTH  # the straight part between the round ends
    ripple = empty("ripple", (centre, 0, 0), root)
    for name, mat, inset, z in (("foam", foam, 0.0, FOAM_Z[0]), ("foam_inner", foam_dark, FOAM_RIM, FOAM_Z[1])):
        r = FOAM_HALF_WIDTH - inset
        box(name + "_mid", (2 * half_len, 2 * r, 2 * z), (0, 0, 0), mat, ripple)
        for sx in (-1, 1):  # flat-topped round ends, so the middle sits cleanly over the rim everywhere
            cylinder(f"{name}_end_{sx}", r, 2 * z, (sx * half_len, 0, 0), mat, ripple, vertices=16)


def juvenile(objs):
    """Hatchling (D-2007): a bigger head on the same legs, feet on the ground; olive-yellow with the dark crossbands
    and scutes standing out, as a young Nile crocodile is coloured."""
    objs["head"].scale = (1.25, 1.25, 1.25)
    objs["trunk"].data.materials[0].diffuse_color = (*JUV_COAT, 1.0)
    for name, o in objs.items():
        if o.type != "MESH":
            continue
        if name.startswith(("tail_", "scute_", "eye_")) or name == "nostril":  # wider and taller
            k = JUV_TAIL_THICKEN if name.startswith("tail_") else JUV_THICKEN
            o.scale = (o.scale[0], o.scale[1] * k, o.scale[2] * k)
        elif name.startswith("leg_") and not name.endswith("_upper"):  # stouter, with the feet still on the ground
            o.scale = (o.scale[0] * JUV_THICKEN, o.scale[1] * JUV_THICKEN, o.scale[2])


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def pose_tail(objs, droop, sway, phase, lag=0.9):
    for i in range(len(TAIL_SEGMENTS)):
        rotate(objs[f"tail_{i}"], pitch=droop, yaw=sway * math.sin(phase - lag * i))


def pose_swim(objs, t):
    """Floating with only the knobs, the scutes and the crest tip out; the tail sculls, the ripple breathes."""
    set_visible(objs, "ripple", True)
    objs["rig"].location = (0, 0, SWIM_Z + 0.3 * math.sin(t))
    grown = objs["head"].scale[2] - 1.0  # 0 for an adult; a hatchling's bigger head is carried no higher
    objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] + SWIM_HEAD_LIFT - grown * 3.0)
    rotate(objs["head"], pitch=2.0, yaw=2.0 * math.sin(t + math.pi))
    for name in HIPS:
        rotate(objs[name], pitch=-50.0 if name.startswith("leg_h") else -35.0)  # tucked back, under the water
    pose_tail(objs, -SWIM_TAIL_RISE, SWIM_TAIL_SWAY, t)
    objs["ripple"].scale = (1.0 + 0.02 * math.sin(t), 1.0 + 0.1 * math.sin(t), 1.0)  # the ripple breathes


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    head, jaw, body = objs["head"], objs["jaw"], objs["body"]
    objs["rig"].location = (0, 0, 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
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
