#!/usr/bin/env python3
"""Review sheets and an offline trace check for the m21b tour (ZOO_UI_SHOWCASE_TOUR=m21b, D-3121). Stdlib only.

    python3 -I tools/zoo-art/m21b_review.py <tour out dir> [--out docs/zoo/screenshots]

Reads <dir>/m21b.json and the game screenshots beside it (paletted PNGs at native pixels) and writes, per swimmer
(`otter`, `penguin`, `capybara`):
  m21b-<who>-rotations.png   the exhibit cut from the four rotation stills, centred on the swimmer, side by side
  m21b-<who>-swim.png        every second captured swim frame, a window around the swimmer, in order
Every crop is native pixels, enlarged SCALE x by pixel replication only (no filtering), so a pixel in the sheet is a
block of identical pixels. It also re-checks the trace on its own (exit 1 on a violation): drawn every sample, z on the
surface it stands on, swim exactly over flooded water, z never changing, the step per game tick bounded, and it moves only
in a walk or swim pose (never sliding in idle or eat).
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402

SCALE = 3
STILL_BOX = (220, 150)  # native px around the swimmer in a rotation still
SWIM_BOX = (72, 48)  # native px around the swimmer in a swim frame
SWIM_ABOVE = 32  # of SWIM_BOX's height, how much lies above the swimmer's anchor
GAP = 4  # px between cells, before scaling
BACKGROUND = b"\x20\x20\x20\xff"
MAX_STEP_PER_TICK = 4  # world units: both swimmers' fastest gait is under 1.5 units a tick, |dx| + |dy| <= 2 x 2
MOVING_ANIMS = (0, 3)  # Zoo::AnimalAnimation walk and swim: the only poses that may change position


def crop(path, cx, cy, box, above):
    width, height, rows = zc.read_png(path)
    w, h = box
    x0, y0 = cx - w // 2, cy - above
    out = []
    for y in range(y0, y0 + h):
        line = bytearray()
        for x in range(x0, x0 + w):
            line += bytes(rows[y][x * 4:x * 4 + 4]) if 0 <= x < width and 0 <= y < height else BACKGROUND
        out.append(line)
    return w, h, out


def sheet(cells, out_path):
    """Cells side by side, each SCALE x by pixel replication."""
    w = sum(c[0] for c in cells) + GAP * (len(cells) + 1)
    h = max(c[1] for c in cells) + 2 * GAP
    canvas = [bytearray(BACKGROUND * w) for _ in range(h)]
    x = GAP
    for cw, ch, rows in cells:
        for j in range(ch):
            canvas[GAP + j][x * 4:(x + cw) * 4] = rows[j]
        x += cw + GAP
    big = []
    for row in canvas:
        line = bytearray()
        for i in range(w):
            line += bytes(row[i * 4:i * 4 + 4]) * SCALE
        big.extend([bytes(line)] * SCALE)
    zc.write_png(out_path, w * SCALE, h * SCALE, big)
    print(f"wrote {out_path} ({len(cells)} cells)")


def trace_problems(trace):
    problems, last = [], None
    for s in trace:
        where = f"{s['who']} tick {s['gameTick']}"
        if not s["visible"]:
            problems.append(f"{where}: not drawn")
        if s["z"] != max(s["ground"], s["water"]):
            problems.append(f"{where}: z {s['z']} is not the surface {max(s['ground'], s['water'])}")
        if s["swim"] != s["flooded"]:
            problems.append(f"{where}: swim {s['swim']} over flooded {s['flooded']}")
        if last is not None and last["who"] == s["who"]:
            dt = s["gameTick"] - last["gameTick"]
            step = abs(s["x"] - last["x"]) + abs(s["y"] - last["y"])
            if dt <= 0 or step > MAX_STEP_PER_TICK * dt:
                problems.append(f"{where}: {step} units in {dt} ticks")
            if s["z"] != last["z"]:
                problems.append(f"{where}: z {last['z']} -> {s['z']}")
            if step > 0 and s["anim"] not in MOVING_ANIMS:
                problems.append(f"{where}: moves {step} units in standing pose {s['anim']}")
        last = s
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tour_dir")
    ap.add_argument("--out", default=os.path.join(HERE, "..", "..", "docs", "zoo", "screenshots"))
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.tour_dir, "m21b.json")) as fh:
        run = json.load(fh)
    problems = trace_problems(run["trace"]) + [f"tour: {v}" for v in run["violations"]]
    for who in sorted({s["who"] for s in run["trace"]}):
        stills = sorted((s for s in run["stills"] if s["who"] == who), key=lambda s: s["rotation"])
        cells = [crop(os.path.join(args.tour_dir, s["file"]), *s["screen"], STILL_BOX, STILL_BOX[1] * 2 // 3)
                 for s in stills if "screen" in s]
        if cells:
            sheet(cells, os.path.join(args.out, f"m21b-{who}-rotations.png"))
        frames = [s for s in run["trace"] if s["who"] == who and s["file"] and "screen" in s]
        cells = [crop(os.path.join(args.tour_dir, s["file"]), *s["screen"], SWIM_BOX, SWIM_ABOVE) for s in frames[::2]]
        if cells:
            sheet(cells[:16], os.path.join(args.out, f"m21b-{who}-swim.png"))
        swims = [s for s in run["trace"] if s["who"] == who and s["swim"]]
        print(f"{who}: {sum(1 for s in run['trace'] if s['who'] == who)} samples, {len(swims)} swimming, "
              f"{len(frames)} frames")
    for p in problems:
        print("FAIL", p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
