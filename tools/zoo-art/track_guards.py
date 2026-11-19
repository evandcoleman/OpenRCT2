#!/usr/bin/env python3
"""Absolute guards for the monorail's g1 slots (M22b step 14), checked against the paint truth, never art against art.

    python3 -I tools/zoo-art/track_guards.py [--truth docs/zoo/audit/m22b-monorail-paint-truth.json]
                                             [--g1-open data/zoo/g1-open]

Every check is in anchor-relative screen pixels, the truth's own terms (docs/plans/2026-11-19-zoo-m22b-truth.md), with a
1 px tolerance and no residuals:
- track: every rail point and every tile end of every use of an image lies on the beam's running surface (its top
  face), and the beam's top and bottom outline match the box beam swept along the engine path for one of its uses;
- supports: a column image is a column exactly its slot's height standing on its paint point; a foot's top is where
  the column starts and its sole lies on the land the truth records under it; every stack under the beam reaches the
  beam's underside and stays inside the beam (D-3225: underside = path z - RAIL_TOP_BELOW_PATH - BEAM_DEPTH);
- station: the platform deck's top is the engine box's top face, and the slab's top is the track base over the box.
The art is read from the shipped g1-open manifest and sheets, so the guard sees what the engine loads.
"""
import argparse
import collections
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common  # noqa: E402
from base_gfx import monorail, palette, raster, track_kind  # noqa: E402

TOLERANCE_PX = 1
ROOT = os.path.join(HERE, "..", "..")
TRUTH = os.path.join(ROOT, "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")
G1_OPEN = os.path.join(ROOT, "data", "zoo", "g1-open")
SAMPLE = 0.125             # world units between silhouette samples
SIGNAL_COLUMNS = 6         # columns the red-light platform's signal post may stand in front of its deck
CENTRE_BAND = 0.25         # a sample stands for its pixel column when this close to the column's centre


# ---- pixels ---------------------------------------------------------------------------------------------------------

def pixels_of(cropped):
    """{(sx, sy): palette index} of a cropped sprite (rows, w, h, xo, yo), anchor-relative."""
    rows, _w, _h, xo, yo = cropped
    return {(xo + x, yo + y): v for y, row in enumerate(rows) for x, v in enumerate(row) if v is not None}


def load_g1_open(directory):
    """{g1 id: anchor-relative pixels} for every slot of the shipped manifest that has a sprite."""
    with open(os.path.join(directory, "manifest.json"), encoding="utf-8") as fh:
        manifest = json.load(fh)
    sheets = {}

    def sheet(name):
        if name not in sheets:
            _width, _height, rows = zoo_common.read_png(os.path.join(directory, name))
            sheets[name] = rows
        return sheets[name]

    index = {tuple(rgb): i for i, rgb in enumerate(palette.PALETTE)}
    out = {}
    for block in manifest["g1"]:
        for i, name in enumerate(block["sprites"]):
            record = manifest["sprites"].get(name) if name else None
            if record is None:
                continue
            rows = sheet(record["sheet"])
            pix = {}
            for y in range(record["srcHeight"]):
                row = rows[record["srcY"] + y]
                for x in range(record["srcWidth"]):
                    o = (record["srcX"] + x) * 4
                    if row[o + 3]:
                        pix[(record["x"] + x, record["y"] + y)] = index[tuple(row[o:o + 3])]
            out[block["start"] + i] = pix
    return out


def near(pix, point, colours=None, tol=TOLERANCE_PX):
    px, py = point
    return any((px + dx, py + dy) in pix and (colours is None or pix[(px + dx, py + dy)] in colours)
               for dx in range(-tol, tol + 1) for dy in range(-tol, tol + 1))


def outline(pix, colours=None):
    """{column: (top row, bottom row)} of the pixels (in `colours` when given)."""
    out = {}
    for (x, y), v in pix.items():
        if colours is not None and v not in colours:
            continue
        top, bottom = out.get(x, (y, y))
        out[x] = (min(top, y), max(bottom, y))
    return out


SUB_COLUMN = 0.125          # screen x resolution of the boundary inside a column's centre band


