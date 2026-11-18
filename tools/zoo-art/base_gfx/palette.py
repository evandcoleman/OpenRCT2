"""Palette helpers: pick engine palette indices by target colour; ramps and remap indices."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import zoo_palette  # noqa: E402

PALETTE = zoo_palette.standard_palette()
RGB_TO_INDEX = {rgb: i for i, rgb in enumerate(PALETTE)}
assert len(RGB_TO_INDEX) == 256, "palette has duplicate colours: exact-match import would be ambiguous"


def nearest(rgb):
    """Closest 'normal' palette index to rgb."""
    best = min(zoo_palette.allowed_entries(), key=lambda e: (sum((a - b) ** 2 for a, b in zip(e[1], rgb)), e[0]))
    return best[0]


# The ramps the M10 zoo objects are drawn from (test_base_gfx.CoherenceTests derives the set from their sprites):
# world art picks its colours here so the open base graphics and the zoo objects read as one style (D-2519).
WORLD_RAMPS = frozenset((0, 1, 2, 4, 5, 6, 8, 9, 10, 11, 13, 17))
RAMP_FIRST, RAMP_SIZE, RAMP_COUNT = 10, 12, 18


def _ramp_index(index):
    offset = index - RAMP_FIRST
    return offset // RAMP_SIZE if 0 <= offset < RAMP_SIZE * RAMP_COUNT else None


def nearest_world(rgb):
    """Closest index to rgb on one of the WORLD_RAMPS."""
    entries = [e for e in zoo_palette.allowed_entries() if _ramp_index(e[0]) in WORLD_RAMPS]
    best = min(entries, key=lambda e: (sum((a - b) ** 2 for a, b in zip(e[1], rgb)), e[0]))
    return best[0]


def ramp(*rgbs):
    """Distinct palette indices for each target colour, darkest first as given."""
    out = []
    for rgb in rgbs:
        index = nearest(rgb)
        if index not in out:
            out.append(index)
    return out


# Remap ranges: the engine recolours these when a sprite is drawn with a primary / secondary colour.
PRIMARY_REMAP = {"dark": 245, "mid": 248, "light": 250}      # 243..254, StandardPalette
SECONDARY_REMAP = {"dark": 204, "mid": 207, "light": 209}    # 202..213
