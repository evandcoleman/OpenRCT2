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
