#!/usr/bin/env python3
"""Review sheets and an offline trace check for the m21c tour (ZOO_UI_SHOWCASE_TOUR=m21c, walk-through aviary). Stdlib only.

    python3 -I tools/zoo-art/m21c_review.py <tour out dir> [--out docs/zoo/screenshots]

Reads <dir>/m21c.json and the game screenshots beside it (paletted PNGs at native pixels) and writes
  m21c-aviary-rotations.png   the aviary cut from the four rotation stills, side by side
  m21c-<who>-frames.png       every Nth captured frame of the macaw's flight, the guest's walk and the escape, a window
                              around the actor, in order
Every crop is native pixels, enlarged SCALE x by pixel replication only (no filtering). It also re-checks the trace on
its own (exit 1 on a violation), absolutely and for continuity: drawn every sample and never hidden then drawn; a flier
in the air is on its flight plan, under its ceiling, in the fly animation, with its shadow at (x, y, ground); a bird
that is not flying is on the ground or a perch top, never in the fly animation, never shadowed; a walker is on the
ground; the step per game tick is bounded; a bird moves on foot only in the walk pose; a guest never changes height by
more than a unit or two; the guest passes the west door then the east door; the escapee leaves through the gap tile.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402

SCALE = 3
STILL_BOX = (420, 240)  # native px around the aviary's centre in a rotation still
FRAME_BOX = (120, 96)  # native px around the actor in a frame
FRAME_ABOVE = 64  # of FRAME_BOX's height, how much lies above the actor's anchor
GAP = 4  # px between cells, before scaling
BACKGROUND = b"\x20\x20\x20\xff"
MAX_SHEET_CELLS = 14
ANIM_WALK, ANIM_FLY = 0, 4  # Zoo::AnimalAnimation
STATE_FLYING = 10  # Zoo::AnimalState
MAX_BIRD_STEP = 4  # |dx| + |dy| per game tick: the fastest gait of either bird, with a flier's two axes
MAX_FLIGHT_Z_STEP = 8  # Zoo::kMaxFlightZStep
MAX_GUEST_STEP = 6
MAX_GUEST_Z_STEP = 2
AVIARY_CEILING_RISE = 12 * 8  # Zoo::kAviaryCeilingRise: 12 land steps
WEST_DOOR, EAST_DOOR, GAP_TILE = (19, 22), (26, 22), (23, 20)
BIRDS = ("macaw", "escapee")
SHADOW_HALF = (5, 2)  # the 11 x 5 px shadow image, about the shadow's screen point
MIN_SHADOW_PIXELS = 20  # darkened px a flight frame must show under the bird at best: the net hides most frames' shadow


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


def bird_problems(s, last):
    where = f"{s['who']} tick {s['gameTick']}"
    out = []
    z, ground = s["z"], s["ground"]
    flying = s["state"] == STATE_FLYING
    if flying:
        if s["anim"] != ANIM_FLY:
            out.append(f"{where}: flying without the fly animation")
        if s.get("planZ") != z:
            out.append(f"{where}: z {z} is off the flight plan {s.get('planZ')}")
        if z > s.get("limitZ", z):
            out.append(f"{where}: above the ceiling")
        if z > ground + AVIARY_CEILING_RISE:
            out.append(f"{where}: above the net")
    else:
        if s["anim"] == ANIM_FLY:
            out.append(f"{where}: the fly animation while not flying")
        if z != ground and z != s.get("perchTop"):
            out.append(f"{where}: z {z} is neither the ground {ground} nor a perch top {s.get('perchTop')}")
    in_air = flying and z > ground
    if in_air != (s.get("shadow") is not None):
        out.append(f"{where}: shadow {s.get('shadow')} with the bird {'in the air' if in_air else 'not in the air'}")
    if in_air and s.get("shadow") is not None and s["shadow"] != [s["x"], s["y"], ground]:
        out.append(f"{where}: shadow {s['shadow']} is not under ({s['x']}, {s['y']}) at the ground {ground}")
    if last is not None:
        dt = s["gameTick"] - last["gameTick"]
        step = abs(s["x"] - last["x"]) + abs(s["y"] - last["y"])
        rise = abs(z - last["z"])
        if dt <= 0 or step > MAX_BIRD_STEP * dt:
            out.append(f"{where}: {step} units in {dt} ticks")
        if rise > MAX_FLIGHT_Z_STEP * dt:
            out.append(f"{where}: height changed by {rise}")
        if not flying and not last["flying"] and rise:
            out.append(f"{where}: height changed by {rise} without flying")
        if not flying and not last["flying"] and step > 0 and s["anim"] != ANIM_WALK:
            out.append(f"{where}: moves {step} units in standing pose {s['anim']}")
    return out


def guest_problems(s, last):
    where = f"{s['who']} tick {s['gameTick']}"
    out = []
    if s["z"] != s["ground"]:
        out.append(f"{where}: z {s['z']} is not the path's {s['ground']}")
    if last is not None:
        dt = s["gameTick"] - last["gameTick"]
        step = abs(s["x"] - last["x"]) + abs(s["y"] - last["y"])
        if dt <= 0 or step > MAX_GUEST_STEP * dt:
            out.append(f"{where}: {step} units in {dt} ticks")
        if abs(s["z"] - last["z"]) > MAX_GUEST_Z_STEP * dt:
            out.append(f"{where}: height changed by {abs(s['z'] - last['z'])}")
    return out


def trace_problems(trace):
    problems, last = [], {}
    for s in trace:
        who = s["who"]
        where = f"{who} tick {s['gameTick']}"
        if not s["visible"]:
            problems.append(f"{where}: not drawn")
        previous = last.get(who)
        if previous is not None and not previous["visible"] and s["visible"]:
            problems.append(f"{where}: hidden, then drawn again")
        problems += (guest_problems if who == "guest" else bird_problems)(s, previous)
        last[who] = s
    tiles = {who: [(s["tileX"], s["tileY"]) for s in trace if s["who"] == who] for who in {s["who"] for s in trace}}
    guest = tiles.get("guest", [])
    if WEST_DOOR not in guest or EAST_DOOR not in guest or guest.index(WEST_DOOR) > guest.index(EAST_DOOR):
        problems.append("guest: did not pass the west door and then the east door")
    if GAP_TILE not in tiles.get("escapee", []):
        problems.append(f"escapee: did not leave through the gap tile {GAP_TILE}")
    if not any(s["state"] == STATE_FLYING for s in trace if s["who"] == "macaw"):
        problems.append("macaw: never flew")
    return problems


def shadow_pixels(tour_dir, trace, shift=(0, 0)):
    """Most px darkened inside the shadow's window, over the macaw's flying frames, against the frame after it lands.

    A flier's shadow is a flat image at the ground under it, seen through the net; the trace says where it must be, the
    pixels say whether it was drawn (sorted over the ground, not under it). `shift` moves the window, to probe the check.
    """
    frames = [s for s in trace if s["who"] == "macaw" and s["file"] and "screen" in s]
    landed = [s for s in frames if s["state"] != STATE_FLYING]
    if not landed:
        return 0
    width, _, base = zc.read_png(os.path.join(tour_dir, landed[-1]["file"]))
    best = 0
    for s in (f for f in frames if f["state"] == STATE_FLYING and f["z"] > f["ground"]):
        _, _, rows = zc.read_png(os.path.join(tour_dir, s["file"]))
        cx = s["screen"][0] + shift[0]
        cy = s["screen"][1] + s["z"] - s["ground"] + shift[1]
        dark = sum(
            1 for y in range(cy - SHADOW_HALF[1], cy + SHADOW_HALF[1] + 1) for x in range(cx - SHADOW_HALF[0], cx + SHADOW_HALF[0] + 1)
            if 0 <= x < width and sum(rows[y][x * 4:x * 4 + 3]) < sum(base[y][x * 4:x * 4 + 3]))
        best = max(best, dark)
    return best


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("tour_dir")
    ap.add_argument("--probe-shift", type=int, nargs=2, default=(0, 0), metavar=("DX", "DY"),
                    help="move the shadow window by DX, DY px: the check must then fail (a probe of the check itself)")
    ap.add_argument("--out", default=os.path.join(HERE, "..", "..", "docs", "zoo", "screenshots"))
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.tour_dir, "m21c.json")) as fh:
        run = json.load(fh)
    problems = trace_problems(run["trace"]) + [f"tour: {v}" for v in run["violations"]]
    dark = shadow_pixels(args.tour_dir, run["trace"], tuple(args.probe_shift))
    print(f"shadow: {dark} darkened px in the shadow window at best (needs {MIN_SHADOW_PIXELS})")
    if dark < MIN_SHADOW_PIXELS:
        problems.append(f"macaw: its shadow is not drawn under it ({dark} darkened px, needs {MIN_SHADOW_PIXELS})")
    stills = sorted((s for s in run["stills"] if s["file"].startswith("aviary-r")), key=lambda s: s["rotation"])
    cells = [crop(os.path.join(args.tour_dir, s["file"]), *s["centre"], STILL_BOX, STILL_BOX[1] // 2)
             for s in stills if "centre" in s]
    if cells:
        sheet(cells, os.path.join(args.out, "m21c-aviary-rotations.png"))
    for who in ("macaw", "guest", "escapee"):
        frames = [s for s in run["trace"] if s["who"] == who and s["file"] and "screen" in s]
        stride = max(1, len(frames) // MAX_SHEET_CELLS)
        cells = [crop(os.path.join(args.tour_dir, s["file"]), *s["screen"], FRAME_BOX, FRAME_ABOVE)
                 for s in frames[::stride]]
        if cells:
            sheet(cells[:MAX_SHEET_CELLS], os.path.join(args.out, f"m21c-{who}-frames.png"))
        print(f"{who}: {sum(1 for s in run['trace'] if s['who'] == who)} samples, {len(frames)} frames")
    for p in problems:
        print("FAIL", p)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
