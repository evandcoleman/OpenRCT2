"""Draw the M23b encounter kiosk concept sheet from the parts list the model is built from (models/kiosk_parts.py).

  python3 -I tools/zoo-art/kiosk_concepts.py --out art/zoo/concepts/encounter_kiosk/sheet.svg

A front elevation (looking at either face; the booth is the same from both), a section across the edge (showing that
nothing leaves the fence's 2-unit plane), the steel fence's outline for scale, the identity swatch and the sign
enlarged. Flat colours at 6 px per game unit. Stdlib only; deterministic.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import kiosk_parts as kp  # noqa: E402
from stall_concepts import srgb  # noqa: E402

SCALE = 6.0
WIDTH, HEIGHT = 760, 520
GROUND = 440
FRONT_X, SECTION_X, SIGN_X = 40, 360, 470
BG, INK, MUTED = "#F5EFDF", "#393C29", "#625C46"


def front(part, ox):
    """Front elevation: u across, z up; a pediment is a triangle."""
    u0, u1, _, _, z0, z1 = kp.extent(part)
    if part["kind"] == "pediment":
        pts = [(u0, z0), (u1, z0), ((u0 + u1) / 2, z1)]
    else:
        pts = [(u0, z0), (u1, z0), (u1, z1), (u0, z1)]
    d = " ".join(f"{ox + u * SCALE:.1f},{GROUND - z * SCALE:.1f}" for u, z in pts)
    return f'<polygon points="{d}" fill="{srgb(kp.COLOURS[part["colour"]])}"/>'


def section(part, ox):
    """Section across the edge: c across (exaggerated 4x so the 2-unit plane is visible), z up."""
    _, _, c0, c1, z0, z1 = kp.extent(part)
    k = SCALE * 4
    return (f'<rect x="{ox + c0 * k:.1f}" y="{GROUND - z1 * SCALE:.1f}" width="{(c1 - c0) * k:.1f}" '
            f'height="{(z1 - z0) * SCALE:.1f}" fill="{srgb(kp.COLOURS[part["colour"]])}"/>')


def sheet():
    parts = kp.kiosk()
    by_depth = sorted(parts, key=lambda p: -kp.extent(p)[2])  # the far face first, the near face over it
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" viewBox="0 0 {WIDTH} {HEIGHT}" '
           'role="img" aria-labelledby="title desc"><title id="title">Encounter kiosk - Zoo M23b concept</title>'
           '<desc id="desc">Original flat-colour study of the encounter kiosk, a booth front in the plane of a pen '
           'fence, drawn from the parts list the Blender model is built from.</desc>',
           f'<rect width="{WIDTH}" height="{HEIGHT}" fill="{BG}"/>',
           f'<g font-family="sans-serif"><text x="20" y="34" font-size="22" fill="{INK}">Encounter kiosk - Zoo M23b '
           'concept</text>',
           f'<text x="20" y="56" font-size="12" fill="{MUTED}">A wall on a pen\'s fence edge (D-3302): the same image '
           'serves both faces,</text>'
           f'<text x="20" y="72" font-size="12" fill="{MUTED}">so the booth is symmetric and stays in the '
           'fence\'s 2-unit plane. 6 px per game unit.</text></g>']
    # front elevation, with the steel fence's height dashed behind it
    fence_top = GROUND - kp.FENCE_HEIGHT * SCALE
    out.append(f'<path d="M{FRONT_X - 10} {fence_top:.0f} L{FRONT_X + kp.EDGE * SCALE + 10:.0f} {fence_top:.0f}" '
               f'stroke="{MUTED}" stroke-dasharray="5 4" stroke-width="1"/>')
    out.append(f'<text x="{FRONT_X + kp.EDGE * SCALE + 14:.0f}" y="{fence_top + 4:.0f}" font-family="sans-serif" '
               f'font-size="10" fill="{MUTED}">steel fence top (32)</text>')
    out += [front(p, FRONT_X) for p in by_depth]
    out.append(f'<path d="M{FRONT_X - 20} {GROUND} L{FRONT_X + kp.EDGE * SCALE + 20:.0f} {GROUND}" stroke="{INK}"/>')
    out.append(f'<text x="{FRONT_X}" y="{GROUND + 22}" font-family="sans-serif" font-size="12" fill="{INK}">FRONT '
               f'(either face)</text>')
    out.append(f'<text x="{FRONT_X}" y="{GROUND + 38}" font-family="sans-serif" font-size="10" fill="{MUTED}">'
               f'1 tile edge = 32 units, ridge {kp.RIDGE:.0f}</text>')
    # section
    for p in parts:
        out.append(section(p, SECTION_X))
    out.append(f'<path d="M{SECTION_X - 10} {GROUND} L{SECTION_X + 70} {GROUND}" stroke="{INK}"/>')
    out.append(f'<rect x="{SECTION_X}" y="{GROUND - kp.RIDGE * SCALE - 6:.0f}" width="{kp.PLANE_DEPTH * SCALE * 4:.0f}" '
               f'height="{kp.RIDGE * SCALE + 6:.0f}" fill="none" stroke="{MUTED}" stroke-dasharray="3 3"/>')
    out.append(f'<text x="{SECTION_X - 10}" y="{GROUND + 22}" font-family="sans-serif" font-size="12" fill="{INK}">'
               'SECTION (x4 across)</text>')
    out.append(f'<text x="{SECTION_X - 10}" y="{GROUND + 38}" font-family="sans-serif" font-size="10" fill="{MUTED}">'
               'dashed: the fence plane, c 0..2</text>')
    # the sign enlarged, and the swatch
    big = 14.0
    sign = [p for p in parts if p["name"].startswith("sign_near")]
    for p in sorted(sign, key=lambda p: "glyph" in p["tags"]):
        u0, u1, _, _, z0, z1 = kp.extent(p)
        x = SIGN_X + (u0 - kp.SIGN_U0) * big
        y = 120 + (kp.SIGN_TOP - z1) * big
        out.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{(u1 - u0) * big:.1f}" height="{(z1 - z0) * big:.1f}" '
                   f'fill="{srgb(kp.COLOURS[p["colour"]])}"/>')
    out.append(f'<text x="{SIGN_X}" y="{120 + (kp.SIGN_TOP - kp.SIGN_BOTTOM) * big + 20:.0f}" '
               f'font-family="sans-serif" font-size="12" fill="{INK}">SIGN: a hand reaching for a leaf (x14)</text>')
    for i, name in enumerate(("mustard", "mustard_dark", "timber", "sign_green", "cream")):
        out.append(f'<rect x="{SIGN_X + i * 52}" y="380" width="44" height="24" fill="{srgb(kp.COLOURS[name])}"/>')
        out.append(f'<text x="{SIGN_X + i * 52}" y="418" font-family="sans-serif" font-size="9" fill="{MUTED}">'
                   f'{name}</text>')
    out.append(f'<text x="{SIGN_X}" y="372" font-family="sans-serif" font-size="12" fill="{INK}">Identity: mustard '
               '(palette ramp 1)</text>')
    out.append(f'<text x="20" y="{HEIGHT - 14}" font-family="sans-serif" font-size="10" fill="{MUTED}">Generated by '
               'tools/zoo-art/kiosk_concepts.py from models/kiosk_parts.py.</text>')
    out.append("</svg>")
    return "\n".join(out) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as fh:
        fh.write(sheet())
    print(f"wrote {args.out}")


if __name__ == "__main__":
    main()
