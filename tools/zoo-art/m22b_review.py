#!/usr/bin/env python3
"""Review sheets and an offline trace check for the m22b tour (ZOO_UI_SHOWCASE_TOUR=m22b, the zoo monorail). Stdlib only.

    python3 -I tools/zoo-art/m22b_review.py <tour out dir> [--out docs/zoo/screenshots]

Reads <dir>/m22b.json and the game screenshots beside it (native pixels) and writes
  m22b-train-rotations.png   the train over the zebras at zoom 0 in the four rotations, side by side
  m22b-train-zooms.png       rotation 0 at zoom 0, 1 and 2
  m22b-station-rotations.png the station, entrance and exit with the train at the platform, four rotations
Every crop is native pixels, enlarged by pixel replication only. It re-checks the per-tick trace on its own, against
the committed paint-truth file (docs/zoo/audit/m22b-monorail-paint-truth.json) and not against the C++ checks' numbers
(exit 1 on a violation):
  - every car is drawn every tick, never visible, hidden, visible;
  - a car moves at most what its velocity buys (Vehicle.TrackMotion.cpp: (velocity >> 10) * 42 distance, 6554 at least
    per path step, plus the carried remainder and the piece-change step) between two ticks, and turns at most a frame
    a tick;
  - the car sits on the truth's path point for its piece, direction and progress (1 unit);
  - its bogies' lowest pixel is on the rail line: the bogies' contact patches (models/monorail_car_parts.py) posed on
    that path point at the heading and pitch of the image drawn, projected with the engine's projection for the view
    rotation, rasterised by pixel centres, within 1 px;
and checks the pictures themselves: each pass still has both cars over the pen's inner rows, with a zebra under the
train, and each station still has the head car stopped at the platform. At zoom 0 a bogie-ramp pixel of each car (on
its own posed contact patches) lies on that expected row within 1 px in the screenshot (a station's rail or entrance may
hide one car's bogies; the screenshot is the frame the game drew, up to DRAW_LAG ticks before the capture's tick, and
the best lag counts).
"""
import argparse
import json
import math
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vehicle_guards as vg  # noqa: E402
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402
from models import monorail_car_parts as mcp  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
TRUTH = os.path.join(ROOT, "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")
DEFAULT_OUT = os.path.join(ROOT, "docs", "zoo", "screenshots")
PIECE_NAMES = {0: "flat", 1: "endStation", 2: "beginStation", 3: "middleStation", 4: "up25", 5: "up60", 6: "flatToUp25",
               7: "up25ToUp60", 8: "up60ToUp25", 9: "up25ToFlat", 10: "down25", 11: "down60", 12: "flatToDown25",
               13: "down25ToDown60", 14: "down60ToDown25", 15: "down25ToFlat", 43: "rightQuarterTurn3Tiles",
               42: "leftQuarterTurn3Tiles"}
YAW_FRAMES = 32
CHEAPEST_STEP = 6554
STEP_SLACK = 2
POSITION_TOLERANCE = 1
ROW_TOLERANCE = 1
DRAW_LAG = 4
NEAR = 2                     # px a bogie pixel may lie outside its posed contact patch (the bogie has height)
WINDOW = 56                  # px each side of a car's anchor searched for its bogies
PASS_FIRST_ROW, PASS_LAST_ROW, PASS_COLUMN = 20, 23, 12
SCALE = 3
BOX = (260, 200)
GAP = 4
BACKGROUND = b"\x20\x20\x20\xff"
PITCH_UP12, PITCH_UP25 = 1, 2


# ---- geometry -------------------------------------------------------------------------------------------------------

def rotate(x, y, rotation):
    """CoordsXY::rotate."""
    return [(x, y), (y, -x), (-x, -y), (-y, x)][rotation]


def screen(x, y, z, rotation):
    """Translate3DTo2DWithZ, continuous."""
    rx, ry = rotate(x, y, rotation)
    return ry - rx, (rx + ry) / 2.0 - z


