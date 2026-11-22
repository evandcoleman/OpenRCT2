"""Hippopotamus (new species, Art-hippo, D-3654): a huge low barrel on four short stumpy legs, a massive square head
with a broad muzzle, the eyes, ears and nostrils raised in bumps along the top of the head (so they clear the water
together), and a short flat tail. Warm slate grey-brown skin: lit faces on ramp 17's darker taupes, shade on ramp 0's
dark slate, so it reads darker and greyer than the rhino's light ramp-17 taupe and warmer than the elephant's blue-grey
ramp 0. Pink lips, nostril bumps, lower jaw, inner ears and belly band on the dusky-pink ramp 4. Faces -x. About 85
units from muzzle to rump and 40 tall at the ears.

The walk moves the legs in diagonal pairs, the idle is the hippo's yawn (the jaw drops to show the pink mouth, the
ears flick), and the eat animation lowers the head to crop the grass with the lips.

Swim (D-3660): the classic hippo in the water. The body sinks until only a low hump of back clears the surface, while
the head rides high on the submerged neck, tipped nose-up, its wet hide a shade darker: the broad muzzle with its pink lips and nostril bumps, the
two eye knobs, the crown and the two small ears all stand out of the water (rise share 0.39-0.56 of standing). An open
ring of white foam, a band with no fill, lies on the surface round the long body, so the hippo is drawn over the
water rather than over a disc. render_sprites cuts every mesh at z = 0. The eight-frame cycle is a slow walk along the
bottom: the body bobs, the head nods, the ears flick and the ring breathes outward. A calf's bigger head is carried no
higher than its mother's. The land frames are unchanged: the rig sits at the origin for them."""
import math

import bpy

from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SKIN = (0.215, 0.175, 0.155)  # warm slate grey-brown: lit faces snap to ramp 17's darker taupes, shade to ramp 0's slate
SKIN_WET = (0.17, 0.13, 0.10)  # swimming, the wet hide is darker but stays warm (ramp 17's darker taupes, not the
# slate ramp 0): the tiny capybara pup and penguin chick are judged on mean colour alone, and both are lighter
SKIN_DARK = (0.10, 0.085, 0.08)  # legs, ears and the tail tuft a step darker: ramp 0's dark slate
PINK = (0.78, 0.42, 0.42)  # the lower jaw, lips and belly: dusky pink, ramp 4
MOUTH = (0.48, 0.12, 0.14)  # inside the yawning mouth
DARK = (0.03, 0.025, 0.06)  # eyes and nostrils
TUSK = (0.80, 0.42, 0.42)  # the short canine tips show pinkish-ivory against the dark mouth
FOAM = (1.0, 0.97, 0.92)  # the ring of broken water: white, as every swimmer's

BODY_C = (4.0, 0, 21.0)
BODY_R = (32.0, 17.0, 15.0)
BELLY_C = (4.0, 0, 13.0)
BELLY_R = (27.0, 16.2, 8.0)  # the pink underside shows as a band along the lower flanks
HIPS = {"leg_fl": (-16.0, -9.0), "leg_fr": (-16.0, 9.0), "leg_hl": (21.0, -9.0), "leg_hr": (21.0, 9.0)}
LEG_TOP_Z = 12.0  # short: the belly hangs about 6 units off the ground
LEG_W = (10.0, 9.0)
WALK_SWING = 16.0  # diagonal pairs: fore-left with hind-right, fore-right with hind-left

HEAD_PIVOT = (-24.0, 0, 27.0)  # the neck: the head pitches about it
JAW_HINGE = (-4.0, 0, -4.0)  # head frame
EYE_TOP = 10.6  # head frame: the top of the eye bumps, the head's highest point bar the ears
SWIM_Z = -33.0  # the rig's depth while swimming: the crown of the back rides about 3 units out of the water
SWIM_HEAD_LIFT = 4.5  # the head is carried high on the submerged neck: muzzle, nostrils, eyes and ears all clear
SWIM_HEAD_PITCH = 10.0  # nose up, so the muzzle bump and nostrils come level with the eyes
GRAZE_DROP = 8.0  # the neck lowers this far at the bottom of the graze, so the lips reach the grass
YAWN = 32.0  # degrees the jaw drops at the top of the yawn
FOAM_CENTRE_X = -15.0  # the ring runs from in front of the muzzle to behind the rump
FOAM_R = (34.0, 14.5)  # encloses the muzzle's waterline too: a sliver of snout outside it is a sub-pixel
# lowest point that a calf's frames cannot draw (the waterline guard)
FOAM_BAND = 3.0  # the ring's width: a band of foam, open in the middle so the water (and the hippo) show through
# The rim at full swell, -15 - 34 * 1.04 = -50.4 units (15.6 world at modelScale 0.31), stays inside the 16-unit half
# tile: every vertex on the z = 0 cut is a ground contact (verify_sprites)
FOAM_SEGMENTS = 32
CALF_HEAD_SCALE = 1.2
CALF_GRAZE_LIFT = 10.0  # per unit of extra head scale: the calf's jaw stays on the grass (2 units less stoop)


