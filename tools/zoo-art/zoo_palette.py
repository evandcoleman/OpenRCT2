"""Quantise RGBA pixels to the engine's StandardPalette (stdlib only).

The engine imports object PNGs in ImportMode::standard (ImageImporter.cpp CalculatePaletteIndex): a pixel
whose RGB is not exactly a palette entry becomes transparent. Rendered sprites are therefore quantised
here, at packaging time, so the committed PNGs are exactly what the game draws. The palette is parsed
from the engine source (src/openrct2/drawing/ImageImporter.h) so it cannot drift from the importer.

Only "normal" indices are used (ImageImporter::GetPaletteIndexType): special entries (0-9, 230-239, 255)
and all three remap ranges (primary 243-254, secondary 202-213, tertiary 46-57) are excluded, so an
animal never changes colour when drawn with a remap. Recolour masks come in M10.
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


@lru_cache(maxsize=1)
def allowed_entries() -> tuple:
    palette = standard_palette()
    return tuple((i, palette[i]) for i in range(PALETTE_SIZE) if index_type(i) == "normal")


@lru_cache(maxsize=None)
def nearest_rgb(rgb: tuple) -> tuple:
    """Closest allowed palette colour by squared RGB error; ties go to the lowest index."""
    best = min(allowed_entries(), key=lambda e: (sum((a - b) ** 2 for a, b in zip(e[1], rgb)), e[0]))
    return best[1]


def quantise_row(row: bytes) -> bytes:
    """RGBA row -> RGBA row with opaque pixels snapped to the palette (alpha 255), others cleared."""
    out = bytearray(len(row))
    for x in range(0, len(row), 4):
        if row[x + 3] >= ALPHA_OPAQUE_MIN:
            r, g, b = nearest_rgb((row[x], row[x + 1], row[x + 2]))
            out[x:x + 4] = bytes((r, g, b, 255))
    return bytes(out)