class Truth:
    def __init__(self, path=TRUTH):
        with open(path) as fh:
            self.paths = json.load(fh)["paths"]
        self.yaw0, self.sense = vk.measure_yaw_frame(self.paths)
        self.climb = {PITCH_UP12: vk.measure_pitch_deg(self.paths, PITCH_UP12),
                      PITCH_UP25: vk.measure_pitch_deg(self.paths, PITCH_UP25)}

    def point(self, car):
        """The engine's path point (world) for the car's piece, direction and progress, or None."""
        name = PIECE_NAMES.get(car["piece"])
        path = self.paths.get(f"{name}/{car['direction']}") if name else None
        if path is None or car["progress"] >= len(path):
            return None
        p = path[car["progress"]]
        return car["track"][0] + p[0], car["track"][1] + p[1], car["track"][2] + p[2]

    def expected_bottom_row(self, car, rotation):
        """The lowest pixel row, relative to the anchor, whose centre lies on a bogie contact patch."""
        quads = self.bogie_quads(car, rotation)
        rows = [r for r in (lowest_row_inside(q) for q in quads) if r is not None]
        return max(rows) if rows else None

    def bogie_quads(self, car, rotation):
        """The bogies' contact patches, posed on the path point and projected, relative to the anchor."""
        point = self.point(car)
        if point is None or car["group"] == 255:
            return []
        pitch = {0: 0.0, 1: self.climb[PITCH_UP12], 2: self.climb[PITCH_UP25]}[car["group"]]
        if car["rank"] == 1:
            pitch = -pitch
        yaw = (car["paintedYaw"] - 8 * rotation) % YAW_FRAMES
        heading = self.yaw0 + self.sense * vk.YAW_DEGREES * yaw
        anchor = screen(car["x"], car["y"], car["anchorZ"], rotation)
        quads = []
        for centre in (mcp.BOGIE_X, -mcp.BOGIE_X):
            quad = []
            for along, across in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                x = centre + along * mcp.BOGIE_HALF_LENGTH
                (wx, wy, wz), = vg.pose_points([(x, across * mcp.BOGIE_HALF_WIDTH, mcp.RAIL_Z)], heading, pitch)
                sx, sy = screen(point[0] + wx, point[1] + wy, point[2] + wz, rotation)
                quad.append((sx - anchor[0], sy - anchor[1]))
            quads.append(quad)
        return quads


def lowest_row_inside(quad):
    """The lowest pixel row whose centre lies inside the convex `quad` (pixel (x, y) covers [x, x+1) x [y, y+1))."""
    ys = [y for _x, y in quad]
    for row in range(math.floor(max(ys)), math.floor(min(ys)) - 1, -1):
        y = row + 0.5
        xs = []
        for i in range(len(quad)):
            (x0, y0), (x1, y1) = quad[i], quad[(i + 1) % len(quad)]
            if (y0 <= y) != (y1 <= y):
                xs.append(x0 + (y - y0) * (x1 - x0) / (y1 - y0))
        if xs and math.ceil(min(xs) - 0.5) <= math.floor(max(xs) - 0.5):
            return row
    return None


# ---- the trace ------------------------------------------------------------------------------------------------------

FIELDS = ("car", "x", "y", "z", "yaw", "pitch", "velocity", "tx", "ty", "tz", "piece", "direction", "progress", "drawn",
          "image", "group", "rank", "paintedYaw", "anchorZ", "bogieRow")


def decode(row):
    """Per-tick rows from the tour's json: [{tick, rotation, cars: [car dict]}]."""
    out = []
    for r in row:
        cars = []
        for values in r["cars"]:
            c = dict(zip(FIELDS, values))
            c["track"] = (c["tx"], c["ty"], c["tz"])
            c["progress"] = c["progress"]
            cars.append(c)
        out.append({"tick": r["tick"], "rotation": r["rotation"], "cars": cars})
    return out


def units_per_tick(velocity):
    return ((abs(velocity) >> 10) * 42) // CHEAPEST_STEP + STEP_SLACK