def silhouette(points):
    """{column: (top rows, bottom rows, screen height)} of world points (view frame, anchor-relative) projected: raster.Sprite fills a
    pixel when its centre lies on a face, so a pixel counts as covered when a sample lands within CENTRE_BAND of its
    centre both ways (a face's sliver thinner than that covers none). The centre band is binned by SUB_COLUMN and each
    bin gives its own first and last covered row; a column's top rows and bottom rows are the (lowest, highest) of those,
    so a boundary that runs steeply across the band (a silhouette corner) is known at every x the band allows. Columns
    whose centre no sample reaches are left out: where a face ends inside the band, the pixel centre lies off it."""
    bins, centred, extent = {}, set(), {}
    for x, y, z in points:
        sx, sy = raster.project(x, y, z)
        col = math.floor(sx)
        if abs(sx - (col + 0.5)) > CENTRE_BAND:
            continue
        lo, hi = extent.get(col, (sy, sy))
        extent[col] = (min(lo, sy), max(hi, sy))
        row = math.floor(sy)
        if abs(sy - (row + 0.5)) > CENTRE_BAND:
            continue
        if abs(sx - (col + 0.5)) <= SUB_COLUMN:
            centred.add(col)
        key = (col, math.floor(sx / SUB_COLUMN))
        lo, hi = bins.get(key, (row, row))
        bins[key] = (min(lo, row), max(hi, row))
    tops, bottoms = {}, {}
    for (col, _sub), (lo, hi) in bins.items():
        tops.setdefault(col, []).append(lo)
        bottoms.setdefault(col, []).append(hi)
    return {col: ((min(tops[col]), max(tops[col])), (min(bottoms[col]), max(bottoms[col])),
                  extent[col][1] - extent[col][0])
            for col in tops if col in centred}


def compare(measured, expected, which, label):
    """Errors where a measured outline row strays over 1 px from the rows the expected face covers first (top) or
    last (bottom) inside the column's centre band, on columns inside the expected span (its outermost columns are
    partly covered, so only their neighbours are compared)."""
    errors = []
    cols = sorted(expected)
    for col in cols[1:-1]:
        rows = expected[col][0 if which == "top" else 1]
        want = rows[0] if which == "top" else rows[1]
        got = measured.get(col)
        if got is None and expected[col][2] < 1.0:
            continue                                  # a sliver thinner than a pixel may cover no pixel centre
        if got is None:
            errors.append(f"{label}: column {col} is empty, expected the {which} at {want}")
            continue
        have = got[0] if which == "top" else got[1]
        if not rows[0] - TOLERANCE_PX <= have <= rows[1] + TOLERANCE_PX:
            span = want if rows[0] == rows[1] else f"{rows[0]}..{rows[1]}"
            errors.append(f"{label}: column {col} {which} at row {have}, expected {span}")
    return errors


def frange(a, b, step=SAMPLE):
    n = max(1, int(math.ceil((b - a) / step)))
    return [a + (b - a) * i / n for i in range(n + 1)]


def box_top(x0, x1, y0, y1, z):
    return [(x, y, z) for x in frange(x0, x1) for y in frange(y0, y1)]


# ---- track ----------------------------------------------------------------------------------------------------------

def band(sections, box):
    """Top-face and underside sample points of the box beam swept along `sections` (x, y, z_top, nx, ny), run on past
    the ends and kept inside the tile `box` (the beam stops at the tile edge)."""
    x0, x1, y0, y1 = box
    top, bottom = [], []
    sections = monorail.extended(sections)
    for (ax, ay, az, anx, any_), (bx, by, bz, bnx, bny) in zip(sections, sections[1:]):
        for t in frange(0.0, 1.0, 0.0625):
            x, y, z = ax + t * (bx - ax), ay + t * (by - ay), az + t * (bz - az)
            nx, ny = anx + t * (bnx - anx), any_ + t * (bny - any_)
            length = math.hypot(nx, ny) or 1.0
            for b in frange(-monorail.BEAM_HALF, monorail.BEAM_HALF, 0.25):
                px, py = x + b * nx / length, y + b * ny / length
                if x0 <= px <= x1 and y0 <= py <= y1:
                    top.append((px, py, z))
                    bottom.append((px, py, z - monorail.BEAM_DEPTH))
    return top, bottom


def check_track(truth, gid, uses, pix):
    errors = []
    for u in uses:
        label = f"g1 {gid} {u.piece}/{u.direction}/{u.sequence}@{u.rotation}"
        if track_kind.locate(truth, u) is None:
            errors.append(f"{label}: the engine path does not project onto the truth rail")
            continue
        for point in u.rail:
            if not near(pix, point, monorail.TOP_COLOURS):
                errors.append(f"{label}: rail point {point} is not on the beam's running surface")
        for point in u.ends:
            if not near(pix, point, monorail.TOP_COLOURS):
                errors.append(f"{label}: the beam does not reach the tile end {point}")
    if errors:
        return errors
    # the outline: the swept box of some use's own path (left and right turns share images and their paths differ)
    top_measured, all_measured = outline(pix, monorail.TOP_COLOURS), outline(pix)
    attempts = []
    canonical, image = monorail.image_sections(truth, uses)
    for u in uses:
        sections = image if u is canonical else monorail.beam_sections(truth, u)
        centre = [raster.project(x, y, z) for x, y, z, _nx, _ny in sections]
        if any(not any(abs(cx - rx) <= TOLERANCE_PX and abs(cy - ry) <= TOLERANCE_PX for cx, cy in centre)
               for rx, ry in u.rail):
            attempts.append(f"g1 {gid}: the beam sections of {u.piece}/{u.direction} miss its rail")
            continue
        top, bottom = band(sections, monorail.beam_box(truth, u))
        label = f"g1 {gid} beam of {u.piece}/{u.direction}/{u.sequence}@{u.rotation}"
        problems = compare(top_measured, silhouette(top), "top", label) + \
            compare(all_measured, silhouette(bottom), "bottom", label)
        if not problems:
            return []
        attempts.extend(problems)
    return attempts


