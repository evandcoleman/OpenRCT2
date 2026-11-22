"""Red panda (new species, A-redpanda): a stocky, arched body in saturated rust red on near-black legs and a dark belly,
a round head with a big white face mask (muzzle, cheeks and brows), white-rimmed ears and a dark red tear mark from each
eye down to the mouth, and a long, thick tail banded rust and dark red, held out low behind and curling up at the end.
Faces -x. About 24 units nose to rump plus a 15-unit tail; 12 high at the shoulder.

The cues a player reads at game zoom, in order: the white face on a rust body (no other walker has a pale head on a
red-orange coat), the banded tail longer than half the body (the capybara has none, the meerkat's is thin and
dark-tipped) and the dark legs. Idle stands alert with the head up and the tail lifted; eat sits back on the haunches
and chews a bamboo stalk held in the forepaws, the red panda's signature pose."""
import math

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

RUST = (0.8, 0.24, 0.05)  # the coat: saturated, so it quantises to the orange-red ramp, not the capybara's brown
RING = (0.3, 0.07, 0.025)  # dark red: tail bands and the tear marks
DARK = (0.05, 0.025, 0.015)  # legs and belly
WHITE = (0.98, 0.96, 0.9)  # face mask, brows and ear rims
EYE = (0.02, 0.015, 0.01)
BAMBOO = (0.28, 0.62, 0.14)
LEAF = (0.4, 0.78, 0.2)

HIP = (5.0, 0.0, 6.0)  # the torso pivots here when it sits back
LEG_TOP_Z = 5.5
FORE_PIVOT = (-9.0, 0.5)  # (x, z) relative to the torso: the forelegs ride on the torso so they lift when it sits
FORE_Y = 2.6
HIND = {"leg_hl": (5.5, -2.6), "leg_hr": (5.5, 2.6)}
FORE = ("leg_fl", "leg_fr")
TAIL_BASE = (9.0, 0.0, 9.0)
HEAD_PIVOT = (-13.0, 0.0, 5.0)  # relative to the torso


def build_head(torso, rust, white, ring, eye):
    head = empty("head", HEAD_PIVOT, torso)
    ellipsoid("head_mesh", (4.4, 4.4, 3.9), (-1.0, 0, 0.6), rust, head, segments=10, rings=6)
    ellipsoid("face", (3.0, 4.3, 2.8), (-3.0, 0, -0.3), white, head, segments=10, rings=5)  # muzzle and cheeks
    box("nose", (1.4, 1.6, 1.2), (-6.0, 0, 0.1), eye, head)
    for sy in (-1, 1):
        box(f"brow_{sy}", (1.6, 1.4, 1.0), (-3.8, sy * 1.8, 2.9), white, head)
        box(f"eye_{sy}", (1.2, 1.0, 1.2), (-4.4, sy * 1.8, 1.6), eye, head)
        box(f"tear_{sy}", (1.2, 1.0, 2.4), (-4.8, sy * 1.9, -0.4), ring, head)  # eye to mouth
        box(f"ear_{sy}", (1.4, 2.0, 2.6), (-0.2, sy * 3.0, 4.2), white, head)
        box(f"ear_in_{sy}", (0.6, 1.2, 1.6), (-0.95, sy * 3.0, 4.0), ring, head)


def build_tail(root, rust, ring):
    """Four bands and a dark tip on two joints, so the tail can droop at the root and curl up at the end."""
    tail = empty("tail", TAIL_BASE, root)
    box("tail_band_0", (3.6, 5.0, 4.8), (1.6, 0, 0), rust, tail)
    box("tail_band_1", (3.0, 5.2, 5.0), (4.9, 0, 0), ring, tail)
    end = empty("tail_end", (6.4, 0, 0), tail)
    box("tail_band_2", (3.4, 5.0, 4.6), (1.7, 0, 0), rust, end)
    box("tail_band_3", (3.0, 4.8, 4.4), (4.9, 0, 0), ring, end)
    box("tail_band_4", (2.6, 4.2, 4.0), (7.6, 0, 0), rust, end)
    box("tail_tip", (1.6, 3.2, 3.0), (9.6, 0, 0), ring, end)


