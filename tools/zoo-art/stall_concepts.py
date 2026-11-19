"""Draw the M20 stall concept sheet (D-3008) from the same parts lists the models are built from (models/stall_parts.py).

  python3 -I tools/zoo-art/stall_concepts.py --out art/zoo/concepts/stalls/sheet.svg

Per stall: a front elevation (looking at the serving side, from -x), a side elevation (from +y) and a plan, flat
colours at 4 px per game unit, plus the identity swatch and the sign. Stdlib only; deterministic.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from models.stall_parts import COLOURS, STALLS  # noqa: E402

SCALE = 4.0          # px per game unit
CELL_W = 170         # px per stall column
GROUND = {"front": 300, "side": 520}  # ground line y per elevation row
PLAN_CENTRE_Y = 640
BG, INK, MUTED = "#F5EFDF", "#393C29", "#625C46"


def srgb(rgb):
    """Linear Blender colour -> sRGB hex, as the Standard view transform shows it."""
    def enc(c):
        c = max(0.0, min(1.0, c))
        return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055
    return "#" + "".join(f"{round(enc(c) * 255):02X}" for c in rgb)


def extent(part):
    """(x0, x1, y0, y1, z0, z1) of a part in game units."""
    if part["kind"] == "box":
        (sx, sy, sz), (cx, cy, cz) = part["size"], part["loc"]
        return cx - sx / 2, cx + sx / 2, cy - sy / 2, cy + sy / 2, cz - sz / 2, cz + sz / 2
    cx, cy = part["loc"]
    if part["kind"] == "cylinder":
        r = max(part["radius"], part["radiusTop"])
        return cx - r, cx + r, cy - r, cy + r, part["z0"], part["z1"]
    hx, hy = part["width"] / 2, part["length"] / 2
    return cx - hx, cx + hx, cy - hy, cy + hy, part["z0"], part["z0"] + part["rise"]


def shape(part, view, ox, oy):
    """SVG element for a part in an elevation (`front`: u = y, `side`: u = -x) or the plan (u = y, v = x)."""
    x0, x1, y0, y1, z0, z1 = extent(part)
    fill = srgb(COLOURS[part["colour"]])
    if view == "plan":
        return (f'<rect x="{ox + y0 * SCALE:.1f}" y="{oy + x0 * SCALE:.1f}" width="{(y1 - y0) * SCALE:.1f}" '
                f'height="{(x1 - x0) * SCALE:.1f}" fill="{fill}"/>')
    u0, u1 = (y0, y1) if view == "front" else (-x1, -x0)
    if part["kind"] == "cylinder" and part["radiusTop"] != part["radius"]:
        cu = (u0 + u1) / 2
        rb, rt = part["radius"], part["radiusTop"]
        pts = [(cu - rb, z0), (cu + rb, z0), (cu + rt, z1), (cu - rt, z1)]
    elif part["kind"] == "gable" and view == "side":
        cu = (u0 + u1) / 2
        pts = [(u0, z0), (u1, z0), (cu, z1)]
    else:
        pts = [(u0, z0), (u1, z0), (u1, z1), (u0, z1)]
    d = " ".join(f"{ox + u * SCALE:.1f},{oy - z * SCALE:.1f}" for u, z in pts)
    return f'<polygon points="{d}" fill="{fill}"/>'


def depth_key(part, view):
    x0, x1, y0, y1, z0, z1 = extent(part)
    if view == "front":
        return -x0                 # seen from -x: the face farthest from the viewer first
    if view == "side":
        return y1                  # seen from +y: the face farthest from the viewer first
    return z0 + z1                 # plan: low first


def sheet():
    width = 40 + CELL_W * len(STALLS)
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="760" viewBox="0 0 {width} 760" '
           'role="img" aria-labelledby="title desc"><title id="title">Guest-service stalls - Zoo M20 concept</title>'
           '<desc id="desc">Original flat-colour orthographic study of the six stall models, drawn from the parts lists '
           'the Blender models are built from.</desc>',
           f'<rect x="0" y="0" width="{width}" height="760" fill="{BG}"/>',
           f'<g font-family="sans-serif"><text x="20" y="34" font-size="24" fill="{INK}">Guest-service stalls - Zoo M20 '
           'concept</text>',
           f'<text x="20" y="56" font-size="12" fill="{MUTED}">ORTHOGRAPHIC STUDY / 4 px per game unit / 1 tile = 32 '
           'units / serving side and door face -x (engine direction 0) / first aid: white cross on green (D-3003)</text>',
           f'<text x="8" y="{GROUND["front"] - 120}" font-size="11" fill="{MUTED}" transform="rotate(-90 8 '
           f'{GROUND["front"] - 120})">FRONT</text>',
           f'<text x="8" y="{GROUND["side"] - 120}" font-size="11" fill="{MUTED}" transform="rotate(-90 8 '
           f'{GROUND["side"] - 120})">SIDE</text>',
           f'<text x="8" y="{PLAN_CENTRE_Y + 30}" font-size="11" fill="{MUTED}" transform="rotate(-90 8 '
           f'{PLAN_CENTRE_Y + 30})">PLAN</text></g>']
    for col, (asset, (builder, title, identity)) in enumerate(STALLS.items()):
        parts = builder()
        cx = 40 + CELL_W * col + CELL_W / 2
        out.append(f'<g font-family="sans-serif"><text x="{cx:.0f}" y="86" font-size="14" fill="{INK}" '
                   f'text-anchor="middle">{title}</text>')
        out.append(f'<rect x="{cx - 40:.0f}" y="96" width="80" height="12" fill="{srgb(COLOURS[identity])}"/>')
        out.append(f'<text x="{cx:.0f}" y="122" font-size="10" fill="{MUTED}" text-anchor="middle">{asset} / '
                   f'{identity}</text></g>')
        for view in ("front", "side"):
            ground = GROUND[view]
            out.append(f'<path d="M{cx - 72:.0f} {ground} L{cx + 72:.0f} {ground}" stroke="{MUTED}" stroke-width="0.6"/>')
            out.append(f'<rect x="{cx - 64:.0f}" y="{ground}" width="128" height="3" fill="{MUTED}" opacity="0.4"/>')
            for part in sorted(parts, key=lambda p: depth_key(p, view)):
                out.append(shape(part, view, cx, ground))
        out.append(f'<rect x="{cx - 64:.0f}" y="{PLAN_CENTRE_Y - 64}" width="128" height="128" fill="none" '
                   f'stroke="{MUTED}" stroke-width="0.6" stroke-dasharray="4 3"/>')
        for part in sorted(parts, key=lambda p: depth_key(p, "plan")):
            out.append(shape(part, "plan", cx, PLAN_CENTRE_Y))
        out.append(f'<path d="M{cx - 70:.0f} {PLAN_CENTRE_Y} l8 -4 l0 8 z" fill="{INK}"/>')  # front (-x) marker
    out.append(f'<text x="20" y="748" font-family="sans-serif" font-size="11" fill="{MUTED}">Plan: up is -x, the '
               'serving side (arrow). Dashed square: one tile. Generated by tools/zoo-art/stall_concepts.py.</text>')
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
