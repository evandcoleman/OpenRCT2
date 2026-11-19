"""Monorail car guards (M22b step 14). Stdlib only.

They measure the committed, quantised object PNGs (what the engine draws), placed at their anchor exactly as the paint
code places them (the anchor is the car's engine path point), against absolute truth: the car's own parts
(models/monorail_car_parts.py) posed at the heading and pitch the paint truth's paths give each slot
(vehicle_kind.render_poses over docs/zoo/audit/m22b-monorail-paint-truth.json) and projected with the engine's
projection. Nothing compares one sprite with another, and nothing compares the car with the track art.

  - bogie contacts on the rail plane: in every image of every car, the lowest bogie pixel of each column is where the
    bogies' running faces (z = -RAIL_TOP_BELOW_PATH under the anchor, pitched with the slot's measured pitch) put it,
    within 1 px, and no bogie pixel lies off the posed bogies;
  - heading: the heading whose silhouette best fits the image's pixels is the slot's yaw x 11.25 degrees (in the
    truth's yaw frame) within 2 degrees, and the fit is close (a cab turned the wrong way fits nowhere near);
  - the rear cab, which reuses the front cab's renders (D-3209), is checked as the front cab turned about, at its own
    slot's motion heading and pitch: a mapping without the half turn or without the up/down swap fails on pixels.

  python3 -I tools/zoo-art/vehicle_guards.py   # prints the problems and the worst errors, exits 1 if any problem
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402
from models import monorail_car_parts as mcp  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OBJECT_DIR = os.path.join(ROOT, "data", "zoo", "objects", "zoo.ride.monorail")
SPEC = os.path.join(ROOT, "art", "zoo", "monorail.sprite.json")
TRUTH = os.path.join(ROOT, "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")
TOLERANCE_PX = 1
HEADING_TOLERANCE_DEG = 2.0
HEADING_SEARCH_DEG = 12.0          # past half a frame (5.6 degrees) each way, so a neighbouring frame is found as such
MISMATCH_MAX = 0.06                # silhouette pixels the best fit may get wrong, as a share of the image's pixels
BOGIE_COVERAGE_MIN = 0.6           # share of the posed bogies' columns whose bottom must be visible
X_ORIGIN = -1024                   # bit 0 of a row mask is this screen column


# ---- posing and rasterising the parts ------------------------------------------------------------------------------

def pose_points(points, heading_deg, pitch_deg):
    """Car-frame points (x forward, y left, z up) in anchor-relative world units: pitched nose up by `pitch_deg`
    about the car's y axis, then turned to `heading_deg` (world atan2(y, x)) about z."""
    p, h = math.radians(pitch_deg), math.radians(heading_deg)
    cp, sp, ch, sh = math.cos(p), math.sin(p), math.cos(h), math.sin(h)
    out = []
    for x, y, z in points:
        x, z = x * cp - z * sp, x * sp + z * cp
        out.append((x * ch - y * sh, x * sh + y * ch, z))
    return out


def pose_point(point, heading_deg, pitch_deg):
    return pose_points([point], heading_deg, pitch_deg)[0]


def _hull(points):
    """Convex hull (Andrew's monotone chain), counter-clockwise, no repeated points."""
    pts = sorted(set(points))
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def _fill(hull, rows):
    """OR into `rows` ({y: bitmask}) every pixel whose centre lies inside the convex polygon `hull`."""
    if len(hull) < 3:
        return
    ys = [p[1] for p in hull]
    for y in range(math.floor(min(ys) - 0.5), math.ceil(max(ys) - 0.5) + 1):
        yc = y + 0.5
        xs = []
        for (x0, y0), (x1, y1) in zip(hull, hull[1:] + hull[:1]):
            if (y0 <= yc <= y1 or y1 <= yc <= y0) and y0 != y1:
                xs.append(x0 + (yc - y0) * (x1 - x0) / (y1 - y0))
        if not xs:
            continue
        first, last = math.ceil(min(xs) - 0.5), math.floor(max(xs) - 0.5)
        if last >= first:
            rows[y] = rows.get(y, 0) | (((1 << (last - first + 1)) - 1) << (first - X_ORIGIN))


def raster(parts, heading_deg, pitch_deg):
    """{screen row: bitmask of columns} of the parts posed and projected, anchor-relative (pixel (x, y) covers
    [x, x + 1) x [y, y + 1) and is set when its centre is inside a part's projected hull, as the renderer fills)."""
    rows = {}
    for _name, _colour, verts in parts:
        _fill(_hull([zc.project(*v) for v in pose_points(verts, heading_deg, pitch_deg)]), rows)
    return rows


def columns(bits):
    """The screen columns set in a row mask."""
    out, x = [], 0
    while bits:
        if bits & 1:
            out.append(x + X_ORIGIN)
        bits >>= 1
        x += 1
    return out


def reversed_parts(parts):
    """The parts turned half a revolution about z: the front cab running backwards, as the rear cab (D-3209)."""
    return [(name, colour, tuple((-x, -y, z) for x, y, z in verts)) for name, colour, verts in parts]


