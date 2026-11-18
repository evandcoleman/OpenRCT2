"""Placeholder guest / staff figures (about 17 px tall), four facings, six walk frames.

Anchor = the feet point (peeps paint with offset {0,0,z} at the entity position, Paint.Staff.cpp:37), so the
figure stands on screen row -1 and the exported y offset is about -17. Sprite order for an animation is
`baseImage + direction + frame * 4` (Paint.Peep.cpp:33-39); direction d faces engine direction d
(0 = -x, 1 = +y, 2 = +x, 3 = -y), i.e. screen up-right, down-right, down-left, up-left. Shirt uses the
primary remap range and trousers the secondary one, so each guest is recoloured by the engine
(Paint.Staff.cpp: ImageId(base, tShirtColour)); skin, hair and shoes are fixed palette entries.
"""
import math

from . import palette, raster

FRAMES = 6
SKIN = palette.nearest((236, 190, 150))
SKIN_SHADE = palette.nearest((196, 150, 112))
HAIR = palette.nearest((60, 40, 24))
SHOE = palette.nearest((40, 36, 36))
HAT = palette.nearest_world((226, 170, 40))
VEST = palette.nearest_world((225, 230, 70))   # hi-vis yellow: clears every uniform colour
SHIRT, SHIRT_DARK = palette.PRIMARY_REMAP["mid"], palette.PRIMARY_REMAP["dark"]
TROUSER, TROUSER_DARK = palette.SECONDARY_REMAP["mid"], palette.SECONDARY_REMAP["dark"]

FACES_RIGHT = (True, True, False, False)   # screen-right for d = 0, 1
FACES_FRONT = (False, True, True, False)   # toward the camera for d = 1, 2


def _figure(direction, phase, walking, hat):
    s = raster.Sprite(64)
    right = FACES_RIGHT[direction]
    front = FACES_FRONT[direction]
    swing = round(math.sin(phase) * 1.5) if walking else 0
    stride = swing if right else -swing
    lift = 1 if walking and math.cos(phase) > 0.6 else 0
    # legs: two 2 px wide legs that swing against each other along the facing direction
    for base, shift, colour in ((-2, stride, TROUSER), (0, -stride, TROUSER_DARK)):
        x0 = base + shift
        s.rect(x0, -6 - (lift if shift > 0 else 0), x0 + 2, 0, colour)
        s.rect(x0, -1, x0 + 2, 0, SHOE)
    # torso
    s.rect(-3, -13, 3, -6, SHIRT)
    s.rect(-3, -9, 3, -6, SHIRT_DARK) if not front else s.rect(-3, -8, 3, -6, SHIRT_DARK)
    if hat:  # hi-vis vest stripe for staff
        s.rect(-3, -11, 3, -10, VEST)
    # arms swing against the legs
    s.rect(-4, -12 + (1 if swing > 0 else 0), -3, -7 + (1 if swing > 0 else 0), SKIN_SHADE)
    s.rect(3, -12 + (1 if swing < 0 else 0), 4, -7 + (1 if swing < 0 else 0), SKIN_SHADE)
    # head, shifted a pixel toward the facing side
    hx = 1 if right else -1
    s.rect(-2 + hx, -17, 2 + hx, -13, SKIN if front else HAIR)
    s.rect(-2 + hx, -17, 2 + hx, -16, HAIR)
    if front:
        s.rect(-1 + hx + (1 if right else 0), -15, 0 + hx + (1 if right else 0) + 1, -14, SKIN_SHADE)
    if hat:
        s.rect(-3 + hx, -18, 3 + hx, -17, HAT)
        s.rect(-2 + hx, -19, 2 + hx, -18, HAT)
    return s.crop()


def figure(direction, frame, walking, hat=False):
    phase = 2 * math.pi * frame / FRAMES
    return _figure(direction, phase, walking, hat)
