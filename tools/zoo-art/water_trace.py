#!/usr/bin/env python3
"""Per-frame trace of the water in a run of consecutive game captures (M15 step 5, D-2512).

    python3 -I tools/zoo-art/water_trace.py FRAME_DIR [--glob 'gate-*.png'] [--out trace.json]

Game screenshots are paletted PNGs: a pixel keeps the palette index it was drawn with, and each capture carries the
palette as it stood that frame. The open water overlay draws its ripples in the water-wave and sparkle entries
(230..239), which the engine rotates every frame, so the trace records per frame: how many pixels hold those
entries, which they are, and the colours the palette gave them. It fails (exit 1) when
  * a frame shows no water (WATER_MIN pixels), or the ripples flicker: more than JUMP_MAX of them change place
    between consecutive frames (the overlay is fixed to its tiles; only colours may move);
  * the water does not move: the wave entries' colours are the same in fewer than MOTION_MIN of the frame pairs.
"""
import argparse
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common  # noqa: E402

ANIMATED = range(230, 240)
WAVES = range(230, 235)
WATER_MIN = 200
JUMP_MAX = 0.10
MOTION_MIN = 0.5


def frame_record(path):
    _, _, rows, palette = zoo_common.read_png_indexed(path)
    animated = set(ANIMATED)
    positions = {(x, y) for y, row in enumerate(rows) for x, index in enumerate(row) if index in animated}
    return {"frame": os.path.basename(path), "water": len(positions),
            "waves": [list(palette[i]) for i in WAVES]}, positions


def trace(paths):
    records, problems, previous, moved_pairs = [], [], None, 0
    for path in paths:
        record, positions = frame_record(path)
        if record["water"] < WATER_MIN:
            problems.append("%s: only %d water pixels" % (record["frame"], record["water"]))
        if previous is not None:
            prev_record, prev_positions = previous
            jump = len(positions ^ prev_positions) / max(1, len(prev_positions))
            record["jump"] = round(jump, 4)
            if jump > JUMP_MAX:
                problems.append("%s: %.0f%% of the ripples moved place" % (record["frame"], 100 * jump))
            record["moved"] = record["waves"] != prev_record["waves"]
            moved_pairs += record["moved"]
        records.append(record)
        previous = (record, positions)
    pairs = max(1, len(paths) - 1)
    if moved_pairs / pairs < MOTION_MIN:
        problems.append("the water moved in only %d of %d frame pairs" % (moved_pairs, pairs))
    return {"frames": records, "movedPairs": moved_pairs, "pairs": pairs, "problems": problems}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("frames")
    parser.add_argument("--glob", default="gate-*.png")
    parser.add_argument("--out")
    args = parser.parse_args(argv)
    paths = sorted(glob.glob(os.path.join(args.frames, args.glob)))
    if len(paths) < 2:
        print("need at least two frames in %s" % args.frames)
        return 2
    result = trace(paths)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump(result, handle, indent=1)
    print("%d frames, water moved in %d of %d pairs, water pixels %d..%d" % (
        len(paths), result["movedPairs"], result["pairs"], min(r["water"] for r in result["frames"]),
        max(r["water"] for r in result["frames"])))
    for problem in result["problems"]:
        print("  FAIL " + problem)
    return 1 if result["problems"] else 0


if __name__ == "__main__":
    sys.exit(main())