def build_bamboo(root, stalk, leaf):
    """The stalk an eating panda holds up to its mouth; hidden in every other pose."""
    bamboo = empty("bamboo", (-8.5, 0, 0), root)
    box("bamboo_stalk", (1.2, 1.2, 15.0), (0, 0, 8.5), stalk, bamboo)
    box("bamboo_node", (1.6, 1.6, 0.6), (0, 0, 9.0), leaf, bamboo)
    ellipsoid("bamboo_leaves", (2.6, 1.6, 1.4), (-1.6, 0, 16.2), leaf, bamboo, segments=8, rings=4)


def build():
    rust, ring, dark = material("rp_rust", RUST), material("rp_ring", RING), material("rp_dark", DARK)
    white, eye = material("rp_white", WHITE), material("rp_eye", EYE)
    root = model_root()
    torso = empty("torso", HIP, root)
    ellipsoid("body", (8.2, 5.0, 4.8), (-4.4, 0, 2.6), rust, torso, segments=12, rings=7)
    ellipsoid("shoulders", (4.4, 4.6, 4.4), (-9.6, 0, 2.4), rust, torso, segments=10, rings=6)
    ellipsoid("belly", (7.0, 4.4, 2.6), (-4.8, 0, -0.4), dark, torso, segments=10, rings=5)
    build_head(torso, rust, white, ring, eye)
    for name, sy in zip(FORE, (-1, 1)):
        leg = empty(name, (FORE_PIVOT[0], sy * FORE_Y, FORE_PIVOT[1]), torso)
        box(name + "_mesh", (2.4, 2.2, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, leg)
    for name, (hx, hy) in HIND.items():
        leg = empty(name, (hx, hy, LEG_TOP_Z), root)
        box(name + "_mesh", (2.8, 2.4, LEG_TOP_Z), (0, 0, -LEG_TOP_Z / 2), dark, leg)
    build_tail(root, rust, ring)
    build_bamboo(root, material("rp_bamboo", BAMBOO), material("rp_leaf", LEAF))


def juvenile(objs):
    """Cub proportions (D-2007): a bigger head and a shorter tail on the same legs; feet stay on the ground."""
    objs["head"].scale = (1.3, 1.3, 1.3)
    objs["tail_end"].scale = (0.7, 1.0, 1.0)


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def reset(objs):
    objs["torso"].location = HIP
    for name in ("torso", "head", "tail", "tail_end") + FORE + tuple(HIND):
        set_pitch(objs[name], 0)
    set_visible(objs, "bamboo", False)


def pose_walk(objs, t):
    """A rolling amble: diagonal pairs swing, the head bobs and the tail sways behind."""
    swing = 28.0 * math.sin(t)
    for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
        set_pitch(objs[name], sign * swing)
    objs["torso"].location = (HIP[0], 0, HIP[2] + 0.3 * abs(math.sin(t)))
    set_pitch(objs["head"], 3.0 * math.sin(2 * t))
    set_pitch(objs["tail"], 10.0)
    objs["tail"].rotation_euler = (0.0, math.radians(10.0), math.radians(8.0 * math.sin(t)))
    set_pitch(objs["tail_end"], -16.0)


def pose_idle(objs, t):
    """Stands alert: head raised and turning a little, the tail lifted with its end curled up."""
    set_pitch(objs["torso"], 4.0)
    objs["head"].rotation_euler = (0.0, math.radians(12.0), math.radians(14.0 * math.sin(t)))
    set_pitch(objs["tail"], -6.0 + 4.0 * math.sin(t))
    set_pitch(objs["tail_end"], -22.0)


def pose_eat(objs, t):
    """Sits back on the haunches with a bamboo stalk held up in the forepaws, chewing at it."""
    set_pitch(objs["torso"], 40.0)
    for name in FORE:
        set_pitch(objs[name], 80.0)
    set_pitch(objs["head"], -(30.0 - 8.0 * math.cos(t)))
    set_pitch(objs["tail"], 14.0)
    set_pitch(objs["tail_end"], -10.0)
    set_visible(objs, "bamboo", True)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs)
    if animation == "walk":
        pose_walk(objs, t)
    elif animation == "idle":
        pose_idle(objs, t)
    elif animation == "eat":
        pose_eat(objs, t)
    else:
        raise KeyError(animation)