def trace_problems(ticks, truth):
    out = []
    seen, hidden = set(), set()
    worst_row, worst_pos = 0, 0
    for t, row in enumerate(ticks):
        for car in row["cars"]:
            where = f"tick {row['tick']} car {car['car']}"
            if not car["drawn"]:
                out.append(f"{where}: not drawn")
                if car["car"] in seen:
                    hidden.add(car["car"])
            else:
                if car["car"] in hidden:
                    out.append(f"{where}: visible, hidden, visible")
                seen.add(car["car"])
            if t > 0 and car["car"] < len(ticks[t - 1]["cars"]):
                before = ticks[t - 1]["cars"][car["car"]]
                dt = row["tick"] - ticks[t - 1]["tick"]
                step = max(abs(car["x"] - before["x"]), abs(car["y"] - before["y"]), abs(car["z"] - before["z"]))
                fastest = max(units_per_tick(row["cars"][0]["velocity"]), units_per_tick(ticks[t - 1]["cars"][0]["velocity"]))
                if dt > 0 and step > dt * fastest:
                    out.append(f"{where}: moved {step} units in {dt} ticks, at most {dt * fastest} at its velocity")
                turn = abs(car["yaw"] - before["yaw"])
                if dt > 0 and min(turn, YAW_FRAMES - turn) > dt:
                    out.append(f"{where}: yaw turned {min(turn, YAW_FRAMES - turn)} frames in {dt} ticks")
            point = truth.point(car)
            if point is None:
                out.append(f"{where}: no truth path for piece {car['piece']}/{car['direction']} progress {car['progress']}")
                continue
            off = max(abs(point[0] - car["x"]), abs(point[1] - car["y"]), abs(point[2] - car["z"]))
            worst_pos = max(worst_pos, off)
            if off > POSITION_TOLERANCE:
                out.append(f"{where}: {off} units off the engine's path point")
            if car["drawn"] and car["bogieRow"] is None:
                out.append(f"{where}: no bogie pixel in the image drawn")
            elif car["drawn"]:
                expected = truth.expected_bottom_row(car, row["rotation"])
                if expected is not None:
                    err = car["bogieRow"] - expected
                    worst_row = max(worst_row, abs(err))
                    if abs(err) > ROW_TOLERANCE:
                        out.append(f"{where}: bogie bottom {err:+d} px off the rail line (rotation {row['rotation']})")
    return out, worst_row, worst_pos


# ---- the pictures ---------------------------------------------------------------------------------------------------

def tile_of(v):
    return v // 32


def capture_state_problems(c, meta):
    out = []
    cars = c["cars"]
    if c["kind"] == "pass":
        for i, car in enumerate(cars):
            if tile_of(car["x"]) != PASS_COLUMN or not PASS_FIRST_ROW <= tile_of(car["y"]) <= PASS_LAST_ROW:
                out.append(f"{c['file']}: car {i} is on tile {tile_of(car['x'])},{tile_of(car['y'])}, not over the pen")
        if not any(meta["penRows"][0] <= tile_of(z[1]) <= meta["penRows"][1] and 9 <= tile_of(z[0]) <= 14
                   for z in c["zebras"]):
            out.append(f"{c['file']}: no zebra in the pen")
    else:
        sx, sy = meta["station"]
        head = cars[0]
        if tile_of(head["y"]) != sy or not sx <= tile_of(head["x"]) < sx + 3:
            out.append(f"{c['file']}: the head car is on tile {tile_of(head['x'])},{tile_of(head['y'])}, not at the platform")
    return out


def bogie_rows_in(shot, ax, ay, quads):
    """The screen rows holding a bogie-ramp pixel on this car's own bogies: within NEAR px of a posed contact patch
    (the neighbouring car's bogies are a car length away). A station's front rail or an entrance can hide a bogie, and
    its own art can sit in the same ramp below the car, so the check is that a bogie pixel lies on the rail line's row,
    not that none lies below it."""
    width, height, rows = shot
    boxes = [(min(x for x, _ in q) - NEAR, max(x for x, _ in q) + NEAR, min(y for _, y in q) - 2 * NEAR,
              max(y for _, y in q) + NEAR) for q in quads]
    found = set()
    for y in range(max(0, ay - WINDOW), min(height, ay + WINDOW)):
        line = rows[y]
        for x in range(max(0, ax - WINDOW), min(width, ax + WINDOW)):
            if not any(b[0] <= x - ax <= b[1] and b[2] <= y - ay <= b[3] for b in boxes):
                continue
            if vg.ramp_of(tuple(line[x * 4:x * 4 + 3])) == mcp.BOGIE_RAMP:
                found.add(y)
                break
    return found


