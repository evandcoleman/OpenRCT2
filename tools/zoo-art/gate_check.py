"""Check the M14 staged gate capture (M14 step 9, D-2404). Stdlib only; run with `python3 -I`.

  python3 -I tools/zoo-art/gate_check.py <ZOO_UI_SHOWCASE dir of a ZOO_UI_SHOWCASE_TOUR=m14 run>

The m14 tour saves the gate's edge with no gate (`gate-r<N>-background.png`) and the gate posed shut, half open
(level 2) and open (level 4, 90 degrees), at zoom 0 in each of the four camera rotations with the sim paused, plus a
per-tick trace of a keeper walking through. `gate.json` gives each still's rotation, the screen window round the gate
and the entities overlapping it. The check fails when
  - the stills do not cover exactly the four camera rotations (a tour that dropped one would otherwise pass);
  - any still has an entity in the gate's window (a guest or keeper in front hides the swing);
  - in any rotation, any two poses do not read as different shapes: the door's mask (pose minus background) must
    differ by 1 - IoU >= MIN_SILHOUETTE_CHANGE, with at least MIN_CHANGED_PIXELS pixels changed between the stills;
  - the crossing trace is not smooth: on each pass the door level must rise one step at a time and fall back one
    step at a time, it must open fully at least once and end shut, and the keeper must be drawn on every traced tick.
With --sheet it also writes the stills at native pixels, one row per rotation (background, shut, half, open), and
with --crossing-sheet the keeper's crossing frames (every second tick near the gate, rotation 0) as a grid.
Exit status 1 on any failure. Thresholds and the numbers they were calibrated on are in DECISIONS.md (D-2416).
"""
import argparse
import itertools
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from zoo_common import read_png, write_png  # noqa: E402

POSES = ("shut", "half", "open")
BACKGROUND = "background"
MIN_SILHOUETTE_CHANGE = 0.35
MIN_CHANGED_PIXELS = 150  # a whole door is about 400 px at zoom 0; M13 half vs open changed 4 (D-2416)
OPEN_LEVEL = 4
ROTATIONS = (0, 1, 2, 3)  # the four camera rotations; the tour must capture every one
SHEET_GAP = 2
CROSSING_COLUMNS = 8
SHEET_GAP_RGB = b"\xff\xff\xff"


def window_pixels(rows, window):
    """{(x, y): (r, g, b)} for the screen window (inclusive left/top/right/bottom), clipped to the image, in
    window-relative coordinates: each still is cropped round the gate where it was on screen, so a view that had not
    quite stopped scrolling still lines up with the others."""
    height, width = len(rows), len(rows[0]) // 4 if rows else 0
    pixels = {}
    for y in range(max(0, window["top"]), min(height, window["bottom"] + 1)):
        row = rows[y]
        for x in range(max(0, window["left"]), min(width, window["right"] + 1)):
            pixels[(x - window["left"], y - window["top"])] = bytes(row[x * 4:x * 4 + 3])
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
            problems.append(
                f"{a} vs {b}: 1-IoU {change:.3f} (min {min_change}), {pixels} px changed (min {min_pixels})")
    return problems, metrics


