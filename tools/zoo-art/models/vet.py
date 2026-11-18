"""Vet (M11, D-2113): a long coat to the knee in the staff colour (one primary recolour mask, light blue by
default), a round navy scrub cap and navy scrub trousers, white shoes, bare hands and face, and a brown bag in the
left hand. Faces -x. About 30 units tall, the keeper's build. Apart from the keeper at zoom 0 by shape, not only
colour: the coat skirt hides the thighs where the keeper shows khaki, the cap has no peak, and the bag hangs below
the hand. The navy cap keeps a second tone at the top of the sprite at zoom 2, where the coat would otherwise be
nine pixels in ten (D-2008)."""
import math

from models.blender_helpers import box, cylinder, ellipsoid, empty, material, model_root, set_pitch

# A mid grey: masked pixels take the staff colour's shade by luminance (D-2012), as the keeper's shirt does.
UNIFORM = (0.5, 0.5, 0.5)
SCRUBS = (0.1, 0.13, 0.28)
SKIN = (0.87, 0.67, 0.5)
SHOE = (0.86, 0.86, 0.84)
BAG = (0.33, 0.18, 0.08)
HIP_Z, SHOULDER_Z = 12.0, 21.0
SKIRT_DROP = 5.0  # the coat hangs this far below the hips (to z 7, at the knee)


def build():
    coat, scrubs, skin = material("vet_coat", UNIFORM, remap="primary"), material("vet_scrubs", SCRUBS), material("vet_skin", SKIN)
    shoe, bag = material("vet_shoe", SHOE), material("vet_bag", BAG)
    root = model_root()
    for side, y in (("l", -2.1), ("r", 2.1)):
        leg = empty(f"leg_{side}", (0, y, HIP_Z), root)
        box(f"leg_{side}_mesh", (3.2, 3.2, 9.6), (0, 0, -4.8), scrubs, leg)
        box(f"shoe_{side}", (4.4, 3.6, 2.2), (-0.6, 0, -10.9), shoe, leg)
        arm = empty(f"arm_{side}", (0, y * 2.5, SHOULDER_Z), root)
        box(f"arm_{side}_mesh", (2.6, 2.6, 8.5), (0, 0, -4.2), coat, arm)
        box(f"hand_{side}", (2.0, 2.0, 2.0), (0, 0, -9.3), skin, arm)
        if side == "l":
            box("bag", (3.4, 1.8, 2.6), (0, 0, -11.6), bag, arm)
    torso = empty("torso", (0, 0, HIP_Z), root)
    box("torso_mesh", (4.8, 8.2, 10.0), (0, 0, 5.0), coat, torso)
    box("coat_skirt", (5.2, 8.6, SKIRT_DROP), (0, 0, -SKIRT_DROP / 2), coat, torso)
    head = empty("head", (0, 0, SHOULDER_Z + 0.5), root)
    ellipsoid("head_mesh", (3.3, 3.3, 3.5), (0, 0, 3.0), skin, head, segments=8, rings=5)
    cylinder("cap", 3.7, 2.0, (0, 0, 6.0), scrubs, head, vertices=10)


def _reset(objs):
    for name in ("leg_l", "leg_r", "arm_l", "arm_r", "torso", "head"):
        set_pitch(objs[name], 0)
    objs["leg_l"].location = (0, -2.1, HIP_Z)
    objs["leg_r"].location = (0, 2.1, HIP_Z)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walking":
        s = 28.0 * math.sin(t)
        set_pitch(objs["leg_l"], s)
        set_pitch(objs["leg_r"], -s)
        # the bag arm swings less
        set_pitch(objs["arm_l"], -0.4 * s)
        set_pitch(objs["arm_r"], 0.8 * s)
    elif animation == "watchRide":
        # hand to brow, small head sway
        set_pitch(objs["arm_r"], 125.0 + 6.0 * math.sin(t))
        set_pitch(objs["head"], 4.0 * math.sin(t))
    elif animation == "drowning":
        set_pitch(objs["arm_l"], 150.0 + 20.0 * math.sin(t))
        set_pitch(objs["arm_r"], 150.0 - 20.0 * math.sin(t))
        set_pitch(objs["torso"], -8.0)
    elif animation == "staffWatering":  # reused as "treat": lean in, examine with the free hand
        set_pitch(objs["torso"], -10.0)
        set_pitch(objs["head"], -8.0)
        set_pitch(objs["arm_r"], 60.0 + 20.0 * math.sin(t))
        set_pitch(objs["arm_l"], 15.0)
    elif animation == "hanging":
        # lifted by the cursor: arms up, legs dangling and swaying (direction independent)
        set_pitch(objs["arm_l"], 170.0)
        set_pitch(objs["arm_r"], 170.0)
        set_pitch(objs["leg_l"], 8.0 * math.sin(t))
        set_pitch(objs["leg_r"], -8.0 * math.sin(t))
    else:
        raise KeyError(animation)