def pixel_problems(directory, c, ticks, truth):
    """Zoom-0 stills: the lowest bogie pixel near each car's anchor is on the expected row, for the best lag."""
    shot = zc.read_png(os.path.join(directory, c["file"]))
    by_tick = {r["tick"]: r for r in ticks}
    best = None
    for lag in range(DRAW_LAG + 1):
        row = by_tick.get(c["tick"] - lag)
        if row is None or row["rotation"] != c["rotation"]:
            continue
        errors = []
        for i, car in enumerate(c["cars"]):
            if i >= len(row["cars"]):
                continue
            then = row["cars"][i]
            expected = truth.expected_bottom_row(then, c["rotation"])
            if expected is None or not then["drawn"]:
                continue
            # where the car's anchor was on screen at that tick: its screen position at the capture moved by the
            # projection of the world displacement
            ax0, ay0 = screen(car["x"], car["y"], car["z"], c["rotation"])
            ax1, ay1 = screen(then["x"], then["y"], then["anchorZ"], c["rotation"])
            ax, ay = round(car["screen"][0] + ax1 - ax0), round(car["screen"][1] + ay1 - ay0)
            found = bogie_rows_in(shot, ax, ay, truth.bogie_quads(then, c["rotation"]))
            errors.append(min((r - (ay + expected) for r in found), key=abs) if found else None)
        score = sum(1 for e in errors if e is not None and abs(e) <= ROW_TOLERANCE)
        misses = sum(1 for e in errors if e is not None and abs(e) > ROW_TOLERANCE)
        if best is None or (-misses, score) > (-best[3], best[0]):
            best = (score, lag, errors, misses)
    if best is None:
        return [f"{c['file']}: no trace sample within {DRAW_LAG} ticks of tick {c['tick']}"]
    score, lag, errors, misses = best
    if score == 0 or misses:
        return [f"{c['file']}: bogie bottoms off the rail line in the screenshot: row errors {errors} at lag {lag}"]
    return []


# ---- sheets ---------------------------------------------------------------------------------------------------------

def crop(path, cx, cy, box):
    width, height, rows = zc.read_png(path)
    w, h = box
    out = []
    for y in range(cy - h // 2, cy - h // 2 + h):
        line = bytearray()
        for x in range(cx - w // 2, cx - w // 2 + w):
            line += bytes(rows[y][x * 4:x * 4 + 4]) if 0 <= x < width and 0 <= y < height else BACKGROUND
        out.append(line)
    return w, h, out


def sheet(cells, out_path):
    h = max(c[1] for c in cells)
    width = sum(c[0] for c in cells) + GAP * (len(cells) - 1)
    rows = []
    for y in range(h * SCALE):
        line = bytearray()
        for i, (w, ch, cell) in enumerate(cells):
            for x in range(w * SCALE):
                line += cell[y // SCALE][(x // SCALE) * 4:(x // SCALE) * 4 + 4] if y // SCALE < ch else BACKGROUND
            if i + 1 < len(cells):
                line += BACKGROUND * (GAP * SCALE)
        rows.append(line)
    zc.write_png(out_path, width * SCALE, h * SCALE, rows)


def middle(c):
    xs = [car["screen"][0] for car in c["cars"]]
    ys = [car["screen"][1] for car in c["cars"]]
    return round(sum(xs) / len(xs)), round(sum(ys) / len(ys)) - 20


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("dir")
    ap.add_argument("--out", default=DEFAULT_OUT)
    args = ap.parse_args()
    with open(os.path.join(args.dir, "m22b.json")) as fh:
        tour = json.load(fh)
    truth = Truth()
    ticks = decode(tour["trace"])
    problems, worst_row, worst_pos = trace_problems(ticks, truth)
    captures = tour["captures"]
    passes = {(c["rotation"], c["zoom"]): c for c in captures if c["kind"] == "pass"}
    stations = {c["rotation"]: c for c in captures if c["kind"] == "station"}
    if sorted(passes) != [(r, z) for r in range(4) for z in range(3)]:
        problems.append(f"the train stills cover {sorted(passes)}")
    if sorted(stations) != [0, 1, 2, 3]:
        problems.append(f"the station stills cover {sorted(stations)}")
    for c in captures:
        if not os.path.exists(os.path.join(args.dir, c["file"])):
            problems.append(f"missing capture {c['file']}")
            continue
        problems += capture_state_problems(c, tour)
        if c["zoom"] == 0:
            problems += pixel_problems(args.dir, c, ticks, truth)
    for p in problems[:40]:
        print(p)
    if problems:
        print(f"{len(problems)} problem(s)")
        sys.exit(1)

    os.makedirs(args.out, exist_ok=True)

    def cell(c):
        cx, cy = middle(c)
        return crop(os.path.join(args.dir, c["file"]), cx, cy, BOX)

    sheet([cell(passes[(r, 0)]) for r in range(4)], os.path.join(args.out, "m22b-train-rotations.png"))
    sheet([cell(passes[(0, z)]) for z in range(3)], os.path.join(args.out, "m22b-train-zooms.png"))
    sheet([cell(stations[r]) for r in range(4)], os.path.join(args.out, "m22b-station-rotations.png"))
    print(f"m22b review: OK ({len(ticks)} ticks, {len(captures)} captures, worst bogie row error {worst_row} px, "
          f"worst position error {worst_pos} units)")


if __name__ == "__main__":
    main()