def depth(point):
    """Nearness to the viewer of an anchor-relative world point: (1, 1, 1) projects to no screen offset
    (zc.project), so it is the view axis, and the camera looks down it from +z."""
    return point[0] + point[1] + point[2]


def front_depth(verts, q):
    """The nearest depth of the convex solid with posed vertices `verts` along the view ray through screen point `q`,
    or None when the ray misses it: the upper envelope of the vertices lifted by depth, evaluated at q (the best
    triangle of vertices whose projection contains q)."""
    lifted = [(*zc.project(*v), depth(v)) for v in verts]
    best = None
    n = len(lifted)
    for i in range(n):
        ax, ay, ad = lifted[i]
        for j in range(i + 1, n):
            bx, by, bd = lifted[j]
            for k in range(j + 1, n):
                cx, cy, cd = lifted[k]
                det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
                if abs(det) < 1e-9:
                    continue
                u = ((by - cy) * (q[0] - cx) + (cx - bx) * (q[1] - cy)) / det
                v = ((cy - ay) * (q[0] - cx) + (ax - cx) * (q[1] - cy)) / det
                if u < -1e-9 or v < -1e-9 or u + v > 1 + 1e-9:
                    continue
                d = u * ad + v * bd + (1 - u - v) * cd
                best = d if best is None else max(best, d)
    return best


def posed(parts, heading_deg, pitch_deg):
    return [(name, colour, pose_points(verts, heading_deg, pitch_deg)) for name, colour, verts in parts]


# ---- the packaged images -------------------------------------------------------------------------------------------

def load_object(directory=OBJECT_DIR):
    with open(os.path.join(directory, "object.json")) as fh:
        return json.load(fh)


def image_pixels(directory, entry):
    """{(sx, sy): (r, g, b)} anchor-relative, as the engine draws the image."""
    w, h, rows = zc.read_png(os.path.join(directory, entry["path"]))
    return {(x + entry["x"], y + entry["y"]): tuple(rows[y][x * 4:x * 4 + 3])
            for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}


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


def _mask(pixels):
    rows = {}
    for x, y in pixels:
        rows[y] = rows.get(y, 0) | (1 << (x - X_ORIGIN))
    return rows


def _lowest(rows):
    """{column: lowest row} of a row mask."""
    out = {}
    for y in sorted(rows):
        for x in columns(rows[y]):
            out[x] = y
    return out


# ---- bogie contacts on the rail plane -------------------------------------------------------------------------------

def visible_bottoms(parts, heading_deg, pitch_deg, bogie_rows=None):
    """{column: row} of the posed bogies' lowest pixel in each column where nothing nearer the viewer covers it (a
    car tipped toward the camera can hide its bogies under the coachwork). `bogie_rows`: the bogies' raster, when
    the caller has it."""
    if bogie_rows is None:
        bogie_rows = raster([p for p in parts if p[1] == "bogie"], heading_deg, pitch_deg)
    expected = _lowest(bogie_rows)
    solids = [(colour, verts, raster([part], heading_deg, pitch_deg))
              for part, (_n, colour, verts) in zip(parts, posed(parts, heading_deg, pitch_deg))]
    out = {}
    for x, y in expected.items():
        q = (x + 0.5, y + 0.5)
        covering = [(c, v) for c, v, rows in solids if (rows.get(y, 0) >> (x - X_ORIGIN)) & 1]
        bogie = max((d for c, v in covering if c == "bogie" for d in (front_depth(v, q),) if d is not None),
                    default=None)
        other = max((d for c, v in covering if c != "bogie" for d in (front_depth(v, q),) if d is not None),
                    default=None)
        if bogie is not None and (other is None or bogie >= other - 1e-6):
            out[x] = y
    return out


def contact_errors(pixels, parts, heading_deg, pitch_deg):
    """(per-column row errors of the lowest bogie pixel, uncovered column count, visible column count, stray
    pixels), over the columns where the posed bogies' bottom is in view."""
    near = raster([p for p in parts if p[1] == "bogie"], heading_deg, pitch_deg)
    expected = visible_bottoms(parts, heading_deg, pitch_deg, near)
    drawn = [(x, y) for (x, y), c in pixels.items() if ramp_of(c) == mcp.BOGIE_RAMP]
    measured = _lowest(_mask(drawn))
    errors = {x: measured[x] - expected[x] for x in expected if x in measured}
    stray = [(x, y) for x, y in drawn
             if not any((near.get(y + dy, 0) >> (x + dx - X_ORIGIN)) & 1 for dx in (-1, 0, 1) for dy in (-1, 0, 1))]
    return errors, len(expected) - len(errors), len(expected), stray


def contact_problems(pixels, parts, heading_deg, pitch_deg, tag):
    return contact_report(contact_errors(pixels, parts, heading_deg, pitch_deg), tag)