def _build_body(rig, skin, skin_dark, pink):
    body = ellipsoid("body", BODY_R, BODY_C, skin, rig, segments=16, rings=9)
    ellipsoid("belly", BELLY_R, BELLY_C, pink, rig, segments=16, rings=8)
    for name, (hx, hy) in HIPS.items():
        hip = empty(name, (hx, hy, LEG_TOP_Z), rig)
        box(name + "_mesh", (*LEG_W, LEG_TOP_Z + 2.0), (0, 0, -(LEG_TOP_Z + 2.0) / 2 + 1.0), skin_dark, hip)
    tail = empty("tail", (35.5, 0, 25.0), rig)
    box("tail_mesh", (2.0, 4.0, 8.0), (0.8, 0, -4.0), skin, tail)
    box("tail_tuft", (2.4, 4.4, 2.4), (0.8, 0, -8.6), skin_dark, tail)
    return body


def _build_head(rig, skin, skin_dark, pink, mouth, dark, tusk):
    head = empty("head", HEAD_PIVOT, rig)
    ellipsoid("cranium", (11.0, 10.5, 9.0), (-4.0, 0, 1.0), skin, head, segments=14, rings=8)
    ellipsoid("muzzle", (9.5, 11.5, 6.0), (-15.0, 0, 0.0), skin, head, segments=14, rings=8)
    # the pink lips round the front of the muzzle: they clear the surface when swimming, so the wet hippo carries pink
    ellipsoid("lips", (5.5, 12.0, 3.8), (-21.5, 0, -1.0), pink, head, segments=12, rings=6)
    for sy in (-1, 1):
        ellipsoid(f"nostril_bump_{sy}", (2.6, 2.6, 2.2), (-20.0, sy * 4.2, 4.6), pink, head, segments=8, rings=5)  # pink-tinged
        box(f"nostril_{sy}", (1.4, 1.6, 0.8), (-20.6, sy * 4.2, 6.6), dark, head)
        ellipsoid(f"eye_bump_{sy}", (2.8, 2.8, 2.6), (-5.0, sy * 6.0, 8.0), skin, head, segments=8, rings=5)
        box(f"eye_{sy}", (1.6, 1.0, 1.4), (-7.0, sy * 7.6, 8.6), dark, head)
        ear = empty(f"ear_{sy}", (2.0, sy * 5.6, 9.5), head)
        ellipsoid(f"ear_{sy}_mesh", (1.3, 1.0, 2.2), (0, 0, 1.6), skin_dark, ear, segments=8, rings=4)
        ellipsoid(f"ear_{sy}_inner", (0.8, 0.6, 1.6), (-0.7, 0, 1.8), pink, ear, segments=6, rings=4)  # pink edge
    jaw = empty("jaw", JAW_HINGE, head)
    ellipsoid("jaw_mesh", (11.5, 10.8, 4.6), (-9.0, 0, -1.2), pink, jaw, segments=14, rings=7)
    box("mouth_mesh", (14.0, 15.0, 1.6), (-9.5, 0, 2.6), mouth, jaw)  # hidden by the muzzle until the jaw drops
    for sy in (-1, 1):
        box(f"tusk_{sy}", (1.6, 1.6, 3.4), (-18.0, sy * 6.4, 3.6), tusk, jaw)


def _foam_ring(name, mat, parent):
    """A flat elliptical band of foam, FOAM_BAND wide, centred on z = 0 (the cut keeps its top half): a ring, not a disc,
    so the animal inside it is drawn over open water."""
    outer, inner = FOAM_R, (FOAM_R[0] - FOAM_BAND, FOAM_R[1] - FOAM_BAND)
    angles = [2 * math.pi * k / FOAM_SEGMENTS for k in range(FOAM_SEGMENTS)]
    verts = [(rx * math.cos(a), ry * math.sin(a), z) for z in (-0.6, 0.6) for rx, ry in (outer, inner) for a in angles]
    n = FOAM_SEGMENTS
    ring = lambda layer, k: layer * n + k % n  # noqa: E731 (layer: 0 outer-low, 1 inner-low, 2 outer-high, 3 inner-high)
    faces = []
    for k in range(n):
        for a, b in ((0, 1), (2, 3), (0, 2), (1, 3)):  # bottom, top, outer wall, inner wall
            faces.append((ring(a, k), ring(a, k + 1), ring(b, k + 1), ring(b, k)))
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _build_foam(root, foam):
    ripple = empty("ripple", (FOAM_CENTRE_X, 0, 0), root)
    _foam_ring("foam", foam, ripple)


