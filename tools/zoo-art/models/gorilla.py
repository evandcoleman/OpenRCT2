"""Western lowland gorilla (Art-gorilla, species round 2, D-3654/D-3655): a silverback on all fours. Massive shoulders
high over a short back that slopes down to a low rump, a neckless head slung in front of the shoulders with the
male's conical sagittal crest, long thick arms planted on the knuckles and short bent legs. Near-black coat with the
adult male's silver saddle across the lower back; the face, chest skin and knuckles a shade blacker. Faces -x
(engine direction 0). Authored in game units: about 34 units from knuckles to rump, shoulder hump 29, crest 30.

The shoulder hump, the slope down to the rump and the silver saddle are what read as a silverback at native pixels;
the long arms that reach the ground ahead of the short legs are the knuckle-walk. The walk is a four-beat
lateral-sequence gait, each limb lifted (elbow or knee bent) while it swings forward. The idle breathes and turns the
head, and the eat plucks with one hand from the grass and brings it to the mouth.

Coat, saddle and face sit on the neutral grey ramp (0), from charcoal to silver: no warm cast, so the coat never reads
as the capybara's or the kangaroo's browns, and the silver never as the elephant's slate (a mid grey across the whole
body). The infant has no saddle and no crest, a bigger head, a browner body coat, the red-brown cap round a black face,
and the white rump tuft that young gorillas carry."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

COAT = (0.022, 0.012, 0.005)  # brown-black body hair (ramp 17's dark end)
BLACK = (0.012, 0.02, 0.02)  # arms, legs, head, face and knuckles: blacker and cooler (ramp 0's dark end)
CROWN = (0.34, 0.16, 0.055)  # the lowland gorilla's rusty-brown crown on the crest
SILVER = (0.5, 0.56, 0.56)
TUFT = (0.8, 0.82, 0.82)  # the infant's white rump tuft
INFANT_COAT = (0.06, 0.034, 0.014)  # infants are browner than adults: a mid brown that reads against the black limbs

SHOULDERS_C, SHOULDERS_R = (-6.0, 0, 23.0), (8.5, 9.5, 8.5)  # the hump: top at 31.5
BARREL_C, BARREL_R, BARREL_PITCH = (2.0, 0, 18.0), (9.0, 7.5, 6.8), 18.0  # front end raised: the back slopes to the rump
RUMP_C, RUMP_R = (9.0, 0, 14.0), (6.0, 6.8, 5.5)  # top at 19.5, 12 units under the hump
SADDLE_C, SADDLE_R, SADDLE_PITCH = (5.0, 0, 20.5), (8.5, 6.6, 3.4), 18.0  # silver over the lower back and loins

HEAD_C = (-14.5, 0, 24.0)  # slung low in front of the hump: the crest stays just under the shoulders
HEAD_R = (5.0, 4.6, 4.8)
CREST_C, CREST_R = (1.4, 0, 3.4), (3.8, 2.4, 3.6)  # head frame: the male's conical sagittal crest
BROW_C, BROW_S = (-4.0, 0, 1.4), (1.8, 7.0, 1.6)
MUZZLE_C, MUZZLE_R = (-4.0, 0, -1.6), (2.6, 3.4, 2.6)

SHOULDER_JOINTS = {"leg_fl": (-8.0, -7.5, 26.0), "leg_fr": (-8.0, 7.5, 26.0)}  # the arms
UPPER_ARM = (5.8, 5.2, 13.0)
FOREARM = (5.0, 4.6, 11.0)  # plus the 2-unit knuckle pad: the hand rests on the ground at z 0
HIP_JOINTS = {"leg_hl": (9.5, -4.5, 12.0), "leg_hr": (9.5, 4.5, 12.0)}  # short legs: hips 14 units under the shoulders
THIGH = (5.5, 4.5, 7.0)
SHIN = (4.2, 4.0, 3.4)  # plus the 1.6-unit sole: the foot rests on the ground at z 0
TUFT_C, TUFT_R = (14.6, 0, 15.0), (2.6, 2.6, 2.6)

# lateral sequence: left hind, left fore, right hind, right fore, each a quarter cycle behind the one before
WALK_PHASE = {"leg_hl": 0.0, "leg_fl": 0.5 * math.pi, "leg_hr": math.pi, "leg_fr": 1.5 * math.pi}
# degrees: the swing about the shoulder or hip, and the elbow or knee bend that lifts the hand or foot while it swings.
# Arms (26 units to the ground) and legs (12) sweep the same ground distance in stance, sin(leg) = 26/12 sin(arm), so
# no planted hand or foot slides against the others.
ARM_SWING, ARM_LIFT = 16.0, 30.0
LEG_SWING, LEG_LIFT = 37.0, 30.0
EAT_ARM = "leg_fr"
EAT_PLUCK = (20.0, 0.0)  # (shoulder, elbow) degrees: the arm straight, hand on the grass ahead
EAT_MOUTH = (12.0, 127.5)  # the elbow folded, hand at the muzzle (13- and 12-unit links, shoulder to mouth ~11 units)

INFANT_HEAD_SCALE = 1.3
INFANT_CREST_SHARE = 0.02  # no crest: shrunk to a speck inside the head
BODY_PARTS = ("shoulders", "barrel", "rump")


def _bend_name(limb):
    """The elbow or knee empty of `leg_xx`: named off the `leg_` prefix, so measure_stride counts each limb once."""
    return "bend_" + limb.removeprefix("leg_")


def _limb(name, joint, upper, lower, pad, pad_dx, coat, skin, root):
    """A two-segment limb hanging from `joint`: the upper box, a bend empty at its end, the lower box and a pad whose
    sole sits at the ground when the limb hangs straight."""
    top = empty(name, joint, root)
    box(name + "_upper", upper, (0, 0, -upper[2] / 2), coat, top)
    bend = empty(_bend_name(name), (0, 0, -upper[2]), top)
    box(name + "_lower", lower, (0, 0, -lower[2] / 2), coat, bend)
    box(name + "_pad", pad, (pad_dx, 0, -lower[2] - pad[2] / 2), skin, bend)


def _build_body(root, coat, silver, tuft):
    ellipsoid("shoulders", SHOULDERS_R, SHOULDERS_C, coat, root, segments=14, rings=8)
    barrel = ellipsoid("barrel", BARREL_R, BARREL_C, coat, root, segments=14, rings=8)
    set_pitch(barrel, BARREL_PITCH)
    ellipsoid("rump", RUMP_R, RUMP_C, coat, root, segments=12, rings=7)
    saddle = ellipsoid("saddle", SADDLE_R, SADDLE_C, silver, root, segments=14, rings=7)
    set_pitch(saddle, SADDLE_PITCH)
    tuft_obj = ellipsoid("tuft", TUFT_R, TUFT_C, tuft, root, segments=8, rings=5)
    tuft_obj.hide_render = True  # the infant's only


def _build_head(root, black, crown):
    head = empty("head", HEAD_C, root)
    ellipsoid("head_mesh", HEAD_R, (0, 0, 0), black, head, segments=12, rings=7)
    ellipsoid("crest", CREST_R, CREST_C, crown, head, segments=10, rings=6)
    box("brow", BROW_S, BROW_C, black, head)
    ellipsoid("muzzle", MUZZLE_R, MUZZLE_C, black, head, segments=10, rings=6)


def build():
    coat, black = material("gor_coat", COAT), material("gor_black", BLACK)
    silver, tuft = material("gor_silver", SILVER), material("gor_tuft", TUFT)
    root = model_root()
    _build_body(root, coat, silver, tuft)
    _build_head(root, black, material("gor_crown", CROWN))
    for name, joint in SHOULDER_JOINTS.items():
        _limb(name, joint, UPPER_ARM, FOREARM, (5.2, 5.2, 2.0), -0.4, black, black, root)
    for name, joint in HIP_JOINTS.items():
        _limb(name, joint, THIGH, SHIN, (6.0, 4.4, 1.6), -1.6, black, black, root)


def juvenile(objs):
    """Infant proportions: a bigger head on the same limbs, no saddle and no crest, a browner body coat, the lowland
    gorilla's red-brown cap round the black face (the infant's light accent from the front) and the white rump tuft."""
    infant_coat = material("gor_infant_coat", INFANT_COAT)
    for name in BODY_PARTS:
        objs[name].data.materials[0] = infant_coat
    objs["head_mesh"].data.materials[0] = material("gor_crown", CROWN)  # the red-brown cap round the black face
    objs["head"].scale = (INFANT_HEAD_SCALE,) * 3
    objs["crest"].scale = tuple(r * INFANT_CREST_SHARE for r in CREST_R)
    objs["saddle"].hide_render = True
    objs["tuft"].hide_render = False


def _set_limb(objs, name, swing, bend):
    set_pitch(objs[name], swing)
    set_pitch(objs[_bend_name(name)], bend)


def _reset(objs):
    for name in (*SHOULDER_JOINTS, *HIP_JOINTS):
        _set_limb(objs, name, 0, 0)
    objs["head"].rotation_euler = (0.0, 0.0, 0.0)
    objs["shoulders"].scale = SHOULDERS_R


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walk":
        for name, phase in WALK_PHASE.items():
            swing, lift = (ARM_SWING, ARM_LIFT) if name in SHOULDER_JOINTS else (LEG_SWING, LEG_LIFT)
            # the limb moves forward while cos > 0: bend it then (eased in and out), so the hand or foot clears the grass
            _set_limb(objs, name, swing * math.sin(t + phase), -lift * max(0.0, math.cos(t + phase)) ** 2)
        set_pitch(objs["head"], 3.0 * math.sin(2 * t))
    elif animation == "idle":
        # breathing through the hump, and a slow look to one side and back
        objs["shoulders"].scale = (SHOULDERS_R[0], SHOULDERS_R[1], SHOULDERS_R[2] * (1.0 + 0.04 * math.sin(t)))
        objs["head"].rotation_euler = (0.0, 0.0, math.radians(22.0 * math.sin(t)))
    elif animation == "eat":
        # pluck: the hand goes down to the grass, then the elbow folds to bring it to the mouth; the head dips to meet it
        reach = 0.5 - 0.5 * math.cos(t)  # 0 on the grass, 1 at the mouth
        shoulder, elbow = (p + (m - p) * reach for p, m in zip(EAT_PLUCK, EAT_MOUTH))
        _set_limb(objs, EAT_ARM, shoulder, elbow)
        set_pitch(objs["head"], -8.0 * (1.0 - reach))
    else:
        raise KeyError(animation)
