"""Check the M14 staged gate capture (M14 step 9, D-2404). Stdlib only; run with `python3 -I`.

  python3 -I tools/zoo-art/gate_check.py <ZOO_UI_SHOWCASE dir of a ZOO_UI_SHOWCASE_TOUR=m14 run>

The m14 tour saves the gate's edge with no gate (`gate-background.png`) and the gate posed shut, at 45 and at 90
degrees, all at zoom 0 with the sim paused, plus a per-tick trace of a keeper walking through. `gate.json` gives the
screen window round the gate and the entities overlapping it in each still. The check fails when
  - any still has an entity in the gate's window (a guest or keeper in front hides the swing);
  - any two poses do not read as different shapes: the door's mask (pose minus background) must differ by
    1 - IoU >= MIN_SILHOUETTE_CHANGE, with at least MIN_CHANGED_PIXELS pixels changed between the two stills;
  - the crossing trace is not smooth: on each pass the door level must rise one step at a time and fall back one
    step at a time, it must open fully at least once and end shut, and the keeper must be drawn on every traced tick.
Exit status 1 on any failure. Thresholds and the numbers they were calibrated on are in DECISIONS.md (D-2416).
"""
import argparse
import itertools
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from zoo_common import read_png  # noqa: E402

POSES = ("shut", "half", "open")
BACKGROUND = "background"
MIN_SILHOUETTE_CHANGE = 0.35
MIN_CHANGED_PIXELS = 600
OPEN_LEVEL = 4


def window_pixels(rows, window):
    """{(x, y): (r, g, b)} for the screen window (inclusive left/top/right/bottom), clipped to the image."""
    height, width = len(rows), len(rows[0]) // 4 if rows else 0
    pixels = {}
    for y in range(max(0, window["top"]), min(height, window["bottom"] + 1)):
        row = rows[y]
        for x in range(max(0, window["left"]), min(width, window["right"] + 1)):
            pixels[(x, y)] = bytes(row[x * 4:x * 4 + 3])
    return pixels


def door_mask(background, pose):
    """Pixels where the pose still differs from the no-gate background: the door as painted."""
    return {xy for xy, rgb in pose.items() if background.get(xy) != rgb}


def silhouette_change(a, b):
    """1 - IoU of two masks (0 for two empty masks)."""
    union = a | b
    return 1.0 - len(a & b) / len(union) if union else 0.0


def changed_pixels(a, b):
    """Pixels whose colour differs between two stills of the same window."""
    return sum(1 for xy, rgb in a.items() if b.get(xy) != rgb)


def pose_problems(stills, background, min_change=MIN_SILHOUETTE_CHANGE, min_pixels=MIN_CHANGED_PIXELS):
    """(problems, metrics) for every pair of poses; `stills` maps pose name to window pixels."""
    problems, metrics = [], {}
    masks = {name: door_mask(background, pixels) for name, pixels in stills.items()}
    for name, mask in masks.items():
        if not mask:
            problems.append(f"{name}: no door drawn (identical to the background)")
    for a, b in itertools.combinations(sorted(stills, key=POSES.index), 2):
        change = silhouette_change(masks[a], masks[b])
        pixels = changed_pixels(stills[a], stills[b])
        metrics[f"{a}-{b}"] = {"silhouetteChange": round(change, 3), "changedPixels": pixels}
        if change < min_change or pixels < min_pixels:
            problems.append(f"{a} vs {b}: 1-IoU {change:.3f} (min {min_change}), {pixels} px changed (min {min_pixels})")
    return problems, metrics


def occluder_problems(gate):
    return [f"{still['pose']}: {len(still['occluders'])} entities in the gate window {still['occluders']}"
            for still in gate.get("stills", []) if still.get("occluders")]


def swings(levels):
    """Maximal runs of open levels (> 0): one per pass through the gate."""
    runs, current = [], []
    for level in levels:
        if level > 0:
            current.append(level)
        elif current:
            runs.append(current)
            current = []
    return runs + ([current] if current else [])


def crossing_problems(trace, open_level=OPEN_LEVEL):
    """Each pass swings the door open one level at a time and shut one level at a time; it ends shut; the keeper
    is drawn on every tick. A keeper going in and back out makes two swings."""
    if not trace:
        return ["crossing: no ticks traced"]
    problems = [f"crossing tick {t['tick']}: keeper not drawn" for t in trace if not t["visible"]]
    levels = [t["level"] for t in trace]
    jumps = [(trace[i]["tick"], levels[i - 1], levels[i]) for i in range(1, len(levels)) if abs(levels[i] - levels[i - 1]) > 1]
    problems += [f"crossing tick {tick}: door jumped from level {a} to {b}" for tick, a, b in jumps]
    for swing in swings(levels):
        peak = swing.index(max(swing))
        rising, falling = swing[:peak + 1], swing[peak:]
        if any(b < a for a, b in zip(rising, rising[1:])) or any(b > a for a, b in zip(falling, falling[1:])):
            problems.append(f"crossing: a swing does not open once and shut once ({swing})")
    if max(levels) < open_level:
        problems.append(f"crossing: the door never opens fully (max level {max(levels)})")
    if levels[-1] != 0:
        problems.append(f"crossing: the door is still open when the trace ends (level {levels[-1]})")
    return problems


def check(out_dir):
    """(problems, metrics) for one m14 tour output directory."""
    with open(os.path.join(out_dir, "gate.json"), encoding="utf-8") as handle:
        gate = json.load(handle)
    problems = [f"tour: {v}" for v in gate.get("violations", [])]
    if "window" not in gate:
        return problems + ["gate.json has no window"], {}
    files = {still["pose"]: still["file"] for still in gate.get("stills", [])}
    missing = [name for name in (BACKGROUND, *POSES) if name not in files]
    if missing:
        return problems + [f"missing stills: {missing}"], {}
    pixels = {name: window_pixels(read_png(os.path.join(out_dir, files[name]))[2], gate["window"])
              for name in (BACKGROUND, *POSES)}
    pose_issues, metrics = pose_problems({name: pixels[name] for name in POSES}, pixels[BACKGROUND])
    problems += occluder_problems(gate) + pose_issues + crossing_problems(gate.get("crossing", []))
    return problems, metrics


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out_dir")
    args = parser.parse_args(argv)
    problems, metrics = check(args.out_dir)
    for pair, values in metrics.items():
        print(f"{pair}: 1-IoU {values['silhouetteChange']}, {values['changedPixels']} px changed")
    for problem in problems:
        print(f"FAIL {problem}")
    if problems:
        return 1
    print("gate_check: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