def build():
    skin, skin_dark = material("hip_skin", SKIN), material("hip_skin_dark", SKIN_DARK)
    pink, mouth = material("hip_pink", PINK), material("hip_mouth", MOUTH)
    dark, tusk = material("hip_dark", DARK), material("hip_tusk", TUSK)
    root = model_root()
    rig = empty("rig", (0, 0, 0), root)  # the whole hippo: lowered into the water to swim, at the origin on land
    _build_body(rig, skin, skin_dark, pink)
    _build_head(rig, skin, skin_dark, pink, mouth, dark, tusk)
    _build_foam(root, material("hip_foam", FOAM))


def juvenile(objs):
    """Calf proportions: a bigger head on the same legs, feet on the ground."""
    objs["head"].scale = (CALF_HEAD_SCALE,) * 3


def set_visible(objs, name, visible):
    objs[name].hide_render = not visible
    for child in objs[name].children_recursive:
        child.hide_render = not visible


def _set_ears(objs, degrees):
    for sy in (-1, 1):
        objs[f"ear_{sy}"].rotation_euler = (sy * math.radians(degrees), 0.0, 0.0)


def _set_skin(rgb):
    bpy.data.materials["hip_skin"].diffuse_color = (*rgb, 1.0)


def _reset(objs):
    _set_skin(SKIN)
    objs["rig"].location = (0, 0, 0)
    objs["ripple"].scale = (1, 1, 1)
    set_visible(objs, "ripple", False)
    objs["head"].location = HEAD_PIVOT
    objs["body"].scale = BODY_R
    for name in HIPS:
        set_pitch(objs[name], 0)
    for name in ("head", "jaw", "tail"):
        set_pitch(objs[name], 0)
    _set_ears(objs, 0)


def pose_swim(objs, t):
    """Low in the water: eyes, ears, nostrils and a hump of back out; the body bobs and the foam breathes."""
    set_visible(objs, "ripple", True)
    _set_skin(SKIN_WET)
    objs["rig"].location = (0, 0, SWIM_Z + 0.4 * math.sin(t))
    grown = objs["head"].scale[2] - 1.0  # 0 for an adult, 0.2 for a calf: its bigger head is carried no higher
    objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] + SWIM_HEAD_LIFT - grown * EYE_TOP)
    set_pitch(objs["head"], SWIM_HEAD_PITCH + 1.0 * math.sin(t + math.pi / 2))
    _set_ears(objs, 12.0 * max(0.0, math.sin(2 * t)))  # a flick to shake off the water
    for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
        set_pitch(objs[name], sign * WALK_SWING * math.sin(t))  # under the water, cut away; kept for the truth
    swell = 0.5 + 0.5 * math.sin(t)  # the ring breathes out from its rest size, never in past it
    objs["ripple"].scale = (1.0 + 0.04 * swell, 1.0 + 0.10 * swell, 1.0)


def pose(objs, animation, frame, frames):
    t = 2 * math.pi * frame / frames
    _reset(objs)
    if animation == "walk":
        for name, sign in (("leg_fl", 1), ("leg_hr", 1), ("leg_fr", -1), ("leg_hl", -1)):
            set_pitch(objs[name], sign * WALK_SWING * math.sin(t))
        set_pitch(objs["head"], 2.0 * math.sin(2 * t))
        set_pitch(objs["tail"], 10.0 * math.sin(t))
    elif animation == "idle":
        # the yawn: the head tips up as the jaw drops wide, the ears flick, then it all closes again
        gape = 0.5 - 0.5 * math.cos(t)
        set_pitch(objs["head"], 10.0 * gape)
        set_pitch(objs["jaw"], -YAWN * gape)
        _set_ears(objs, 15.0 * gape)
        objs["body"].scale = (BODY_R[0], BODY_R[1], BODY_R[2] * (1.0 + 0.02 * gape))
    elif animation == "eat":
        # graze: the head drops to the grass and the lips crop it, then it lifts a little to chew
        reach = 0.5 - 0.5 * math.cos(t)
        grown = objs["head"].scale[2] - 1.0  # a calf's bigger head reaches the grass with less stoop
        drop = GRAZE_DROP - grown * CALF_GRAZE_LIFT
        objs["head"].location = (HEAD_PIVOT[0], 0, HEAD_PIVOT[2] - drop * reach)  # the short neck stoops
        set_pitch(objs["head"], -(18.0 + 16.0 * reach))
        set_pitch(objs["jaw"], -6.0 * abs(math.sin(2 * t)))
    elif animation == "swim":
        pose_swim(objs, t)
    else:
        raise KeyError(animation)
