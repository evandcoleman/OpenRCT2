"""Meerkat (M10 final, D-2006): light sand coat with a cream belly and mid-brown back bands; near-black only on the
eye patches, ears, nose and tail tip. Faces -x. About 12 units long on all fours; the idle pose is the upright
sentinel, stretched tall on its hind legs and tail with the head level, so at zoom 0 it stands 10 px (0.55 of a
guest) while walking and eating stay low. Light coat plus dark markings is the light/dark structure D-2008 asks
for; D-1603's darker coat merged into one dark blob at zoom 1 and 2."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

FUR = (0.84, 0.6, 0.32)
FUR_PALE = (0.98, 0.86, 0.62)
BAND = (0.56, 0.38, 0.18)
DARK = (0.05, 0.035, 0.02)
HIP = (5.0, 0.0, 5.0)  # pivot of the upper body (hips)


def build():
    fur, pale, dark = material("mk_fur", FUR), material("mk_pale", FUR_PALE), material("mk_dark", DARK)
    band = material("mk_band", BAND)
    root = model_root()
    body = empty("torso", HIP, root)  # everything above the hips pivots together
    ellipsoid("body", (7.0, 3.2, 3.2), (-4.0, 0, 1.5), fur, body, segments=10, rings=6)
    ellipsoid("belly", (4.8, 2.4, 2.6), (-5.0, 0, 0.4), pale, body, segments=8, rings=5)
    for i, bx in enumerate((-1.0, -4.2)):
        ellipsoid(f"back_band_{i}", (1.3, 2.4, 1.4), (bx, 0, 3.7), band, body, segments=8, rings=4)
    head = empty("head", (-9.5, 0, 2.5), body)
    ellipsoid("head_mesh", (2.8, 2.2, 2.4), (-1.0, 0, 0.6), pale, head, segments=8, rings=5)
    box("snout", (2.2, 1.6, 1.6), (-3.6, 0, 0.0), pale, head)
    box("nose", (0.9, 1.1, 1.1), (-4.8, 0, 0.1), dark, head)
    for sy in (-1, 1):
        box(f"patch_{sy}", (2.8, 1.3, 2.2), (-2.0, sy * 1.8, 1.2), dark, head)
        box(f"ear_{sy}", (1.2, 1.0, 1.2), (0.4, sy * 1.8, 2.5), dark, head)
    for name, sy in (("arm_l", -2.2), ("arm_r", 2.2)):
        arm = empty(name, (-7.5, sy, 1.5), body)
        box(name + "_mesh", (1.4, 1.2, 4.6), (0, 0, -2.3), fur, arm)
    for name, sy in (("leg_hl", -2.2), ("leg_hr", 2.2)):
        leg = empty(name, (HIP[0], sy, HIP[2]), root)
        box(name + "_mesh", (2.4, 1.6, HIP[2]), (0, 0, -HIP[2] / 2), fur, leg)
        box(name + "_foot", (3.4, 1.6, 0.8), (-0.6, 0, -HIP[2] + 0.4), band, leg)
    tail = empty("tail", (6.0, 0, 3.5), root)
    box("tail_mesh", (8.0, 1.4, 1.2), (4.0, 0, -2.5), fur, tail)
    box("tail_tip", (3.6, 2.0, 2.0), (8.4, 0, -2.5), dark, tail)


PUP_FUR = (0.99, 0.9, 0.7)  # pale cream (M14, D-2408): a pup is lighter than any other young animal
PUP_BAND = (0.97, 0.8, 0.52)


def juvenile(objs):
    """Pup (D-2007, M14 D-2408): a bigger head on the same legs; feet stay on the ground. The coat goes pale cream
    with sand back bands, a sand tail tip and a thicker tail, so the dark eye patches are the only dark pixels and the pup reads as
    a light upright figure, never as a tan speck beside a hatchling tortoise."""
    objs["head"].scale = (1.2, 1.2, 1.2)
    fur, band = material("mk_pup_fur", PUP_FUR), material("mk_pup_band", PUP_BAND)
    for name, obj in objs.items():
        if obj.type != "MESH" or not obj.data.materials:
            continue
        current = obj.data.materials[0].name
        if current == "mk_fur":
            obj.data.materials[0] = fur
        elif current == "mk_band" or name == "tail_tip":
            obj.data.materials[0] = band
    # at pup size the 1.2-unit tail thins below a pixel and leaves its tip floating; a thicker tail stays joined
    objs["tail_mesh"].scale = (8.0, 2.4, 2.4)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    torso, head, tail = objs["torso"], objs["head"], objs["tail"]
    for name in ("leg_hl", "leg_hr", "arm_l", "arm_r"):
        set_pitch(objs[name], 0)
    set_pitch(torso, 0)
    set_pitch(head, 0)
    set_pitch(tail, 0)
    torso.location = HIP
    if animation == "walk":
        swing = 30.0 * math.sin(t)
        for name, sign in (("arm_l", 1), ("leg_hr", 1), ("arm_r", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * swing)
        set_pitch(head, 4.0 * math.sin(2 * t))
    elif animation == "idle":
        # sentinel: torso stretched almost upright on the hind legs and tail, paws tucked, head level and scanning
        set_pitch(torso, 84.0)
        torso.location = (HIP[0], 0.0, HIP[2] + 1.0)
        set_pitch(tail, 4.0)
        for name in ("arm_l", "arm_r"):
            set_pitch(objs[name], -84.0 + 30.0 + 4.0 * math.sin(t))
        objs["head"].rotation_euler = (0.0, math.radians(-84.0 + 4.0 * math.sin(t)), math.radians(18.0 * math.sin(t)))
    elif animation == "eat":
        set_pitch(torso, -(8.0 - 3.0 * math.cos(t)))
        set_pitch(head, -(55.0 - 15.0 * math.cos(t)))
    else:
        raise KeyError(animation)
