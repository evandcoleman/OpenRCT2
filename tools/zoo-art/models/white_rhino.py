"""Southern white rhino (new species round 2, Art-rhino): a long, low barrel on short thick legs, a high muscular
hump over the shoulders, and a long head carried low with two horns on the nose (a long front horn and a short rear
one) ending in a broad, square grazing lip. Small upright tube ears at the back of the skull and a short tail with a
dark tuft. Faces -x. About 80 units from lip to rump, 50 tall at the hump: lower and longer than the elephant.

The skin is a warm dusty grey-brown on the palette's warm grey ramp (17), so it never reads as the elephant's cool
slate grey (ramp 0); the horns and legs sit a step darker so the horns stay readable against the hump in the 3/4
views. At 0.27 one px is about 3.7 units, so the front horn is drawn a little longer than life (5 px) and the lip a
little wider than the face (4 px), so both survive at zoom 0.

The walk is a four-beat amble, the idle swivels the ears and flicks the tail, and the eat animation lowers the head
until the square lip crops the grass."""
import math

import bpy

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SKIN = (0.48, 0.44, 0.37)
DUST = (0.58, 0.53, 0.45)  # the dusty top of the hump catches the light, so the hump reads as its own mass
LEG = (0.22, 0.19, 0.15)  # the legs and the belly fold a step darker than the barrel: the shaded underside
HORN = (0.13, 0.11, 0.08)  # darker keratin, so the horns read against the hump and the head
DARK = (0.05, 0.04, 0.03)

BODY_C = (5.0, 0, 30.0)
BODY_R = (27.0, 14.5, 13.0)
BELLY_R = (23.0, 13.8, 9.0)  # the dark underside fold: big enough to stay a second tone at zoom 2
BELLY_DROP = 7.0
HUMP_C = (-11.0, 0, 44.0)
HUMP_R = (11.0, 9.5, 9.0)  # the nuchal hump: the highest point of the animal, over the shoulders
NECK_C = (-18.0, 0, 31.0)
NECK_R = (9.0, 10.0, 10.0)
HIPS = {"leg_fl": (-12.0, -7.5), "leg_fr": (-12.0, 7.5), "leg_hl": (20.0, -7.5), "leg_hr": (20.0, 7.5)}
LEG_TOP_Z = 22.0
LEG_W = (10.0, 9.0)
WALK_PHASE = {"leg_hl": 0.0, "leg_fl": 0.5 * math.pi, "leg_hr": math.pi, "leg_fr": 1.5 * math.pi}
WALK_SWING = 16.0

HEAD_PIVOT = (-21.0, 0, 32.0)  # the head hangs from the neck, carried low like a grazer's
CRANIUM_C, CRANIUM_R = (-7.0, 0, -1.0), (11.0, 8.0, 9.5)  # head frame
FACE_C, FACE_R = (-16.0, 0, -8.0), (8.0, 7.5, 8.0)
LIP_C, LIP_SIZE = (-22.0, 0, -10.0), (5.0, 16.0, 9.0)  # the square lip: a flat-fronted block wider than the face
FRONT_HORN = ((-18.0, 0, -1.5), 5.0, 24.0, -14.0)  # (base in the head frame, base radius, length, pitch: - leans forward)
REAR_HORN = ((-10.5, 0, 6.0), 4.0, 12.0, -4.0)
HORN_TIP_SHARE = 0.35
EAR_ROOT = (-1.0, 5.5, 5.0)  # head frame, mirrored on y
EAR_R = (2.2, 1.6, 4.5)
EAR_SPLAY = 18.0  # degrees each ear tips outward
EYE = (-12.0, 7.6, -2.0)
EAT_DIP = -40.0  # head pitch at the bottom of the graze
EAT_DROP = 6.0  # and the neck lowers the head this far, so the lip reaches the grass
CALF_HEAD_SCALE = 1.2
CALF_HORN_SCALE = 0.3  # a calf has only nubs
CALF_HUMP_SCALE = 0.6
CALF_EAT_DROP = 2.0  # the calf's bigger head already reaches the grass


