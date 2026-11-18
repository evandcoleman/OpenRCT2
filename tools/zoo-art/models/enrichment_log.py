"""Enrichment log (M14 final, D-2415): a hollow log lying on the ground, 22 units long (along x) and 7 across, centred on
the tile centre. Dark bark with three raised bark rings, pale cut wood at both ends around a dark hollow, and two moss
patches on top, so the log reads as a log (ends, grain, moss) rather than a brown bar. Each nested cylinder is a
little longer than the one outside it, so its end face shows. Quantised to the brown, ochre and green ramps
(`rampAllowlist`)."""
import math

from models.blender_helpers import cylinder, ellipsoid, material, model_root

BARK = (0.3, 0.19, 0.1)
BARK_RING = (0.16, 0.1, 0.05)
CUT = (0.86, 0.66, 0.36)
HOLLOW = (0.08, 0.05, 0.02)
MOSS = (0.24, 0.5, 0.1)
LENGTH, RADIUS, CUT_RADIUS, INNER_RADIUS = 22.0, 3.5, 3.3, 2.0
RING_XS = (-7.0, 0.0, 7.0)
MOSS_PATCHES = (((-3.5, 0.6, 6.4), (4.5, 2.6, 1.3)), ((6.0, -0.6, 6.5), (2.6, 2.0, 1.0)))


def _along_x(obj):
    obj.rotation_euler = (0.0, math.radians(90.0), 0.0)
    return obj


def build():
    bark, ring, cut = material("log_bark", BARK), material("log_ring", BARK_RING), material("log_cut", CUT)
    hollow, moss = material("log_hollow", HOLLOW), material("log_moss", MOSS)
    root = model_root()
    _along_x(cylinder("shell", RADIUS, LENGTH, (0, 0, RADIUS), bark, root, vertices=12))
    _along_x(cylinder("cut", CUT_RADIUS, LENGTH + 0.3, (0, 0, RADIUS), cut, root, vertices=12))
    _along_x(cylinder("hollow", INNER_RADIUS, LENGTH + 0.6, (0, 0, RADIUS), hollow, root, vertices=12))
    for i, x in enumerate(RING_XS):
        _along_x(cylinder(f"ring_{i}", RADIUS + 0.3, 1.0, (x, 0, RADIUS), ring, root, vertices=12))
    for i, (loc, radii) in enumerate(MOSS_PATCHES):
        ellipsoid(f"moss_{i}", radii, loc, moss, root, segments=8, rings=4)


def pose(objs, animation, frame, frames):
    """Static."""
