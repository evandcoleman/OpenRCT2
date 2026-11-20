"""Draw the M24c aquarium house concept sheet from the parts list the model is built from (models/aquarium_parts.py).

  python3 -I tools/zoo-art/aquarium_concepts.py --out art/zoo/concepts/aquarium/sheet.svg

An isometric view in the game's projection (each box's top and its two faces toward the viewer, shaded), with the
tile seams the engine cuts the house at, the sign's face enlarged, and the colour swatches with their palette ramps.
Flat colours. Stdlib only; deterministic.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_parts as ap  # noqa: E402
from stall_concepts import srgb  # noqa: E402

SCALE = 2.5
WIDTH, HEIGHT = 980, 620
ISO_X, ISO_Y = 280, 330
SIGN_X, SIGN_Y, SIGN_SCALE = 560, 90, 7.0
BG, INK, MUTED = "#F5EFDF", "#393C29", "#625C46"
SHADE = {"top": 1.0, "x": 0.72, "y": 0.86}
RAMPS = {"tile": 9, "tile_light": 9, "glass": 10, "glass_light": 10, "fish": 14, "white": 0, "navy": 9}


def iso(x, y, z):
    """The game's projection (zoo_common.project) at SCALE, about the centre tile's centre."""
    return ISO_X + (y - x) * SCALE, ISO_Y + ((x + y) / 2.0 - z) * SCALE


def shaded(colour, k):
    r, g, b = colour
    return srgb((r * k, g * k, b * k))


def poly(points, fill):
    d = " ".join(f"{x:.1f},{y:.1f}" for x, y in points)
    return f'<polygon points="{d}" fill="{fill}"/>'


def box_faces(part):
    """The three faces a rotation-0 view sees: +x, +y and the top."""
    x0, x1, y0, y1, z0, z1 = ap.extent(part)
    colour = ap.COLOURS[part["colour"]]
    return [
        poly([iso(x1, y0, z0), iso(x1, y1, z0), iso(x1, y1, z1), iso(x1, y0, z1)], shaded(colour, SHADE["x"])),
        poly([iso(x0, y1, z0), iso(x1, y1, z0), iso(x1, y1, z1), iso(x0, y1, z1)], shaded(colour, SHADE["y"])),
        poly([iso(x0, y0, z1), iso(x1, y0, z1), iso(x1, y1, z1), iso(x0, y1, z1)], shaded(colour, SHADE["top"])),
    ]


LAYERS = {"plinth": 0, "course": 1, "glass": 3, "glass_band": 4, "fascia": 6, "roof": 7, "skylight": 8,
          "sign_post_a": 8, "sign_post_b": 8, "sign_field": 9}


def depth(part):
    """Painter's order for this house in rotation 0, whose boxes nest: the walls' parts facing away from the viewer
    go behind the glass and those on its +x or +y faces in front of it; the sign's near glyph last."""
    x0, x1, y0, y1, z0, z1 = ap.extent(part)
    layer = LAYERS.get(part["name"])
    if layer is None:
        if "glyph" in part["tags"]:
            layer = 10
        else:
            layer = 5 if max(x1, y1) > ap.HALF - ap.GLASS_IN else 2
    return (layer, x1 + y1, z0)


def iso_view():
    out = [f'<text x="{ISO_X - 200}" y="40" fill="{INK}" font-size="16" font-family="sans-serif">'
           'Aquarium house, game view (rotation 0)</text>']
    for part in sorted(ap.aquarium(), key=depth):
        out += box_faces(part)
    for seam in ap.SEAMS:  # the seams on the ground, where the slices are cut
        for a, b in (((seam, -ap.HALF), (seam, ap.HALF)), ((-ap.HALF, seam), (ap.HALF, seam))):
            (ax, ay), (bx, by) = iso(*a, 0.0), iso(*b, 0.0)
            out.append(f'<line x1="{ax:.1f}" y1="{ay:.1f}" x2="{bx:.1f}" y2="{by:.1f}" stroke="{MUTED}" '
                       'stroke-dasharray="4 3"/>')
    return out


def sign_face():
    """The near face of the sign: the field and the wave, enlarged."""
    out = [f'<text x="{SIGN_X}" y="{SIGN_Y - 20}" fill="{INK}" font-size="16" font-family="sans-serif">'
           'The sign (both faces)</text>']
    for part in ap.aquarium():
        if not ({"field", "glyph"} & part["tags"]) or ("glyph" in part["tags"] and "far" in part["name"]):
            continue
        x0, x1, _, _, z0, z1 = ap.extent(part)
        left = SIGN_X + (x0 - ap.SIGN_X0) * SIGN_SCALE
        top = SIGN_Y + (ap.SIGN_TOP - z1) * SIGN_SCALE
        out.append(f'<rect x="{left:.1f}" y="{top:.1f}" width="{(x1 - x0) * SIGN_SCALE:.1f}" '
                   f'height="{(z1 - z0) * SIGN_SCALE:.1f}" fill="{srgb(ap.COLOURS[part["colour"]])}"/>')
    return out


def swatches():
    out = []
    for i, (key, colour) in enumerate(ap.COLOURS.items()):
        x, y = SIGN_X + (i % 4) * 100, 330 + (i // 4) * 70
        out.append(f'<rect x="{x}" y="{y}" width="36" height="36" fill="{srgb(colour)}" stroke="{INK}"/>')
        out.append(f'<text x="{x}" y="{y + 52}" fill="{MUTED}" font-size="12" font-family="sans-serif">'
                   f'{key} (ramp {RAMPS[key]})</text>')
    out.append(f'<text x="{SIGN_X}" y="{HEIGHT - 30}" fill="{MUTED}" font-size="12" font-family="sans-serif">'
               f'Identity: deep blue tile, ramp {ap.IDENTITY_RAMP}. Dashed: the tile seams (x, y = +-16).</text>')
    return out


def sheet():
    body = [f'<rect width="{WIDTH}" height="{HEIGHT}" fill="{BG}"/>'] + iso_view() + sign_face() + swatches()
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" '
            f'viewBox="0 0 {WIDTH} {HEIGHT}">\n' + "\n".join(body) + "\n</svg>\n")


def main():
    ap_ = argparse.ArgumentParser()
    ap_.add_argument("--out", required=True)
    args = ap_.parse_args()
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as fh:
        fh.write(sheet())
    print(f"concept sheet: {args.out}")


if __name__ == "__main__":
    main()