def contact_report(result, tag):
    """Problems from a contact_errors result."""
    errors, uncovered, total, stray = result
    out = []
    worst = max(errors.items(), key=lambda e: abs(e[1]), default=None)
    if worst is not None and abs(worst[1]) > TOLERANCE_PX:
        out.append(f"{tag}: bogie bottom {worst[1]:+d} px off the rail plane at column {worst[0]}")
    if total == 0 or (total - uncovered) < BOGIE_COVERAGE_MIN * total:
        out.append(f"{tag}: bogie bottoms visible in {total - uncovered} of {total} columns")
    if stray:
        out.append(f"{tag}: {len(stray)} bogie-coloured pixels off the posed bogies, first {stray[0]}")
    return out


# ---- heading -------------------------------------------------------------------------------------------------------

def _mismatch(measured, parts, heading_deg, pitch_deg):
    expected = raster(parts, heading_deg, pitch_deg)
    return sum((measured.get(y, 0) ^ expected.get(y, 0)).bit_count() for y in set(measured) | set(expected))


def measure_heading(pixels, parts, guess_deg, pitch_deg):
    """(heading in degrees, mismatch share) whose posed silhouette fits the image's pixels best, searched within
    HEADING_SEARCH_DEG of `guess_deg`: whole degrees first, then quarter degrees around the best; a run of equal best
    fits reports its middle."""
    measured = _mask(pixels)
    area = max(1, len(pixels))
    coarse = {d: _mismatch(measured, parts, guess_deg + d, pitch_deg)
              for d in range(-int(HEADING_SEARCH_DEG), int(HEADING_SEARCH_DEG) + 1)}
    centre = min(coarse, key=lambda d: (coarse[d], abs(d)))
    fine = {centre + q / 4: _mismatch(measured, parts, guess_deg + centre + q / 4, pitch_deg) for q in range(-4, 5)}
    best = min(fine.values())
    ties = [d for d, m in fine.items() if m == best]
    return guess_deg + (min(ties) + max(ties)) / 2, best / area


def heading_problems(pixels, parts, heading_deg, pitch_deg, tag):
    return heading_report(*measure_heading(pixels, parts, heading_deg, pitch_deg), heading_deg, tag)


def heading_off(measured, heading_deg):
    return (measured - heading_deg + 180.0) % 360.0 - 180.0


def heading_report(measured, mismatch, heading_deg, tag):
    """Problems from a measure_heading result for a slot posed at `heading_deg`."""
    off = heading_off(measured, heading_deg)
    out = []
    if abs(off) > HEADING_TOLERANCE_DEG:
        out.append(f"{tag}: heading measures {off:+.2f} degrees off its yaw")
    if mismatch > MISMATCH_MAX:
        out.append(f"{tag}: best silhouette fit still gets {mismatch:.1%} of the pixels wrong")
    return out


# ---- the whole object ----------------------------------------------------------------------------------------------

def car_models(spec):
    """The parts each of the object's cars draws, in object order (a reversed car is its render turned about)."""
    return [reversed_parts(mcp.car_parts(c["render"])) if c.get("reversed") else mcp.car_parts(c["render"])
            for c in spec["cars"]]


def slot_poses(truth=TRUTH):
    with open(truth) as fh:
        paths = json.load(fh)["paths"]
    return vk.render_poses(paths, *vk.measure_yaw_frame(paths))


def check(directory=OBJECT_DIR, spec_path=SPEC, truth=TRUTH):
    """(problems, worst contact error in px, worst heading error in degrees, worst mismatch share)."""
    with open(spec_path) as fh:
        spec = json.load(fh)
    obj = load_object(directory)
    poses = slot_poses(truth)
    out, worst_contact, worst_heading, worst_mismatch = [], 0, 0.0, 0.0
    for car, parts in enumerate(car_models(spec)):
        for index, pose in enumerate(poses):
            entry = obj["images"][vk.PREVIEW_SLOTS + car * len(poses) + index]
            pixels = image_pixels(directory, entry)
            slot = pose.slot
            tag = f"car {car} ({spec['cars'][car]['render']}{' reversed' if spec['cars'][car].get('reversed') else ''})" \
                  f" {slot.group} r{slot.rank} y{slot.yaw}"
            contact = contact_errors(pixels, parts, pose.heading_deg, pose.pitch_deg)
            worst_contact = max([worst_contact] + [abs(e) for e in contact[0].values()])
            measured, mismatch = measure_heading(pixels, parts, pose.heading_deg, pose.pitch_deg)
            worst_heading = max(worst_heading, abs(heading_off(measured, pose.heading_deg)))
            worst_mismatch = max(worst_mismatch, mismatch)
            out += contact_report(contact, tag)
            out += heading_report(measured, mismatch, pose.heading_deg, tag)
    return out, worst_contact, worst_heading, worst_mismatch


def problems(directory=OBJECT_DIR):
    return check(directory)[0]


def main():
    found, contact, heading, mismatch = check()
    for line in found:
        print(line)
    print(f"worst: bogie bottom {contact} px, heading {heading:.2f} degrees, silhouette mismatch {mismatch:.1%}")
    print(f"{len(found)} problem(s)")
    sys.exit(1 if found else 0)


if __name__ == "__main__":
    main()
