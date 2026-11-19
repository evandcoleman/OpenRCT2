"""Carousel guards (M22a step 6). Stdlib only.

They measure the committed, quantised object PNGs (what the engine draws), placed at their anchor exactly as the paint
code places them, against absolute truth: the model's own numbers (models/carousel_parts.py) projected with the
engine's projection, and the image index formula (zoo_common.carousel_*). Nothing compares one sprite with another.

  - the deck stands on the ride's 3x3 ground: its lowest, leftmost and rightmost pixels are where the deck circle's
    ground ring projects, within 1 px, in every structure frame;
  - each structure frame is turned to its own angle: the front mount's saddle (the one nearest the viewer, the only one
    nothing can hide) is opaque where it projects for that frame's steps, within 1 px;
  - each rider frame keeps its riders on their mounts: every rider pixel lies inside the projected box of a rider
    seated at that frame's step (within 1 px), and the frames that face the viewer show both riders.

  python3 -I tools/zoo-art/carousel_guards.py   # prints the problems, exits 1 if any
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402
from models import carousel_parts as cp  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OBJECT_DIR = os.path.join(ROOT, "data", "zoo", "objects", "zoo.ride.carousel")
ANCHOR_WORLD = (-16.0, -16.0, 7.0)   # MerryGoRound.cpp: the centre tile's top corner at height + 7
TOLERANCE_PX = 1.0
FRONT_STEPS = range(36, 61)          # steps within ~35 degrees of the viewer (step 48)


def screen(point):
    """Anchor-relative screen point of a world point (units, ride centre at the origin)."""
    x, y, z = point
    return zc.project(x - ANCHOR_WORLD[0], y - ANCHOR_WORLD[1], z - ANCHOR_WORLD[2])


def load_object(directory=OBJECT_DIR):
    with open(os.path.join(directory, "object.json")) as fh:
        return json.load(fh)


def image_pixels(directory, entry):
    """{(sx, sy): (r, g, b)} anchor-relative, as the engine draws the image."""
    w, h, rows = zc.read_png(os.path.join(directory, entry["path"]))
    return {(x + entry["x"], y + entry["y"]): tuple(rows[y][x * 4:x * 4 + 3])
            for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}


def structure_slot(frame):
    return zc.FLATRIDE_PREVIEW_SLOTS + frame


def rider_slot(frame):
    return zc.FLATRIDE_PREVIEW_SLOTS + zc.CAROUSEL_ROTATION_FRAMES + frame


# ---- the deck on its ground ----------------------------------------------------------------------------------------

def deck_extent():
    """(left, right, bottom) screen extent of the deck's ground ring: pixel edges, anchor-relative."""
    ring = [screen((cp.DECK_RADIUS * math.cos(a), cp.DECK_RADIUS * math.sin(a), 0.0))
            for a in (2 * math.pi * i / 720 for i in range(720))]
    return min(p[0] for p in ring), max(p[0] for p in ring), max(p[1] for p in ring)


def deck_problems(pixels, tag):
    left, right, bottom = deck_extent()
    xs = [p[0] for p in pixels]
    ys = [p[1] for p in pixels]
    out = []
    if abs(max(ys) + 1 - bottom) > TOLERANCE_PX:
        out.append(f"{tag}: lowest row ends at {max(ys) + 1}, the deck's ground ring at {bottom:.1f}")
    if abs(min(xs) - left) > TOLERANCE_PX or abs(max(xs) + 1 - right) > TOLERANCE_PX:
        out.append(f"{tag}: columns {min(xs)}..{max(xs) + 1}, the deck's ground ring {left:.1f}..{right:.1f}")
    return out


# ---- the structure turned to its frame -----------------------------------------------------------------------------

def front_saddle(frame):
    """World point of the saddle nearest the viewer in structure frame `frame` (outer ring)."""
    steps = [frame + zc.CAROUSEL_MOUNT_SPACING * j for j in range(8)]
    step = min(steps, key=lambda s: abs((s % zc.CAROUSEL_STEPS) - 48))
    return cp.seat(step % zc.CAROUSEL_STEPS, "outer")


_RAMP_OF = None


