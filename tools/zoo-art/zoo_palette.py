"""Quantise RGBA pixels to the engine's StandardPalette (stdlib only).

The engine imports object PNGs in ImportMode::standard (ImageImporter.cpp CalculatePaletteIndex): a pixel
whose RGB is not exactly a palette entry becomes transparent. Rendered sprites are therefore quantised
here, at packaging time, so the committed PNGs are exactly what the game draws. The palette is parsed
from the engine source (src/openrct2/drawing/ImageImporter.h) so it cannot drift from the importer.

Only "normal" indices are used (ImageImporter::GetPaletteIndexType): special entries (0-9, 230-239, 255)
and all three remap ranges (primary 243-254, secondary 202-213, tertiary 46-57) are excluded, so an
animal never changes colour when drawn with a remap. A pixel under a recolour mask (M10, D-2012) is the one
exception: it goes to its channel's range, at the shade whose grey-ramp luma is nearest its own.
"""
import os
import re
from functools import lru_cache

HERE = os.path.dirname(os.path.abspath(__file__))
PALETTE_SOURCE = os.path.join(HERE, "..", "..", "src", "openrct2", "drawing", "ImageImporter.h")
PALETTE_SIZE = 256
ALPHA_OPAQUE_MIN = 128  # ImageImporter.cpp: alpha < 128 is transparent


def index_type(index: int) -> str:
    """Mirror of ImageImporter::GetPaletteIndexType."""
    if index <= 9 or 230 <= index <= 239 or index == 255:
        return "special"
    if 243 <= index <= 254:
        return "primaryRemap"
    if 202 <= index <= 213:
        return "secondaryRemap"
    if 46 <= index <= 57:
        return "tertiaryRemap"
    return "normal"


@lru_cache(maxsize=1)
def standard_palette() -> tuple:
    """((r, g, b), ...) for all 256 entries. Source entries are BGRA (BGRAColour)."""
    with open(PALETTE_SOURCE) as fh:
        text = fh.read()
    start = text.index("StandardPalette = {")
    body = text[start:text.index("} };", start)]
    body = re.sub(r"//[^\n]*", "", body)
    entries = re.findall(r"\{\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\}", body)
    if len(entries) != PALETTE_SIZE:
        raise SystemExit(f"{PALETTE_SOURCE}: expected {PALETTE_SIZE} palette entries, found {len(entries)}")
    return tuple((int(r), int(g), int(b)) for b, g, r, _a in entries)


RAMP_FIRST, RAMP_SIZE, RAMP_COUNT = 10, 12, 18  # the 12-shade ramps 10..225; ramp k starts at 10 + 12k


@lru_cache(maxsize=None)
def allowed_entries(ramps: "tuple | None" = None) -> tuple:
    """((index, rgb), ...) a pixel may snap to: every "normal" entry, or with `ramps` (M14, D-2403) only the normal
    entries of those 12-shade ramps. An asset whose shading would otherwise pick up the palette's tinted neighbours
    (the teal grey ramp under a warm stone, a dark red under a black stripe) lists the ramps it is painted in."""
    palette = standard_palette()
    normal = tuple((i, palette[i]) for i in range(PALETTE_SIZE) if index_type(i) == "normal")
    if ramps is None:
        return normal
    for ramp in ramps:
        first = RAMP_FIRST + RAMP_SIZE * ramp if isinstance(ramp, int) else -1
        if not 0 <= ramp < RAMP_COUNT or index_type(first) != "normal":
            raise ValueError(f"ramp allowlist: {ramp!r} is not a normal 12-shade ramp (0..{RAMP_COUNT - 1}, not 3 or 16)")
    return tuple((i, rgb) for i, rgb in normal if RAMP_FIRST <= i < RAMP_FIRST + RAMP_SIZE * RAMP_COUNT
                 and (i - RAMP_FIRST) // RAMP_SIZE in ramps)


@lru_cache(maxsize=None)
def nearest_rgb(rgb: tuple, ramps: "tuple | None" = None) -> tuple:
    """Closest allowed palette colour by squared RGB error; ties go to the lowest index."""
    best = min(allowed_entries(ramps), key=lambda e: (sum((a - b) ** 2 for a, b in zip(e[1], rgb)), e[0]))
    return best[1]


def quantise_row(row: bytes, ramps: "tuple | None" = None) -> bytes:
    """RGBA row -> RGBA row with opaque pixels snapped to the palette (alpha 255), others cleared."""
    out = bytearray(len(row))
    for x in range(0, len(row), 4):
        if row[x + 3] >= ALPHA_OPAQUE_MIN:
            r, g, b = nearest_rgb((row[x], row[x + 1], row[x + 2]), ramps)
            out[x:x + 4] = bytes((r, g, b, 255))
    return bytes(out)


# ---- recolour masks (M10, D-2012) -------------------------------------------------------------------------------

REMAP_FIRST = {"primary": 243, "secondary": 202, "tertiary": 46}
REMAP_SHADES = 12
REFERENCE_RAMP_FIRST = 10  # the grey ramp 10..21: remap shade k is drawn as bright as grey shade k


def luma(rgb) -> float:
    return 0.299 * rgb[0] + 0.587 * rgb[1] + 0.114 * rgb[2]


def mask_channel(pixel) -> "str | None":
    """Remap channel of a mask-render RGBA pixel (red primary, green secondary, blue tertiary), else None."""
    if pixel[3] < ALPHA_OPAQUE_MIN:
        return None
    hot = [c >= 128 for c in pixel[:3]]
    if hot.count(True) != 1:
        return None
    return ("primary", "secondary", "tertiary")[hot.index(True)]


@lru_cache(maxsize=None)
def remap_shade(value: int) -> int:
    """Shade 0..11 of a remap ramp for a pixel of luma `value`: the grey-ramp shade with the nearest luma."""
    palette = standard_palette()
    return min(range(REMAP_SHADES), key=lambda k: (abs(luma(palette[REFERENCE_RAMP_FIRST + k]) - value), k))


def remap_rgb(channel: str, rgb) -> tuple:
    return standard_palette()[REMAP_FIRST[channel] + remap_shade(round(luma(rgb)))]


def quantise_masked_row(row: bytes, mask_row: bytes, ramps: "tuple | None" = None) -> bytes:
    """quantise_row, except that opaque pixels under a mask channel take that channel's remap shade."""
    out = bytearray(quantise_row(row, ramps))
    for x in range(0, len(row), 4):
        if row[x + 3] < ALPHA_OPAQUE_MIN:
            continue
        channel = mask_channel(mask_row[x:x + 4])
        if channel is not None:
            out[x:x + 4] = bytes((*remap_rgb(channel, row[x:x + 3]), 255))
    return bytes(out)