def occluder_problems(gate):
    return [f"rotation {still.get('rotation', 0)} {still['pose']}: {len(still['occluders'])} entities in the gate "
            f"window {still['occluders']}"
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
    jumps = [(trace[i]["tick"], levels[i - 1], levels[i]) for i in range(1, len(levels))
             if abs(levels[i] - levels[i - 1]) > 1]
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


def pose_sheet(crops, size):
    """(width, height, RGBA rows) of a native-pixel review sheet: one row per rotation (sorted), columns background,
    shut, half and open. `crops` maps rotation to four window-relative pixel maps of `size` (width, height)."""
    cell_w, cell_h = size
    columns = len(next(iter(crops.values())))
    width = columns * cell_w + (columns - 1) * SHEET_GAP
    height = len(crops) * cell_h + (len(crops) - 1) * SHEET_GAP
    gap = SHEET_GAP_RGB + b"\xff"
    rows = [bytearray(gap * width) for _ in range(height)]
    for r, rotation in enumerate(sorted(crops)):
        for c, pixels in enumerate(crops[rotation]):
            for (x, y), rgb in pixels.items():
                if 0 <= x < cell_w and 0 <= y < cell_h:
                    px, py = c * (cell_w + SHEET_GAP) + x, r * (cell_h + SHEET_GAP) + y
                    rows[py][px * 4:px * 4 + 4] = rgb + b"\xff"
    return width, height, rows


def write_sheet(out_dir, path):
    """The m14 stills as a native-pixel sheet (pose_sheet) at `path`."""
    with open(os.path.join(out_dir, "gate.json"), encoding="utf-8") as handle:
        gate = json.load(handle)
    by_rotation = {}
    for still in gate.get("stills", []):
        by_rotation.setdefault(still.get("rotation", 0), {})[still["pose"]] = still
    crops, size = {}, None
    for rotation, stills in by_rotation.items():
        crops[rotation] = [
            window_pixels(read_png(os.path.join(out_dir, stills[name]["file"]))[2], stills[name]["window"])
            for name in (BACKGROUND, *POSES)]
        window = stills[BACKGROUND]["window"]
        size = (window["right"] - window["left"] + 1, window["bottom"] - window["top"] + 1)
    write_png(path, *pose_sheet(crops, size))


def write_crossing_sheet(out_dir, path, columns=CROSSING_COLUMNS):
    """The saved crossing frames, cut from the rotation-0 gate window, as a native-pixel grid at `path`."""
    with open(os.path.join(out_dir, "gate.json"), encoding="utf-8") as handle:
        gate = json.load(handle)
    window = next(s["window"] for s in gate["stills"] if s.get("rotation", 0) == 0 and s["pose"] == BACKGROUND)
    frames = [window_pixels(read_png(os.path.join(out_dir, t["file"]))[2], window)
              for t in gate["crossing"] if t.get("file")]
    grid = {row: frames[row * columns:(row + 1) * columns] for row in range((len(frames) + columns - 1) // columns)}
    blank = {}
    grid = {row: cells + [blank] * (columns - len(cells)) for row, cells in grid.items()}
    size = (window["right"] - window["left"] + 1, window["bottom"] - window["top"] + 1)
    write_png(path, *pose_sheet(grid, size))


def check(out_dir):
    """(problems, metrics) for one m14 tour output directory; poses are compared within each camera rotation."""
    with open(os.path.join(out_dir, "gate.json"), encoding="utf-8") as handle:
        gate = json.load(handle)
    problems = [f"tour: {v}" for v in gate.get("violations", [])]
    by_rotation = {}
    for still in gate.get("stills", []):
        by_rotation.setdefault(still.get("rotation", 0), {})[still["pose"]] = still
    if not by_rotation:
        return problems + ["gate.json has no stills"], {}
    if sorted(by_rotation) != list(ROTATIONS):
        problems.append(f"rotations captured {sorted(by_rotation)}, expected {list(ROTATIONS)}")
    metrics = {}
    for rotation, stills in sorted(by_rotation.items()):
        missing = [name for name in (BACKGROUND, *POSES) if name not in stills or "window" not in stills[name]]
        if missing:
            problems.append(f"rotation {rotation}: missing stills or windows {missing}")
            continue
        pixels = {name: window_pixels(read_png(os.path.join(out_dir, stills[name]["file"]))[2], stills[name]["window"])
                  for name in (BACKGROUND, *POSES)}
        issues, found = pose_problems({name: pixels[name] for name in POSES}, pixels[BACKGROUND])
        problems += [f"rotation {rotation}: {issue}" for issue in issues]
        metrics.update({f"r{rotation} {pair}": values for pair, values in found.items()})
    problems += occluder_problems(gate) + crossing_problems(gate.get("crossing", []))
    return problems, metrics


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("out_dir")
    parser.add_argument("--sheet", help="also write the stills as a native-pixel sheet here (rotations x poses)")
    parser.add_argument("--crossing-sheet", help="also write the keeper's crossing frames as a native-pixel grid here")
    args = parser.parse_args(argv)
    if args.sheet:
        write_sheet(args.out_dir, args.sheet)
    if args.crossing_sheet:
        write_crossing_sheet(args.out_dir, args.crossing_sheet)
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
