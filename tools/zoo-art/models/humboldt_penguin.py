"""Humboldt penguin (M21b, D-3118): an upright egg-shaped bird, black on the back, head and flippers, white on the
belly, with the Humboldt's single black band across the chest, a white stripe that runs from above the eye round the
cheek to the throat, a pink bare patch at the base of a stout dark bill, and pink-and-black feet. Faces -x. About 24
units tall standing. Walk is a side-to-side waddle with the flippers held out; idle stands and flicks the flippers;
eat bends forward and pecks.

The juvenile is the first-year bird: grey-brown above, pale below, with no chest band and no face stripe (it has
neither until its first moult), so a chick is told from an adult at a glance.

Swim (M21b, D-3117): the bird lies flat in the water, head forward and just the black back and the head (with its
white stripe) above the surface; render_sprites cuts every mesh at z = 0 and a ring of pale foam sits on the surface.
The flippers stroke under the water; above it the head bobs and the foam pulses with the strokes."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

BLACK = (0.03, 0.035, 0.045)
WHITE = (0.96, 0.96, 0.94)
PINK = (0.93, 0.45, 0.48)
BILL = (0.16, 0.16, 0.17)
FOOT = (0.22, 0.2, 0.22)
JUV_BACK = (0.36, 0.36, 0.38)  # first-year plumage: grey above
JUV_BELLY = (0.85, 0.84, 0.8)
FOAM = (0.86, 0.94, 0.98)
FOAM_DARK = (0.52, 0.72, 0.84)

BODY_C = (0.0, 0.0, 10.5)
HEAD_PIVOT = (-0.6, 0.0, 18.5)
SHOULDER_Z = 15.0
SWIM_Z = -3.0  # with the body flat, the back rides about 3 units out of the water
SWIM_HEAD = (3.6, 0.0, 15.6)  # the neck lifts the head to the back line while swimming (local: +x is up when flat)


def build():
    black, white, pink = material("pg_black", BLACK), material("pg_white", WHITE), material("pg_pink", PINK)
    bill, foot = material("pg_bill", BILL), material("pg_foot", FOOT)
    foam, foam_dark = material("pg_foam", FOAM), material("pg_foam_dark", FOAM_DARK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the bird: rolled for the waddle, laid flat to swim
    torso = empty("torso", (0, 0, 2.0), rig)  # pivots at the feet for the waddle and the peck
    ellipsoid("body", (5.6, 5.4, 9.2), (BODY_C[0] + 0.4, 0, BODY_C[2] - 2.0), black, torso, segments=12, rings=8)
    ellipsoid("belly", (4.2, 4.9, 7.8), (BODY_C[0] - 2.0, 0, BODY_C[2] - 2.6), white, torso, segments=12, rings=8)
    ellipsoid("band", (1.2, 4.3, 1.1), (-5.2, 0, 12.0), black, torso, segments=10, rings=4)  # the chest band
    head = empty("head", (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - 2.0), torso)
    ellipsoid("head_mesh", (3.4, 3.2, 3.4), (-0.4, 0, 1.2), black, head, segments=10, rings=6)
    for sy in (-1, 1):
        # the white stripe: brow over the eye, curving down behind the cheek to the throat
        box(f"brow_{sy}", (3.4, 0.8, 0.9), (-1.0, sy * 2.75, 2.9), white, head)
        box(f"cheek_{sy}", (0.9, 0.8, 3.4), (0.9, sy * 2.75, 1.3), white, head)
        box(f"face_{sy}", (1.4, 0.7, 1.2), (-3.2, sy * 1.5, 1.1), pink, head)
    box("bill", (3.0, 1.6, 1.4), (-4.8, 0, 0.9), bill, head)
    for sy in (-1, 1):
        shoulder = empty(f"flipper_{sy}", (0.6, sy * 5.0, SHOULDER_Z - 2.0), torso)
        box(f"flipper_{sy}_mesh", (2.6, 0.9, 7.6), (0, 0, -3.6), black, shoulder)
        hip = empty(f"foot_{sy}", (-0.6, sy * 2.2, 2.0), rig)
        box(f"foot_{sy}_mesh", (3.8, 2.2, 1.0), (-1.4, 0, -1.5), foot, hip)
        box(f"leg_{sy}_mesh", (1.4, 1.6, 1.8), (0.0, 0, -0.5), pink, hip)
    tail = empty("tail", (5.2, 0, 3.0), torso)
    box("tail_mesh", (2.6, 3.0, 1.2), (1.0, 0, 0.0), black, tail)
    ripple = empty("ripple", (0, 0, 0), root)
    ellipsoid("foam", (12.0, 6.6, 0.5), (-1.5, 0, 0), foam, ripple, segments=16, rings=4)
    ellipsoid("foam_inner", (10.8, 6.0, 0.7), (-1.5, 0, 0), foam_dark, ripple, segments=16, rings=4)


def juvenile(objs):
    """First-year plumage (D-3118): grey-brown above, pale below, no chest band and no face stripe; a bigger head."""
    back, belly = material("pg_juv_back", JUV_BACK), material("pg_juv_belly", JUV_BELLY)
    for name in ("body", "head_mesh", "flipper_-1_mesh", "flipper_1_mesh", "tail_mesh"):
        objs[name].data.materials[0] = back
    objs["belly"].data.materials[0] = belly
    for name in ("band", "brow_-1", "brow_1", "cheek_-1", "cheek_1"):
        objs[name].hide_render = True
        objs[name]["zoo_hidden"] = True
    objs["head"].scale = (1.2, 1.2, 1.2)


def set_visible(objs, name, visible):
    for o in [objs[name]] + list(objs[name].children_recursive):
        o.hide_render = (not visible) or bool(o.get("zoo_hidden", False))


def reset(objs):
    objs["rig"].location = (0, 0, 0)
    objs["rig"].rotation_euler = (0, 0, 0)
    objs["torso"].rotation_euler = (0, 0, 0)
    objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - 2.0)
    set_pitch(objs["head"], 0)
    set_pitch(objs["tail"], 0)
    for sy in (-1, 1):
        objs[f"flipper_{sy}"].rotation_euler = (0, 0, 0)
        set_pitch(objs[f"foot_{sy}"], 0)
        set_visible(objs, f"foot_{sy}", True)
    set_visible(objs, "ripple", False)
    objs["ripple"].scale = (1, 1, 1)


def flipper_out(objs, degrees):
    """Both flippers swing away from the body by `degrees` (a roll about the bird's long axis)."""
    for sy in (-1, 1):
        objs[f"flipper_{sy}"].rotation_euler = (math.radians(-sy * degrees), 0, 0)


def pose_walk(objs, t):
    """The waddle: the whole bird rolls onto each foot in turn, flippers held out for balance."""
    objs["torso"].rotation_euler = (math.radians(7.0 * math.sin(t)), 0, 0)
    for sy, phase in ((-1, 0.0), (1, math.pi)):
        set_pitch(objs[f"foot_{sy}"], 14.0 * math.sin(t + phase))
    flipper_out(objs, 24.0)
    set_pitch(objs["head"], 3.0 * math.sin(2 * t))


def pose_idle(objs, t):
    """Stands; the flippers flick out and back, the head turns a touch."""
    flipper_out(objs, 8.0 + 10.0 * max(0.0, math.sin(t)))
    set_pitch(objs["head"], 4.0 * math.sin(t))


def pose_eat(objs, t):
    """Leans forward from the feet and pecks at the ground."""
    set_pitch(objs["torso"], 22.0)
    set_pitch(objs["head"], -(26.0 - 12.0 * math.cos(t)))
    flipper_out(objs, 14.0)


def pose_swim(objs, frame, frames):
    """Flat in the water, head forward; flippers stroke below the surface, the head bobs, the foam pulses."""
    t = 2 * math.pi * frame / frames
    rig = objs["rig"]
    set_visible(objs, "ripple", True)
    for sy in (-1, 1):
        set_visible(objs, f"foot_{sy}", False)  # trailing under the water
    rig.location = (8.0, 0, SWIM_Z + 0.3 * math.sin(t))
    set_pitch(rig, -90.0)  # lying forward: the belly (-x) is now down, the head forward
    objs["head"].location = SWIM_HEAD
    set_pitch(objs["head"], 80.0 + 6.0 * math.sin(t))  # head up out of the water, bill ahead
    for sy in (-1, 1):
        objs[f"flipper_{sy}"].rotation_euler = (math.radians(-sy * 30.0), math.radians(40.0 * math.sin(t)), 0)
    objs["ripple"].scale = (1.0 + 0.05 * math.sin(t), 1.0 + 0.08 * math.sin(t), 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs)
    if animation == "walk":
        pose_walk(objs, t)
    elif animation == "idle":
        pose_idle(objs, t)
    elif animation == "eat":
        pose_eat(objs, t)
    elif animation == "swim":
        pose_swim(objs, frame, frames)
    else:
        raise KeyError(animation)
