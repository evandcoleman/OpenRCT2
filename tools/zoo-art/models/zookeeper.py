"""Placeholder zookeeper: dark wide-brim hat, pale khaki shirt, dark green trousers, black boots. Faces -x. About
30 units tall. The dark hat over skin and the light-over-dark uniform keep the keeper apart from guests at 18 px
(D-1603)."""
import math

from models.blender_helpers import box, cylinder, ellipsoid, empty, material, model_root, set_pitch

KHAKI = (0.92, 0.82, 0.52)
TROUSERS = (0.14, 0.24, 0.12)
HAT = (0.24, 0.13, 0.05)
SKIN = (0.87, 0.67, 0.5)
BOOT = (0.06, 0.05, 0.04)
HIP_Z, SHOULDER_Z = 12.0, 21.0


def build():
    khaki, trousers, hat = material("zk_khaki", KHAKI), material("zk_trousers", TROUSERS), material("zk_hat", HAT)
    skin, boot = material("zk_skin", SKIN), material("zk_boot", BOOT)
    root = model_root()
    for side, y in (("l", -2.1), ("r", 2.1)):
        leg = empty(f"leg_{side}", (0, y, HIP_Z), root)
        box(f"leg_{side}_mesh", (3.4, 3.4, 9.6), (0, 0, -4.8), trousers, leg)
        box(f"boot_{side}", (4.6, 3.8, 2.6), (-0.6, 0, -10.7), boot, leg)
        arm = empty(f"arm_{side}", (0, y * 2.5, SHOULDER_Z), root)
        box(f"arm_{side}_mesh", (2.6, 2.6, 8.5), (0, 0, -4.2), khaki, arm)
        box(f"hand_{side}", (2.0, 2.0, 2.0), (0, 0, -9.3), skin, arm)
    torso = empty("torso", (0, 0, HIP_Z), root)
    box("torso_mesh", (4.6, 8.0, 10.0), (0, 0, 5.0), khaki, torso)
    box("belt", (4.9, 8.3, 1.2), (0, 0, 0.8), boot, torso)
    head = empty("head", (0, 0, SHOULDER_Z + 0.5), root)
    ellipsoid("head_mesh", (3.3, 3.3, 3.5), (0, 0, 3.0), skin, head, segments=8, rings=5)
    cylinder("hat_brim", 5.4, 0.8, (0, 0, 5.8), hat, head, vertices=10)
    cylinder("hat_crown", 3.4, 2.4, (0, 0, 7.2), hat, head, vertices=10)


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
