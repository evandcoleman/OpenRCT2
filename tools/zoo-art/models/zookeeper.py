"""Zookeeper (M10 final, D-2005): a shirt with sleeves and a peaked cap in the staff colour (a primary recolour mask,
dark green by default), khaki trousers, black boots and belt, bare hands and face. Faces -x. About 30 units tall.
The cap and shirt over khaki keep the keeper apart from guests at 18 px (D-1603), and the player's staff colour
now shows on the uniform."""
import math

from models.blender_helpers import box, cylinder, ellipsoid, empty, material, model_root, set_pitch

# A mid grey: masked pixels take the staff colour's shade by luminance (D-2012), so the lit and shaded faces land on
# the middle of its 12-step ramp.
UNIFORM = (0.5, 0.5, 0.5)
KHAKI = (0.62, 0.53, 0.33)
SKIN = (0.87, 0.67, 0.5)
BOOT = (0.06, 0.05, 0.04)
HIP_Z, SHOULDER_Z = 12.0, 21.0


def build():
    shirt, khaki, skin = material("zk_shirt", UNIFORM, remap="primary"), material("zk_khaki", KHAKI), material("zk_skin", SKIN)
    boot = material("zk_boot", BOOT)
    root = model_root()
    for side, y in (("l", -2.1), ("r", 2.1)):
        leg = empty(f"leg_{side}", (0, y, HIP_Z), root)
        box(f"leg_{side}_mesh", (3.4, 3.4, 9.6), (0, 0, -4.8), khaki, leg)
        box(f"boot_{side}", (4.6, 3.8, 2.6), (-0.6, 0, -10.7), boot, leg)
        arm = empty(f"arm_{side}", (0, y * 2.5, SHOULDER_Z), root)
        box(f"arm_{side}_mesh", (2.6, 2.6, 8.5), (0, 0, -4.2), shirt, arm)
        box(f"hand_{side}", (2.0, 2.0, 2.0), (0, 0, -9.3), skin, arm)
    torso = empty("torso", (0, 0, HIP_Z), root)
    box("torso_mesh", (4.6, 8.0, 10.0), (0, 0, 5.0), shirt, torso)
    box("belt", (4.9, 8.3, 1.2), (0, 0, 0.8), boot, torso)
    head = empty("head", (0, 0, SHOULDER_Z + 0.5), root)
    ellipsoid("head_mesh", (3.3, 3.3, 3.5), (0, 0, 3.0), skin, head, segments=8, rings=5)
    cylinder("cap_crown", 3.6, 2.8, (0, 0, 6.6), shirt, head, vertices=10)
    box("cap_peak", (3.6, 5.0, 0.8), (-4.6, 0, 5.6), shirt, head)


def _reset(objs):
    for name in ("leg_l", "leg_r", "arm_l", "arm_r", "torso", "head"):
        set_pitch(objs[name], 0)
    objs["leg_l"].location = (0, -2.1, HIP_Z)
    objs["leg_r"].location = (0, 2.1, HIP_Z)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walking":
        s = 32.0 * math.sin(t)
        set_pitch(objs["leg_l"], s)
        set_pitch(objs["leg_r"], -s)
        set_pitch(objs["arm_l"], -0.8 * s)
        set_pitch(objs["arm_r"], 0.8 * s)
    elif animation == "watchRide":
        # hand to brow, small head sway
        set_pitch(objs["arm_r"], 125.0 + 6.0 * math.sin(t))
        set_pitch(objs["head"], 4.0 * math.sin(t))
    elif animation == "drowning":
        set_pitch(objs["arm_l"], 150.0 + 20.0 * math.sin(t))
        set_pitch(objs["arm_r"], 150.0 - 20.0 * math.sin(t))
        set_pitch(objs["torso"], -8.0)
    elif animation == "staffWatering":  # reused as "feed": scoop forward and back
        set_pitch(objs["arm_r"], 45.0 + 35.0 * math.sin(t))
        set_pitch(objs["arm_l"], 20.0)
        set_pitch(objs["torso"], -6.0 * (1 + math.sin(t)) / 2)
    elif animation == "hanging":
        # lifted by the cursor: arms up, legs dangling and swaying (direction independent)
        set_pitch(objs["arm_l"], 170.0)
        set_pitch(objs["arm_r"], 170.0)
        set_pitch(objs["leg_l"], 8.0 * math.sin(t))
        set_pitch(objs["leg_r"], -8.0 * math.sin(t))
    else:
        raise KeyError(animation)