# ---- supports -------------------------------------------------------------------------------------------------------

def column_box(half, height):
    side = frange(-half, half)
    top = [(x, y, height) for x in side for y in side]
    bottom = [(x, y, 0.0) for x in side for y in side]
    return top, bottom


def check_support(gid, uses, pix):
    height = monorail.column_height(gid)
    label = f"g1 {gid}"
    if height is not None:
        top, bottom = column_box(monorail.COLUMN_HALF, float(height))
        return compare(outline(pix), silhouette(top), "top", label) + \
            compare(outline(pix), silhouette(bottom), "bottom", label)
    if monorail.is_foot(gid):
        errors = []
        h = monorail.FOOT_HALF
        side = frange(-h, h)
        top = [(x, y, float(monorail.FOOT_HEIGHT)) for x in side for y in side]
        errors += compare(outline(pix), silhouette(top), "top", label)
        for u in uses:
            z = monorail.land_under(u)
            sole = [(x, y, z(x, y)) for x in side for y in side]
            errors += compare(outline(pix), silhouette(sole), "bottom",
                              f"{label} sole on the land of {u.piece}/{u.direction}@{u.rotation} slope {u.slope}")
        return errors
    return [f"{label}: not a boxed support slot"]


def support_stacks(truth):
    """{(piece, direction, sequence, rotation, x, y): (highest column top, a use)} over every support use, z relative
    to the track base."""
    tops = {}
    for gid, raws in truth["g1"].items():
        height = monorail.column_height(int(gid))
        if raws[0]["kind"] != "support" or height is None:
            continue
        for raw in raws:
            u = track_kind.use_of(raw)
            key = (u.piece, u.direction, u.sequence, u.rotation) + tuple(u.paint[:2])
            top = u.paint[2] + height
            if key not in tops or top > tops[key][0]:
                tops[key] = (top, u)
    return tops


def check_stacks(truth):
    """Every support stack under the beam reaches its underside within 1 px and stays inside the beam."""
    errors = []
    for key, (top, u) in sorted(support_stacks(truth).items()):
        path, (ox, oy) = track_kind.locate(truth, u)
        px, py = u.paint[:2]
        d, z = min((math.hypot(vx - px, vy - py), z) for x, y, z, *_ in path
                   for vx, vy in [track_kind.to_view(u.rotation, x - ox, y - oy)])
        if d > monorail.BEAM_HALF:
            continue                                  # beside the beam (under a station platform or slab)
        rail_top = z - zoo_common.RAIL_TOP_BELOW_PATH
        underside = rail_top - monorail.BEAM_DEPTH
        if not underside - TOLERANCE_PX <= top <= rail_top:
            errors.append(f"support stack {key}: top z {top}, beam underside {underside}, running surface {rail_top}")
    return errors


# ---- station --------------------------------------------------------------------------------------------------------

def _deck_errors(gid, u, pix, label):
    """The deck's top is the engine box's top over its footprint; a column may miss it only where the signal stands in
    front (a non-deck pixel on the expected row), in no more than SIGNAL_COLUMNS columns."""
    (ox, oy, oz), (lx, ly, lz) = u.bbox_offset, u.bbox_length
    px, py, pz = u.paint
    expected = silhouette(box_top(ox - px, ox - px + lx, oy - py, oy - py + ly, oz - pz + lz))
    deck = outline(pix, monorail.DECK_COLOURS)
    errors, covered = [], 0
    for col in sorted(expected)[1:-1]:
        problem = compare(deck, {c: expected[c] for c in sorted(expected) if c in (col - 1, col, col + 1)}, "top",
                          label)
        if not problem:
            continue
        rows = expected[col][0]
        hidden = any((col, row) in pix and pix[(col, row)] not in monorail.DECK_COLOURS
                     for row in range(rows[0] - TOLERANCE_PX, rows[1] + TOLERANCE_PX + 1))
        if hidden and monorail.DECKS[gid][1] is not None:
            covered += 1
        else:
            errors += problem
    if covered > SIGNAL_COLUMNS:
        errors.append(f"{label}: {covered} columns hide the deck, more than the signal's")
    return errors