def ramp_of(rgb):
    """The palette ramp of a quantised colour, or None outside the 12-shade ramps."""
    global _RAMP_OF
    if _RAMP_OF is None:
        _RAMP_OF = {}
        for index, colour in enumerate(zp.standard_palette()):
            if zp.RAMP_FIRST <= index < zp.RAMP_FIRST + zp.RAMP_SIZE * zp.RAMP_COUNT and zp.index_type(index) == "normal":
                _RAMP_OF.setdefault(colour, (index - zp.RAMP_FIRST) // zp.RAMP_SIZE)
    return _RAMP_OF.get(tuple(rgb))


# The palette ramp the saddles quantise to under the studio light (their material, royal blue, sits nearest ramp 10
# unlit). No other part of the structure uses it, which saddle_problems checks: every pixel of it is a saddle.
SADDLE_RAMP = 9


def saddle_reach():
    """The farthest a saddle's pixel can lie from its projected top centre: the saddle box's corners (in any heading)
    projected, plus the 1 px tolerance."""
    _kind, _name, _colour, (sx, sy, sz), (cx, cy, cz) = cp.SADDLE
    k = cp.FIGURE_SCALE
    corners = [(cx + ax * sx / 2, cy + ay * sy / 2, cz + az * sz / 2) for ax in (-1, 1) for ay in (-1, 1) for az in (-1, 1)]
    reach = 0.0
    for i in range(128):
        a = 2 * math.pi * i / 128
        for x, y, z in corners:
            px, py = zc.project(k * (x * math.cos(a) - y * math.sin(a)), k * (x * math.sin(a) + y * math.cos(a)), k * z)
            reach = max(reach, math.hypot(px, py))
    return reach + TOLERANCE_PX


def saddle_points(frame):
    """Screen points of every saddle in structure frame `frame`."""
    return [screen(cp.seat(frame + zc.CAROUSEL_MOUNT_SPACING * j, ring)) for j in range(8) for ring in cp.RINGS]


def saddle_problems(pixels, frame, tag):
    out = []
    sx, sy = screen(front_saddle(frame))
    # the saddle's top face is drawn on the rows just under its projected point
    hit = any(ramp_of(pixels[(x, y)]) == SADDLE_RAMP for x in range(math.floor(sx - 1), math.ceil(sx + 1) + 1)
              for y in range(math.floor(sy - 1), math.ceil(sy + 1) + 1) if (x, y) in pixels)
    if not hit:
        out.append(f"{tag}: no saddle (ramp {SADDLE_RAMP}) within 1 px of the front saddle ({sx:.1f}, {sy:.1f})")
    points, reach = saddle_points(frame), saddle_reach()
    stray = [(x, y) for (x, y), c in pixels.items() if ramp_of(c) == SADDLE_RAMP
             and not any(math.hypot(x + 0.5 - px, y + 0.5 - py) <= reach for px, py in points)]
    if stray:
        out.append(f"{tag}: {len(stray)} saddle-coloured pixels away from every saddle of this frame, first {stray[0]}")
    return out


# ---- riders on their mounts ----------------------------------------------------------------------------------------

def _part_corners(part):
    kind, _name, _colour, dims, centre = part
    hx, hy, hz = (d / 2.0 for d in dims) if kind == "box" else dims
    cx, cy, cz = centre
    return [(cx + sx * hx, cy + sy * hy, cz + sz * hz) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)]


def rider_box(step, ring):
    """(x0, y0, x1, y1) screen box of the rider of `ring` seated at mount step `step` (pixel edges)."""
    at = cp.ring_step(step, ring)
    sx, sy, sz = cp.seat(step, ring)
    heading = math.radians(cp.heading_deg(at))
    c, s = math.cos(heading), math.sin(heading)
    pts = []
    for part in cp.rider_parts():
        for lx, ly, lz in _part_corners(part):
            lx, ly, lz = (v * cp.FIGURE_SCALE for v in (lx, ly, lz))
            pts.append(screen((sx + lx * c - ly * s, sy + lx * s + ly * c, sz + lz)))
    return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))


def inside(box, x, y, tolerance=TOLERANCE_PX):
    x0, y0, x1, y1 = box
    return x0 - tolerance <= x and x + 1 <= x1 + tolerance and y0 - tolerance <= y and y + 1 <= y1 + tolerance


def rider_problems(pixels, frame, tag):
    step = zc.carousel_rider_step(frame)
    boxes = {ring: rider_box(step, ring) for ring in cp.RINGS}
    out = []
    stray = [(x, y) for x, y in pixels if not any(inside(b, x, y) for b in boxes.values())]
    if stray:
        out.append(f"{tag}: {len(stray)} rider pixels off both seats, first {stray[0]}")
    if step in FRONT_STEPS:
        for ring, box in boxes.items():
            if not any(inside(box, x, y, 0.0) for x, y in pixels):
                out.append(f"{tag}: the {ring} rider faces the viewer but is not drawn")
    return out


def problems(directory=OBJECT_DIR):
    obj = load_object(directory)
    out = []
    for f in range(zc.CAROUSEL_ROTATION_FRAMES):
        pixels = image_pixels(directory, obj["images"][structure_slot(f)])
        tag = f"structure frame {f}"
        out += deck_problems(pixels, tag)
        out += saddle_problems(pixels, f, tag)
    for k in range(zc.CAROUSEL_RIDER_FRAMES):
        pixels = image_pixels(directory, obj["images"][rider_slot(k)])
        out += rider_problems(pixels, k, f"rider frame {k}")
    return out


def main():
    found = problems()
    for line in found:
        print(line)
    print(f"{len(found)} problem(s)")
    sys.exit(1 if found else 0)


if __name__ == "__main__":
    main()
