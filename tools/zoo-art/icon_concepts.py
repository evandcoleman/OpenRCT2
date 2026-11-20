"""Draw the M24b aquarium icon concept sheet from the parts list the icons are built from (models/aquarium_icon_parts.py).

  python3 -I tools/zoo-art/icon_concepts.py --out art/zoo/concepts/aquarium_icons/sheet.svg

Each icon is drawn twice: an elevation (species side on, x along and z up; tanks from the front, x along and z up,
with depth shown as a lighter offset copy), and its identity ramp's swatch with the window cell size. Flat colours,
painter's order by depth. Stdlib only; deterministic.
"""
import argparse
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_icon_parts as ip  # noqa: E402
import zoo_palette as zp  # noqa: E402
from stall_concepts import srgb  # noqa: E402

WIDTH, HEIGHT = 900, 560
CELL_W, CELL_H = 210, 200
SCALE = 5.0
BG, INK, MUTED = "#F5EFDF", "#393C29", "#625C46"


def _shape(part, ox, oy):
    """The part's x-z outline at the sheet origin (ox, oy), and its depth (y) for painter's order."""
    fill = srgb(ip.COLOURS[part["colour"]])
    kind = part["kind"]
    if kind == "ellipsoid":
        (rx, ry, rz), (x, y, z) = part["radii"], part["loc"]
        return y, (f'<ellipse cx="{ox + x * SCALE:.1f}" cy="{oy - z * SCALE:.1f}" rx="{rx * SCALE:.1f}" '
                   f'ry="{rz * SCALE:.1f}" fill="{fill}"/>')
    if kind == "box":
        (sx, sy, sz), (x, y, z) = part["size"], part["loc"]
        return y, (f'<rect x="{ox + (x - sx / 2) * SCALE:.1f}" y="{oy - (z + sz / 2) * SCALE:.1f}" '
                   f'width="{sx * SCALE:.1f}" height="{sz * SCALE:.1f}" fill="{fill}"/>')
    if kind == "cylinder":
        r, depth, (x, y, z) = part["radius"], part["depth"], part["loc"]
        return y, (f'<rect x="{ox + (x - r) * SCALE:.1f}" y="{oy - (z + depth / 2) * SCALE:.1f}" '
                   f'width="{2 * r * SCALE:.1f}" height="{depth * SCALE:.1f}" rx="{r * SCALE * 0.3:.1f}" '
                   f'fill="{fill}"/>')
    if kind == "prism":
        pts = " ".join(f"{ox + x * SCALE:.1f},{oy - z * SCALE:.1f}" for x, z in part["points"])
        return part["y"], f'<polygon points="{pts}" fill="{fill}"/>'
    if kind == "arch":
        # seen from the end: a half annulus (x across is the tunnel's width, its y)
        inner, outer, z = part["inner"], part["outer"], part["z"]
        steps = [math.pi * i / 16 for i in range(17)]
        pts = [(outer * math.cos(a), z + outer * math.sin(a)) for a in steps]
        pts += [(inner * math.cos(a), z + inner * math.sin(a)) for a in reversed(steps)]
        d = " ".join(f"{ox + x * SCALE:.1f},{oy - zz * SCALE:.1f}" for x, zz in pts)
        return -100.0, f'<polygon points="{d}" fill="{fill}"/>'
    raise ValueError(kind)


def _ramp_colour(ramp):
    return "#%02X%02X%02X" % zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * ramp + zp.RAMP_SIZE // 2]


def panel(icon, col, row):
    x0, y0 = 20 + col * CELL_W, 90 + row * (CELL_H + 30)
    ox, oy = x0 + CELL_W / 2, y0 + CELL_H - 60
    # The far side first (most negative y is the far wall for a tank; for a species, +y is the hidden flank).
    shapes = sorted((_shape(p, ox, oy) for p in ip.parts(icon.name)), key=lambda s: s[0],
                    reverse=icon.group == "species")
    out = [f'<rect x="{x0}" y="{y0}" width="{CELL_W - 10}" height="{CELL_H}" fill="none" stroke="{MUTED}" '
           'stroke-dasharray="3 3"/>']
    out += [s for _, s in shapes]
    ramp = icon.ramps[0]
    out.append(f'<rect x="{x0 + 8}" y="{y0 + CELL_H - 30}" width="22" height="22" fill="{_ramp_colour(ramp)}"/>')
    out.append(f'<text x="{x0 + 36}" y="{y0 + CELL_H - 20}" font-size="12" fill="{INK}">{icon.name}</text>')
    out.append(f'<text x="{x0 + 36}" y="{y0 + CELL_H - 7}" font-size="10" fill="{MUTED}">identity ramp {ramp}, '
               f'{icon.cell[0]}x{icon.cell[1]} px</text>')
    return out


def sheet():
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" viewBox="0 0 {WIDTH} {HEIGHT}" '
           'role="img" aria-labelledby="title desc"><title id="title">Aquarium icons - Zoo M24b concept</title>'
           '<desc id="desc">Original flat-colour study of the aquarium Tanks window icons: four tank kinds and four '
           'tank species, drawn from the parts list the Blender models are built from.</desc>',
           f'<rect width="{WIDTH}" height="{HEIGHT}" fill="{BG}"/>',
           f'<g font-family="sans-serif"><text x="20" y="34" font-size="22" fill="{INK}">Aquarium icons - Zoo M24b '
           'concept</text>',
           f'<text x="20" y="56" font-size="12" fill="{MUTED}">Top: tanks (game view, far walls water, near sides open). '
           'Bottom: species, side on. Each group keeps its identity ramps at least 18 degrees apart</text>',
           f'<text x="20" y="72" font-size="12" fill="{MUTED}">and its silhouettes distinct; a 1 px dark outline keeps '
           'every icon readable on the ride window\'s page colour (D-3419).</text></g>']
    for group, row in (("tank", 0), ("species", 1)):
        for col, icon in enumerate(i for i in ip.ICONS if i.group == group):
            out += panel(icon, col, row)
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