def _fence_errors(gid, u, pix, label):
    """A fence stands on the deck top over its engine box's footprint, its top the box's top. Beyond the box only the
    angle fence's turn and the end signal may reach: columns where the top runs higher are allowed for the signal's
    width only."""
    (ox, oy, oz), (lx, ly, lz) = u.bbox_offset, u.bbox_length
    px, py, pz = u.paint
    x0, x1, y0, y1 = ox - px, ox - px + lx, oy - py, oy - py + ly
    whole = outline(pix)
    bottom = compare(whole, silhouette(box_top(x0, x1, y0, y1, monorail.DECK_TOP - pz)), "bottom", label)
    top = compare(whole, silhouette(box_top(x0, x1, y0, y1, oz - pz + lz)), "top", label)
    if gid in monorail.LIGHT_BACK_ANGLE_FENCED and len(top) <= SIGNAL_COLUMNS:
        top = []
    return bottom + top


def _light_back_errors(u, pix, label):
    """The signal's post stands on the deck top at the centre of its engine box's footprint: the image's lowest pixel
    is the post's nearest foot corner."""
    (ox, oy, _oz), (lx, ly, _lz) = u.bbox_offset, u.bbox_length
    px, py, pz = u.paint
    cx, cy, h = ox - px + lx / 2.0, oy - py + ly / 2.0, monorail.POST_HALF
    feet = [raster.project(cx + dx, cy + dy, monorail.DECK_TOP - pz) for dx in (-h, h) for dy in (-h, h)]
    fx, fy = max(feet, key=lambda p: p[1])
    want_col, want_row = math.floor(fx), math.floor(fy - 0.5)   # the last row whose centre lies over the foot
    have_row = max(y for _x, y in pix)
    have_cols = {x for x, y in pix if y == have_row}
    if abs(have_row - want_row) > TOLERANCE_PX or not any(abs(c - want_col) <= TOLERANCE_PX for c in have_cols):
        return [f"{label}: the signal's foot is at row {have_row} in columns {sorted(have_cols)}, expected row "
                f"{want_row} in column {want_col}"]
    return []


def check_station(gid, uses, pix):
    errors = []
    for u in uses:
        (ox, oy, oz), (lx, ly, lz) = u.bbox_offset, u.bbox_length
        px, py, pz = u.paint
        label = f"g1 {gid} {u.piece}/{u.direction}@{u.rotation}"
        if gid in monorail.STATION_BASE:
            # the slab's top is the track base over the engine box's footprint: the beam rests on it
            top = box_top(ox - px, ox - px + lx, oy - py, oy - py + ly, -pz)
            errors += compare(outline(pix, monorail.SLAB_TOP_COLOURS), silhouette(top), "top", label)
        elif gid in monorail.DECK_AXIS:
            errors += _deck_errors(gid, u, pix, label)
        elif gid in monorail.FENCES:
            errors += _fence_errors(gid, u, pix, label)
        elif gid in monorail.LIGHT_BACK:
            errors += _light_back_errors(u, pix, label)
        else:
            errors.append(f"{label}: no guard for this station slot")
    return errors


# ---- all ------------------------------------------------------------------------------------------------------------

def check(truth, art, ids=None):
    """Every guard over every id the monorail drawers own (or just `ids`, without the stack check); `art` is
    {g1 id: pixels}. Returns error strings."""
    owned = monorail.drawers(truth).kinds()
    errors = []
    for gid, raws in sorted(truth["g1"].items(), key=lambda item: int(item[0])):
        kind = raws[0]["kind"]
        if kind not in owned:
            continue
        gid = int(gid)
        if ids is not None and gid not in ids:
            continue
        uses = track_kind.uses_of(truth, gid, agree=lambda u: u.kind)
        pix = art.get(gid)
        if not pix:
            errors.append(f"g1 {gid}: no open {kind} image")
            continue
        if kind == "track":
            errors += check_track(truth, gid, uses, pix)
        elif kind == "support":
            errors += check_support(gid, uses, pix)
        else:
            errors += check_station(gid, uses, pix)
    return errors + (check_stacks(truth) if ids is None else [])


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--truth", default=TRUTH)
    parser.add_argument("--g1-open", default=G1_OPEN)
    args = parser.parse_args()
    errors = check(track_kind.load_truth(args.truth), load_g1_open(args.g1_open))
    for error in errors:
        print(error)
    print(f"{len(errors)} track guard error(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
