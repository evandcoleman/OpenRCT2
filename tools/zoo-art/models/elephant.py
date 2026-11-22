"""Asian elephant (new species, A-elephant): the roster's largest animal. A deep arched barrel on four pillar legs, a
high twin-domed head, large flat ears flared out from the head, a long trunk hanging to the ground and two ivory tusks
(adult only). Slate-grey skin on the palette's neutral grey ramp, so it never reads as the giant tortoise's olive-brown
shell or its warm grey skin. Faces -x. About 80 units from trunk to tail, 68 tall at the head domes (about 2.5x the
zebra's bulk and the bulkiest sprite in the roster).

The walk is a four-beat amble (each leg a quarter cycle after the last), the idle flaps the ears and swings the trunk,
and the eat animation reaches the trunk down to the grass and curls it back up to the mouth."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SKIN = (0.47, 0.49, 0.51)
LEG = (0.27, 0.28, 0.30)  # the pillar legs a step darker than the barrel: the shaded underside
EAR = (0.19, 0.20, 0.21)  # a shade darker, so the flared ear reads against the head and the barrel
IVORY = (0.92, 0.88, 0.74)
DARK = (0.04, 0.04, 0.045)

BODY_C = (3.0, 0, 42.0)
BODY_R = (30.0, 16.0, 20.0)
HIPS = {"leg_fl": (-14.0, -8.0), "leg_fr": (-14.0, 8.0), "leg_hl": (17.0, -8.0), "leg_hr": (17.0, 8.0)}
LEG_TOP_Z = 32.0
LEG_W = (12.0, 11.0)
# a four-beat walk: each leg a quarter cycle behind the one before it (left hind, left fore, right hind, right fore)
WALK_PHASE = {"leg_hl": 0.0, "leg_fl": 0.5 * math.pi, "leg_hr": math.pi, "leg_fr": 1.5 * math.pi}
WALK_SWING = 14.0

HEAD_C = (-31.0, 0, 55.0)
HEAD_R = (14.0, 11.5, 15.0)
DOME = ((1.0, 4.2, 11.0), (7.0, 5.0, 5.5))  # (x, |y|, z) in the head frame, then radii: the Asian elephant's twin domes
EAR_ROOT = (0.0, 9.6, 2.0)  # front edge of each ear in the head frame; mirrored on y
EAR_SIZE = (16.0, 1.8, 20.0)
EAR_FLARE = 34.0  # degrees the back edge of each ear stands out from the head
TRUNK_ROOT = (-12.5, 0, -6.0)  # head frame
TRUNK = ((13.0, 9.0), (12.0, 7.2), (12.0, 5.8), (9.0, 5.0))  # (length, width) per segment, root to tip
TRUNK_HANG = (6.0, 4.0, 6.0, 10.0)  # degrees each segment bends forward while hanging: the tip ends just above the grass
TRUNK_GRAZE = (0.0, 0.0, 4.0, 40.0)  # eat: the trunk drops straight and its tip curls forward over the grass
TRUNK_CURL = (-8.0, -30.0, -45.0, -50.0)  # eat: the trunk curls back and up, tip under the mouth
CALF_TRUNK_SCALE = 0.7  # undoes most of the bigger calf head on the trunk, so a calf's trunk stays off the ground
TUSK_ROOT = (-10.0, 5.0, -8.0)  # head frame; mirrored on y
TUSK_SIZE = (3.0, 3.0, 15.0)
TUSK_PITCH = 62.0  # the tusk points forward and a little down
CALF_HEAD_SCALE = 1.25
CALF_EAR_SCALE = 1.15


def _build_body(root, skin, leg, dark):
    ellipsoid("body", BODY_R, BODY_C, skin, root, segments=16, rings=9)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (*LEG_W, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), leg, hip)
    tail = empty("tail", (32.0, 0, 48.0), root)
    box("tail_mesh", (1.8, 1.8, 18.0), (0.8, 0, -9.0), skin, tail)
    box("tail_tuft", (2.8, 2.8, 4.0), (0.8, 0, -19.0), dark, tail)


def _build_trunk(head, skin):
    parent = head
    location = TRUNK_ROOT
    for i, (length, width) in enumerate(TRUNK):
        seg = empty(f"trunk_{i}", location, parent)
        box(f"trunk_{i}_mesh", (width, width, length + 1.0), (0, 0, -length / 2), skin, seg)
        parent, location = seg, (0, 0, -length)


def _build_head(root, skin, ear_skin, ivory, dark):
    head = empty("head", HEAD_C, root)
    ellipsoid("head_mesh", HEAD_R, (0, 0, 0), skin, head, segments=14, rings=8)
    (dx, dy, dz), radii = DOME
    for sy in (-1, 1):
        ellipsoid(f"dome_{sy}", radii, (dx, sy * dy, dz), skin, head, segments=10, rings=6)
        ear = empty(f"ear_{sy}", (EAR_ROOT[0], sy * EAR_ROOT[1], EAR_ROOT[2]), head)
        # a flat rounded flap hanging from its front edge, wider at the top like an Asian elephant's ear
        ellipsoid(f"ear_{sy}_mesh", (EAR_SIZE[0] / 2, EAR_SIZE[1] / 2, EAR_SIZE[2] / 2),
                  (EAR_SIZE[0] / 2, sy * EAR_SIZE[1] / 2, -EAR_SIZE[2] * 0.15), ear_skin, ear, segments=12, rings=7)
        box(f"eye_{sy}", (1.8, 1.0, 1.6), (-8.0, sy * 7.6, 1.5), dark, head)
        tusk = empty(f"tusk_{sy}", (TUSK_ROOT[0], sy * TUSK_ROOT[1], TUSK_ROOT[2]), head)
        box(f"tusk_{sy}_mesh", TUSK_SIZE, (0, 0, -TUSK_SIZE[2] / 2), ivory, tusk)
        set_pitch(tusk, TUSK_PITCH)
    _build_trunk(head, skin)


def build():
    skin, ear_skin = material("ele_skin", SKIN), material("ele_ear", EAR)
    ivory, dark = material("ele_ivory", IVORY), material("ele_dark", DARK)
    root = model_root()
    _build_body(root, skin, material("ele_leg", LEG), dark)
    _build_head(root, skin, ear_skin, ivory, dark)


def juvenile(objs):
    """Calf proportions: a bigger head and ears on the same legs, feet on the ground, and no tusks."""
    objs["head"].scale = (CALF_HEAD_SCALE,) * 3
    objs["trunk_0"].scale = (CALF_TRUNK_SCALE,) * 3
    for sy in (-1, 1):
        objs[f"ear_{sy}"].scale = (CALF_EAR_SCALE,) * 3
        objs[f"tusk_{sy}"].hide_render = True
        objs[f"tusk_{sy}_mesh"].hide_render = True


def _set_flare(objs, degrees):
    for sy in (-1, 1):
        objs[f"ear_{sy}"].rotation_euler = (0.0, 0.0, sy * math.radians(degrees))


def _set_trunk(objs, bends):
    for i, bend in enumerate(bends):
        set_pitch(objs[f"trunk_{i}"], bend)


def _reset(objs):
    for name in HIPS:
        set_pitch(objs[name], 0)
    set_pitch(objs["head"], 0)
    set_pitch(objs["tail"], 0)
    _set_flare(objs, EAR_FLARE)
    _set_trunk(objs, TRUNK_HANG)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walk":
        for name, phase in WALK_PHASE.items():
            set_pitch(objs[name], WALK_SWING * math.sin(t + phase))
        set_pitch(objs["head"], 2.0 * math.sin(2 * t))
        _set_trunk(objs, [b + 6.0 * math.sin(t + 0.6 * i) for i, b in enumerate(TRUNK_HANG)])
        set_pitch(objs["tail"], 8.0 * math.sin(t))
    elif animation == "idle":
        # ears fan out and back, the trunk swings a little, the tail flicks
        _set_flare(objs, EAR_FLARE + 14.0 * (0.5 - 0.5 * math.cos(t)))
        _set_trunk(objs, [b + 5.0 * math.sin(t) for b in TRUNK_HANG])
        set_pitch(objs["tail"], 12.0 * math.sin(t))
    elif animation == "eat":
        # graze: the head dips and the trunk drops to pluck the grass, then curls back up to the mouth
        reach = 0.5 - 0.5 * math.cos(t)  # 0 at the mouth, 1 at the grass
        set_pitch(objs["head"], -6.0 * reach)
        _set_trunk(objs, [c + (g - c) * reach for c, g in zip(TRUNK_CURL, TRUNK_GRAZE)])
    else:
        raise KeyError(animation)