def cone(name, radius, depth, loc, mat, parent=None, vertices=10):
    """A cone standing on its base at `loc`, blunt tip at +z. The tip keeps HORN_TIP_SHARE of the base radius: a point
    rasterises to no opaque pixel, so a sharp tip would put the analytic top of the model above its drawn top."""
    bpy.ops.mesh.primitive_cone_add(vertices=vertices, radius1=radius, radius2=radius * HORN_TIP_SHARE, depth=depth,
                                    location=(loc[0], loc[1], loc[2] + depth / 2))
    obj = bpy.context.active_object
    obj.name = name
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _build_body(root, skin, dust, leg, dark):
    ellipsoid("body", BODY_R, BODY_C, skin, root, segments=16, rings=9)
    ellipsoid("belly", BELLY_R, (BODY_C[0], 0, BODY_C[2] - BELLY_DROP), leg, root, segments=14, rings=7)
    ellipsoid("hump", HUMP_R, HUMP_C, dust, root, segments=12, rings=7)
    ellipsoid("neck", NECK_R, NECK_C, skin, root, segments=12, rings=7)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (*LEG_W, LEG_TOP_Z + 2.0), (0, 0, -LEG_TOP_Z / 2 + 1.0), leg, hip)
    tail = empty("tail", (31.0, 0, 34.0), root)
    box("tail_mesh", (1.8, 1.8, 13.0), (0.8, 0, -6.5), skin, tail)
    box("tail_tuft", (3.0, 3.0, 4.0), (0.8, 0, -14.0), dark, tail)


def _build_horn(head, name, spec, horn):
    base, radius, length, lean = spec
    pivot = empty(name, base, head)
    cone(name + "_mesh", radius, length, (0, 0, 0), horn, pivot)
    set_pitch(pivot, lean)


def _build_head(root, skin, horn, dark):
    head = empty("head", HEAD_PIVOT, root)
    ellipsoid("cranium", CRANIUM_R, CRANIUM_C, skin, head, segments=14, rings=8)
    ellipsoid("face", FACE_R, FACE_C, skin, head, segments=12, rings=7)
    box("lip", LIP_SIZE, LIP_C, skin, head)
    _build_horn(head, "horn_front", FRONT_HORN, horn)
    _build_horn(head, "horn_rear", REAR_HORN, horn)
    for sy in (-1, 1):
        ear = empty(f"ear_{sy}", (EAR_ROOT[0], sy * EAR_ROOT[1], EAR_ROOT[2]), head)
        ellipsoid(f"ear_{sy}_mesh", EAR_R, (0, 0, EAR_R[2] * 0.7), skin, ear, segments=8, rings=5)
        box(f"eye_{sy}", (1.8, 1.0, 1.6), (EYE[0], sy * EYE[1], EYE[2]), dark, head)


def build():
    skin, leg = material("rhino_skin", SKIN), material("rhino_leg", LEG)
    horn, dark = material("rhino_horn", HORN), material("rhino_dark", DARK)
    root = model_root()
    _build_body(root, skin, material("rhino_dust", DUST), leg, dark)
    _build_head(root, skin, horn, dark)


def juvenile(objs):
    """Calf proportions: a bigger head on the same legs, horn nubs and a low hump."""
    objs["head"].scale = (CALF_HEAD_SCALE,) * 3
    objs["hump"].scale = tuple(r * CALF_HUMP_SCALE for r in HUMP_R)
    for name in ("horn_front", "horn_rear"):
        objs[name].scale = (CALF_HORN_SCALE,) * 3
    objs["head"]["eat_drop"] = CALF_EAT_DROP


def _set_ears(objs, splay, pitch=0.0):
    for sy in (-1, 1):
        objs[f"ear_{sy}"].rotation_euler = (sy * math.radians(splay), math.radians(pitch), 0.0)


def _reset(objs):
    for name in HIPS:
        set_pitch(objs[name], 0)
    set_pitch(objs["head"], 0)
    objs["head"].location = HEAD_PIVOT
    set_pitch(objs["tail"], 0)
    _set_ears(objs, EAR_SPLAY)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walk":
        for name, phase in WALK_PHASE.items():
            set_pitch(objs[name], WALK_SWING * math.sin(t + phase))
        set_pitch(objs["head"], 3.0 * math.sin(2 * t))
        set_pitch(objs["tail"], 10.0 * math.sin(t))
    elif animation == "idle":
        # the ears swivel back and forward, the head lifts a little to sniff, the tail flicks
        _set_ears(objs, EAR_SPLAY, 30.0 * math.sin(t))
        set_pitch(objs["head"], 4.0 * (0.5 - 0.5 * math.cos(t)))
        set_pitch(objs["tail"], 25.0 * math.sin(t))
    elif animation == "eat":
        # graze: the head drops until the square lip is on the grass, crops, and lifts a little to chew
        reach = 0.5 - 0.5 * math.cos(t)
        set_pitch(objs["head"], EAT_DIP * (0.35 + 0.65 * reach))
        objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - objs["head"].get("eat_drop", EAT_DROP) * reach)
        _set_ears(objs, EAR_SPLAY + 6.0 * reach)
    else:
        raise KeyError(animation)
