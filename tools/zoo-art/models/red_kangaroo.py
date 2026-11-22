"""Red kangaroo (new species, A-sp; D-3627): a rust red coat with warm cream chest, belly, muzzle stripe and hind
feet, near-black nose, ear tips, paws and toes. It sits upright on huge folded haunches and long flat hind feet, small forearms
held at the chest, a small head on a short neck, tall pointed ears and a thick tapering tail resting on the ground
behind. Faces -x (engine direction 0). Authored in game units: about 40 long (toe to tail tip) and 44 high to the ear
tips.

The walk is a hop drawn in the frames only (D-3627): the body rises and falls within the frame and the sim's z never
moves. The toes stay planted (the verifier wants the lowest point on the ground in every frame), so a hop reads as a
crouch, a push-off onto the toes with the heels, body and tail lifting, and a landing back into the crouch. The hind
legs are posed by two-bone IK from heel to hip, so the shin and thigh stay joined in every frame.

Tuning against the guards: the pale hind feet are what survive zoom 2's 4x4 box filter (the chest alone averages into
the coat and fails the luma span); the shins stay coat-coloured so the mid-hop legs don't read as a wader's stilts. The
coat is saturated rust and the cream warm so the adult's mean colour stays more than DISTINCT_MIN_COLOUR_DE from the
flamingo chick, a speck too small for its silhouette to count."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.54, 0.1, 0.03)  # rust red: redder and darker than the capybara's coat
FUR_PALE = (0.96, 0.8, 0.64)  # warm cream chest, belly, forearms, muzzle stripe and hind feet
DARK = (0.05, 0.035, 0.03)  # nose, ear tips, paws, toes, eyes

SIDES = (-1, 1)
FOOT_Y = 3.0
TOE_X = -7.0  # toe tip, on the ground
FOOT_LEN = 10.0  # toe tip to heel
FOOT_H = 1.6
SHIN_LEN = 9.0
THIGH_LEN = 8.0
HIP = (3.0, 0.0, 12.0)  # upper-body pivot at rest
TAIL_PIVOT = (6.5, 0.0, 10.5)  # relative to the ground; rises with the body
TAIL_BASE_R = (7.0, 3.6, 3.8)
TAIL_BASE_C = 5.0  # along the tail axis
TAIL_TIP_R = (6.5, 2.4, 2.5)
TAIL_TIP_C = 13.5
SIT_LEAN = -12.0  # torso pitch at rest: leaning a little forward of upright
HOP_RISE = 8.0  # units the hips rise at the top of a hop
HOP_HEEL = 42.0  # degrees the foot pitches up about its toe at the top of a hop
HOP_LEAN = -34.0  # extra forward lean at the top of a hop
HOP_TAIL = 6.0  # tail pitch (degrees below horizontal) at the top of a hop
EAR_SIZE = (2.4, 1.3, 7.0)
EAR_TIP = (2.5, 1.5, 2.2)
EAR_BASE_Z = 2.0
JOEY_HEAD = 1.3
JOEY_EAR = 1.15
JOEY_LIMB = 1.6


def build():
    fur, pale, dark = material("kg_fur", FUR), material("kg_pale", FUR_PALE), material("kg_dark", DARK)
    root = model_root()
    torso = empty("torso", HIP, root)  # everything above the hips leans and rises together
    ellipsoid("body", (6.0, 5.2, 10.5), (-3.2, 0, 8.0), fur, torso, segments=12, rings=8)
    ellipsoid("haunch", (7.5, 6.8, 6.8), (0.5, 0, 0.8), fur, torso, segments=12, rings=7)
    ellipsoid("chest", (3.2, 4.2, 8.0), (-7.2, 0, 7.0), pale, torso, segments=10, rings=6)
    ellipsoid("belly", (5.0, 4.6, 4.4), (-4.6, 0, 2.2), pale, torso, segments=10, rings=6)  # cream underparts
    neck = empty("neck", (-6.0, 0, 17.0), torso)
    box("neck_mesh", (3.4, 3.4, 5.0), (-0.6, 0, 1.6), fur, neck)
    head = empty("head", (-1.2, 0, 4.6), neck)
    ellipsoid("head_mesh", (3.6, 2.8, 2.9), (-0.8, 0, 0.4), fur, head, segments=10, rings=6)
    box("muzzle", (4.6, 2.2, 2.3), (-4.6, 0, -0.5), fur, head)
    box("nose", (1.2, 2.0, 1.4), (-7.2, 0, -0.1), dark, head)
    for sy in SIDES:
        box(f"stripe_{sy}", (3.8, 0.5, 1.0), (-4.0, sy * 1.15, -0.2), pale, head)  # the white muzzle stripe
        box(f"eye_{sy}", (0.9, 0.6, 0.9), (-2.2, sy * 2.4, 1.2), dark, head)
        ear = empty(f"ear_{sy}", (0.8, sy * 1.6, EAR_BASE_Z), head)
        box(f"ear_{sy}_mesh", EAR_SIZE, (0, 0, EAR_SIZE[2] / 2), fur, ear)
        box(f"ear_{sy}_tip", EAR_TIP, (0, 0, EAR_SIZE[2] + EAR_TIP[2] / 2 - 0.6), dark, ear)
        arm = empty(f"arm_{sy}", (-7.6, sy * 3.2, 11.0), torso)
        box(f"arm_{sy}_mesh", (1.5, 1.3, 6.0), (0, 0, -3.0), pale, arm)
        box(f"arm_{sy}_paw", (1.7, 1.5, 1.4), (0, 0, -6.2), dark, arm)
        foot = empty(f"foot_{sy}", (TOE_X, sy * FOOT_Y, 0.0), root)  # pivots about the toe tip
        box(f"foot_{sy}_mesh", (FOOT_LEN, 2.4, FOOT_H), (FOOT_LEN / 2, 0, FOOT_H / 2), pale, foot)
        box(f"foot_{sy}_toe", (3.0, 2.8, FOOT_H + 0.8), (1.5, 0, (FOOT_H + 0.8) / 2), dark, foot)
        box(f"shin_{sy}", (2.0, 2.0, 1.0), (0, 0, 0), fur, root)  # placed between heel and knee by pose()
        ellipsoid(f"thigh_{sy}", (3.2, 2.6, 1.0), (0, 0, 0), fur, root, segments=10, rings=6)
    tail = empty("tail", TAIL_PIVOT, root)
    ellipsoid("tail_base", TAIL_BASE_R, (TAIL_BASE_C, 0, 0), fur, tail, segments=10, rings=6)
    ellipsoid("tail_tip", TAIL_TIP_R, (TAIL_TIP_C, 0, 0), fur, tail, segments=10, rings=6)


def juvenile(objs):
    """Joey (D-2007): a bigger head and ears on the same legs; feet stay on the ground."""
    objs["head"].scale = (JOEY_HEAD,) * 3
    for sy in SIDES:
        objs[f"ear_{sy}"].scale = (JOEY_LIMB, JOEY_LIMB, JOEY_EAR)
        objs[f"arm_{sy}"].scale = (JOEY_LIMB, JOEY_LIMB, 1.0)  # at joey size thinner paws drop below a pixel


def _span(obj, p0, p1, width):
    """Place a unit primitive so its local z runs from p0 to p1 (both in the x-z plane at p0's y)."""
    dx, dz = p1[0] - p0[0], p1[2] - p0[2]
    obj.location = ((p0[0] + p1[0]) / 2, p0[1], (p0[2] + p1[2]) / 2)
    obj.rotation_euler = (0.0, math.atan2(dx, dz), 0.0)
    obj.scale = (width[0], width[1], math.hypot(dx, dz) / 2 if obj.name.startswith("thigh") else math.hypot(dx, dz))


def _knee(heel, hip):
    """Two-bone IK in the x-z plane: the knee bends forward (-x) of the heel-hip line."""
    dx, dz = hip[0] - heel[0], hip[2] - heel[2]
    d = min(math.hypot(dx, dz), SHIN_LEN + THIGH_LEN - 1e-3)
    a = (SHIN_LEN ** 2 - THIGH_LEN ** 2 + d ** 2) / (2 * d)
    h = math.sqrt(max(0.0, SHIN_LEN ** 2 - a ** 2))
    ux, uz = dx / d, dz / d
    # the perpendicular pointing forward and up: (-uz, ux) has a negative x component when the hip is above the heel
    return (heel[0] + a * ux - h * uz, heel[1], heel[2] + a * uz + h * ux)


def _tail_rest_pitch(pivot_z):
    """The tail pitch (degrees below horizontal) that sets the tip's lowest point on the ground."""
    def low(deg):
        t = math.radians(deg)
        reach = math.sqrt((TAIL_TIP_R[0] * math.sin(t)) ** 2 + (TAIL_TIP_R[2] * math.cos(t)) ** 2)
        return pivot_z - TAIL_TIP_C * math.sin(t) - reach
    lo, hi = 0.0, 80.0
    for _ in range(40):
        mid = (lo + hi) / 2
        lo, hi = (lo, mid) if low(mid) < 0 else (mid, hi)
    return lo


def _legs(objs, rise, heel_deg):
    hip_z = HIP[2] + rise
    for sy in SIDES:
        y = sy * FOOT_Y
        set_pitch(objs[f"foot_{sy}"], -heel_deg)  # the heel (at +x) lifts about the toe
        t = math.radians(heel_deg)
        heel = (TOE_X + FOOT_LEN * math.cos(t), y, FOOT_LEN * math.sin(t) + FOOT_H / 2)
        hip = (HIP[0], y, hip_z - 2.0)
        knee = _knee(heel, hip)
        _span(objs[f"shin_{sy}"], heel, knee, (1.9, 1.9))
        _span(objs[f"thigh_{sy}"], knee, hip, (4.4, 3.0))


def _rest(objs):
    for sy in SIDES:
        set_pitch(objs[f"arm_{sy}"], 0)
        set_pitch(objs[f"ear_{sy}"], 0)
    set_pitch(objs["neck"], 0)
    set_pitch(objs["head"], 0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    torso, tail = objs["torso"], objs["tail"]
    _rest(objs)
    rise, heel, lean = 0.0, 0.0, SIT_LEAN
    tail_pitch = None
    if animation == "walk":
        # hop: frame 0 is the landed crouch, frames/2 the top of the push-off
        h = (1.0 - math.cos(t)) / 2.0
        rise, heel, lean = HOP_RISE * h, HOP_HEEL * h, SIT_LEAN + HOP_LEAN * h
        rest = _tail_rest_pitch(TAIL_PIVOT[2])
        tail_pitch = rest + (HOP_TAIL - rest) * h
        for sy in SIDES:
            set_pitch(objs[f"arm_{sy}"], -20.0 * h)
        set_pitch(objs["neck"], -HOP_LEAN * h * 0.7)  # the head stays nearly level as the body tips forward
    elif animation == "idle":
        # sitting up on the tail: the head turns and the ears flick
        set_pitch(objs["head"], 4.0 * math.sin(t))
        objs["head"].rotation_euler = (0.0, math.radians(4.0 * math.sin(t)), math.radians(14.0 * math.sin(t)))
        for sy in SIDES:
            set_pitch(objs[f"ear_{sy}"], 8.0 * math.sin(t + (0 if sy < 0 else math.pi)))
    elif animation == "eat":
        # graze: leaning well forward, paws down, the muzzle nodding to the grass
        lean = -48.0
        for sy in SIDES:
            set_pitch(objs[f"arm_{sy}"], 40.0)
        set_pitch(objs["neck"], -(28.0 - 8.0 * math.cos(t)))
        set_pitch(objs["head"], -(20.0 - 10.0 * math.cos(t)))
    else:
        raise KeyError(animation)
    torso.location = (HIP[0], 0.0, HIP[2] + rise)
    set_pitch(torso, lean)
    _legs(objs, rise, heel)
    tail.location = (TAIL_PIVOT[0], 0.0, TAIL_PIVOT[2] + rise)
    set_pitch(tail, _tail_rest_pitch(TAIL_PIVOT[2]) if tail_pitch is None else tail_pitch)
