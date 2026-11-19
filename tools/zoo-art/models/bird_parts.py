"""Shared rig and poses for the M21c perching birds (scarlet macaw, kookaburra; D-3124).

A bird is authored perched, upright, facing -x, with its feet on z = 0. The feet are the point the engine draws at:
the sim's z for a perched bird is the perch top and for a flier the point on its flight arc (D-3109), so the anchor is
the feet in every pose, and in flight the tucked feet sit right under the body's centre so a landing does not shift
the bird sideways.

  rig        everything; slides forward in flight so the body's centre stays over the anchor
  body       the torso, pivoting at the hip (HIP above the feet); head, tail and folded wings hang off it
  head       turns and pecks, kept level against the body's lean
  tail       cocks; in flight it streams straight back
  shoulders  the wing root on the back; in flight it cancels the body's pitch, so the wings beat about the flight line
  wing_l / wing_r   the spread wings (flight only); wing_l is the -y wing
  fold_l / fold_r   the folded wings (hidden in flight)
  legs       the legs and feet; tucked flat under the belly in flight

Pitch follows blender_helpers.set_pitch: a positive angle swings -z toward -x, so a body built along +z leans its head
forward (-x) with a NEGATIVE pitch. Every pose keeps the lowest point at z = 0 (verify_sprites holds land frames to
0.6 units): in flight the downstroke stops before a wingtip drops to the tucked feet."""
import math
from typing import NamedTuple

from models.blender_helpers import empty, set_pitch


class Shape(NamedTuple):
    hip_z: float  # the body pivot above the feet
    body_centre: tuple  # (x, z) of the torso's centre in the body frame (upright)
    belly: float  # torso half-thickness front to back: in flight, the drop from its centre to the belly
    shoulder: tuple  # (x, z) of the wing root in the body frame
    tail_angle: float  # degrees below horizontal the tail is authored at (pointing back, +x)
    fly_clearance: float  # belly height above the feet in flight (the tucked legs fill it)


FLY_PITCH = -84.0  # the body lies (almost) level along the flight line, head forward
FLY_UP_DEG = 64.0  # top of the upstroke
FLY_DOWN_DEG = -24.0  # bottom of the downstroke


def set_roll(obj, degrees):
    """Rotate about the X axis: a wing along +y rises with a positive angle."""
    obj.rotation_euler = (math.radians(degrees), 0.0, 0.0)


def rotate_xz(x, z, pitch_deg):
    """Where a point (x, z) of a frame pitched by `pitch_deg` (set_pitch convention) lands in its parent."""
    a = math.radians(pitch_deg)
    return x * math.cos(a) + z * math.sin(a), -x * math.sin(a) + z * math.cos(a)


def make_rig(root, shape: Shape, head_pos: tuple, tail_pos: tuple) -> dict:
    rig = empty("rig", (0, 0, 0), root)
    body = empty("body", (0, 0, shape.hip_z), rig)
    sx, sz = shape.shoulder
    shoulders = empty("shoulders", (sx, 0, sz), body)
    return {
        "rig": rig, "body": body, "shoulders": shoulders,
        "head": empty("head", head_pos, body), "tail": empty("tail", tail_pos, body),
        "legs": empty("legs", (0, 0, 0), rig),
        "wing_l": empty("wing_l", (0, -0.8, 0), shoulders), "wing_r": empty("wing_r", (0, 0.8, 0), shoulders),
        "fold_l": empty("fold_l", (0, 0, 0), body), "fold_r": empty("fold_r", (0, 0, 0), body),
    }


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def reset(objs, shape: Shape):
    objs["rig"].location = (0, 0, 0)
    objs["body"].location = (0, 0, shape.hip_z)
    for name in ("rig", "body", "head", "tail", "shoulders"):
        set_pitch(objs[name], 0)
    objs["legs"].location = (0, 0, 0)
    objs["legs"].scale = (1, 1, 1)
    for name in ("wing_l", "wing_r"):
        set_roll(objs[name], 0)
        set_visible(objs, name, False)
    for name in ("fold_l", "fold_r", "legs"):
        set_visible(objs, name, True)


def lean(objs, body_pitch, head_extra=0.0):
    """Pitches the body and keeps the head level, plus `head_extra` (negative tips the bill down)."""
    set_pitch(objs["body"], body_pitch)
    set_pitch(objs["head"], -body_pitch + head_extra)


def pose_idle(objs, shape, t):
    """Perched upright; the head turns a little and the tail bobs."""
    lean(objs, 0.0, 6.0 * math.sin(t))
    set_pitch(objs["tail"], -4.0 * abs(math.sin(t)))  # only lifts: the tail already ends at the ground


def pose_walk(objs, shape, t):
    """A rolling, side-to-side hop-walk: the body leans forward and bobs; the feet stay on the ground."""
    bob = 0.7 * abs(math.sin(t))
    objs["body"].location = (0, 0, shape.hip_z - 0.9 + bob)
    lean(objs, -22.0 - 5.0 * math.sin(2 * t), 4.0)
    set_pitch(objs["tail"], -6.0 * abs(math.sin(t)))
    # the legs keep their length: the hip dips into the body instead, so the toes never thin to a sub-pixel sliver


def pose_eat(objs, shape, t):
    """Leans over and pecks: the head dips toward the feet and comes up again."""
    dip = 0.5 - 0.5 * math.cos(t)
    lean(objs, -30.0 - 12.0 * dip, -35.0 - 25.0 * dip)
    set_pitch(objs["tail"], 12.0)


def pose_fly(objs, shape, frame, frames):
    """Level flight: body along the flight line with the feet tucked under its centre, the wings beat a full stroke
    over the cycle (up, down, up) and the tail streams straight back."""
    t = 2 * math.pi * frame / frames
    for name in ("fold_l", "fold_r"):
        set_visible(objs, name, False)
    for name in ("wing_l", "wing_r"):
        set_visible(objs, name, True)
    cx, cz = rotate_xz(*shape.body_centre, FLY_PITCH)  # the torso centre relative to the hip, once level
    lift = 0.4 * math.sin(t)  # rises a touch on the downstroke
    objs["rig"].location = (-cx, 0, 0)
    objs["body"].location = (0, 0, shape.fly_clearance + shape.belly - cz + lift)
    set_pitch(objs["body"], FLY_PITCH)
    set_pitch(objs["head"], -FLY_PITCH)
    set_pitch(objs["tail"], -FLY_PITCH - shape.tail_angle - 4.0)  # back along the flight line, a little raised
    set_pitch(objs["shoulders"], -FLY_PITCH)  # the wing frame back to level
    mid, amp = (FLY_UP_DEG + FLY_DOWN_DEG) / 2, (FLY_UP_DEG - FLY_DOWN_DEG) / 2
    angle = mid + amp * math.cos(t)
    set_roll(objs["wing_r"], angle)
    set_roll(objs["wing_l"], -angle)
    objs["legs"].location = (cx, 0, 0)  # cancel the rig's slide: the feet stay on the anchor
    objs["legs"].scale = (1, 1, 0.3)


def pose(objs, shape, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    reset(objs, shape)
    if animation == "idle":
        pose_idle(objs, shape, t)
    elif animation == "walk":
        pose_walk(objs, shape, t)
    elif animation == "eat":
        pose_eat(objs, shape, t)
    elif animation == "fly":
        pose_fly(objs, shape, frame, frames)
    else:
        raise KeyError(animation)
