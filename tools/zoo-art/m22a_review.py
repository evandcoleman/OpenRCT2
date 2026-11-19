#!/usr/bin/env python3
"""Review sheets and an offline trace check for the m22a tour (ZOO_UI_SHOWCASE_TOUR=m22a, the zoo carousel). Stdlib only.

    python3 -I tools/zoo-art/m22a_review.py <tour out dir> [--out docs/zoo/screenshots]

Reads <dir>/m22a.json and the game screenshots beside it (paletted PNGs at native pixels) and writes
  m22a-new-ride-family.png     the build window's Family rides tab, as captured
  m22a-carousel-rotations.png  the carousel cut from the four zoom-0 rotation stills, side by side
  m22a-carousel-zooms.png      rotation 0 at zoom 0, 1 and 2
  m22a-carousel-frames.png     every Nth consecutive frame of the turning carousel, rotations 0 and 2
  m22a-carousel-art.png        the committed art as the engine composes it, no game needed: the structure with all
                               eight rider pairs aboard at several rotation offsets
  m22a-ground-slots.png        the g1 ground slots: mulch floors, rope fences, entrance and exit (back + front) per view
Every crop is native pixels, enlarged by pixel replication only. It re-checks the trace on its own (exit 1 on a
violation): a visible guest moves at most a walking step a tick; a guest is hidden exactly while aboard (riding, or
waiting to step off); the carousel paints one rider per hidden guest; its animation frame advances by at most one step
a tick, bar the departure restart from the rest frame (D-3220). And it checks every zoom-0 capture absolutely: the
structure image MerryGoRound.cpp names for that tick's frame and the view's rotation, from the committed object,
placed at its paint anchor (the centre tile's top corner, 7 up), matches the screenshot better than any other frame.
"""
import argparse
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, ".."))
OBJECT_DIR = os.path.join(HERE, "..", "..", "data", "zoo", "objects", "zoo.ride.carousel")
SCALE = 3
BOX = (200, 170)          # native px around the carousel's centre
FRAME_BOX = (120, 96)
GAP = 4
BACKGROUND = b"\x20\x20\x20\xff"
FRAME_EVERY = 4           # every Nth captured frame on the sheet
MAX_GUEST_STEP = 4
STATE_ON_RIDE, STATE_LEAVING, SUB_LEAVE_VEHICLE = 3, 4, 7   # PeepState, PeepRideSubState
FRAMES, REST_FRAME = 128, 126
ANCHOR_ABOVE_CENTRE = 16 + 7    # the tile's top vertex is 16 px over its centre; the structure is painted 7 up
DRAW_LAG = 3              # ticks: how far back the drawn frame may be (see capture_problems)
MIN_MATCH = 0.5           # of the structure's opaque pixels, how many the screenshot must show unchanged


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


def trace_problems(trace):
    out = []
    last = None
    for row in trace:
        hidden = 0
        for i, (x, y, z, is_hidden, state, sub) in enumerate(row["guests"]):
            aboard = state == STATE_ON_RIDE or (state == STATE_LEAVING and sub == SUB_LEAVE_VEHICLE)
            if bool(is_hidden) != aboard:
                out.append(f"tick {row['tick']}: guest {i} hidden={is_hidden} in state {state}/{sub}")
            hidden += is_hidden
            if last is not None and not is_hidden and not last["guests"][i][3]:
                lx, ly, lz = last["guests"][i][:3]
                dt = row["tick"] - last["tick"]
                if max(abs(x - lx), abs(y - ly), abs(z - lz)) > MAX_GUEST_STEP * dt:
                    out.append(f"tick {row['tick']}: guest {i} jumped from {lx, ly, lz} to {x, y, z}")
        if row["frame"] >= 0:
            if row["ridersAboard"] != hidden:
                out.append(f"tick {row['tick']}: {row['ridersAboard']} riders painted for {hidden} hidden guests")
            if last is not None and last["frame"] >= 0:
                advance = (row["frame"] - last["frame"]) % FRAMES
                restart = last["frame"] == REST_FRAME and row["frame"] == 0
                if advance > (row["tick"] - last["tick"]) and not restart:
                    out.append(f"tick {row['tick']}: frame {last['frame']} -> {row['frame']}")
        last = row
    return out


def structure_images():
    with open(os.path.join(OBJECT_DIR, "object.json")) as fh:
        images = json.load(fh)["images"]
    out = []
    for k in range(zc.CAROUSEL_ROTATION_FRAMES):
        entry = images[zc.FLATRIDE_PREVIEW_SLOTS + k]
        w, h, rows = zc.read_png(os.path.join(OBJECT_DIR, entry["path"]))
        out.append({(entry["x"] + x, entry["y"] + y): tuple(rows[y][x * 4:x * 4 + 3])
                    for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN})
    return out


def match(shot, image, ax, ay):
    width, height, rows = shot
    hits = sum(1 for (x, y), rgb in image.items()
               if 0 <= ax + x < width and 0 <= ay + y < height
               and tuple(rows[ay + y][(ax + x) * 4:(ax + x) * 4 + 3]) == rgb)
    return hits / len(image)


ART_OFFSETS = (0, 8, 16, 24, 40, 56)
ART_CELL = (150, 150)
ART_ANCHOR = (75, 92)


def object_image(images, slot):
    entry = images[slot]
    w, h, rows = zc.read_png(os.path.join(OBJECT_DIR, entry["path"]))
    return {(entry["x"] + x, entry["y"] + y): bytes(rows[y][x * 4:x * 4 + 4])
            for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}


def compose(layers, box=ART_CELL, anchor=ART_ANCHOR):
    w, h = box
    canvas = [bytearray(BACKGROUND * w) for _ in range(h)]
    for pixels in layers:
        for (x, y), px in pixels.items():
            cx, cy = anchor[0] + x, anchor[1] + y
            if 0 <= cx < w and 0 <= cy < h:
                canvas[cy][cx * 4:cx * 4 + 4] = px
    return w, h, canvas


def art_cells():
    """The carousel as MerryGoRound.cpp draws it with 16 riders, then the g1 ground slots as Paint.Entrance draws them."""
    import g1_open
    with open(os.path.join(OBJECT_DIR, "object.json")) as fh:
        images = json.load(fh)["images"]
    cells = []
    for r in ART_OFFSETS:
        layers = [object_image(images, zc.FLATRIDE_PREVIEW_SLOTS + (r & 31))]
        for offset in zc.CAROUSEL_RIDER_OFFSETS:
            k = zc.carousel_rider_frame(r, offset)
            if k is not None:
                layers.append(object_image(images, zc.FLATRIDE_PREVIEW_SLOTS + zc.CAROUSEL_ROTATION_FRAMES + k))
        cells.append(compose(layers))
    gfx = g1_open.default_set()

    def g1(slot):
        return {xy: bytes(px) for xy, px in gfx.g1_pixels(slot).items()}

    small, anchor = (72, 104), (36, 66)
    cells += [compose([g1(22134 + i)], small, anchor) for i in range(4)]
    cells += [compose([g1(22138 + i)], small, anchor) for i in range(4)]
    cells += [compose([g1(22664 + d), g1(22668 + d)], small, anchor) for d in range(4)]
    cells += [compose([g1(22672 + d), g1(22676 + d)], small, anchor) for d in range(4)]
    return cells


def capture_problems(directory, captures, trace):
    """Each zoom-0 capture shows a structure frame MerryGoRound.cpp names, at its anchor, best of all 32.

    A screenshot saves the last frame drawn, which the game drew before this tick's update, and the game may run more
    than one tick between draws: the frame shown is the one for the carousel as the trace recorded it on one of the
    DRAW_LAG ticks before the capture."""
    images = structure_images()
    frame_at = {row["tick"]: row["frame"] for row in trace}
    out = []
    for c in captures:
        drawn = {frame_at[t] for t in range(c["tick"] - DRAW_LAG, c["tick"]) if frame_at.get(t, -1) >= 0}
        if c["zoom"] != 0 or not drawn:
            continue
        # vehicle orientation 0: the 3x3 is built in direction 0
        expected = {((f + c["rotation"] * 32) % FRAMES) & 31 for f in drawn}
        shot = zc.read_png(os.path.join(directory, c["file"]))
        ax, ay = c["centre"][0], c["centre"][1] - ANCHOR_ABOVE_CENTRE
        scores = [match(shot, img, ax, ay) for img in images]
        best = max(range(len(scores)), key=lambda k: scores[k])
        if best not in expected or scores[best] < MIN_MATCH:
            out.append(f"{c['file']}: best frame {best} at {scores[best]:.2f}, the sim drew {sorted(expected)}")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("dir")
    ap.add_argument("--out", default=os.path.join(HERE, "..", "..", "docs", "zoo", "screenshots"))
    args = ap.parse_args()
    with open(os.path.join(args.dir, "m22a.json")) as fh:
        tour = json.load(fh)
    captures = tour["captures"]
    problems = trace_problems(tour["trace"])
    missing = [c["file"] for c in captures if not os.path.exists(os.path.join(args.dir, c["file"]))]
    problems += [f"missing capture {m}" for m in missing]
    gallery = {(c["rotation"], c["zoom"]): c for c in captures if c["file"].startswith("gallery/")}
    if sorted(gallery) != [(r, z) for r in range(4) for z in range(3)]:
        problems.append(f"the gallery covers {sorted(gallery)}")
    if not missing:
        problems += capture_problems(args.dir, captures, tour["trace"])
    for p in problems:
        print(p)
    if problems:
        print(f"{len(problems)} problem(s)")
        sys.exit(1)

    os.makedirs(args.out, exist_ok=True)
    shutil.copyfile(os.path.join(args.dir, "m22a-new-ride-family.png"), os.path.join(args.out, "m22a-new-ride-family.png"))

    def cell(c, box=BOX):
        return crop(os.path.join(args.dir, c["file"]), c["centre"][0], c["centre"][1] - 12, box)

    sheet([cell(gallery[(r, 0)]) for r in range(4)], os.path.join(args.out, "m22a-carousel-rotations.png"))
    sheet([cell(gallery[(0, z)]) for z in range(3)], os.path.join(args.out, "m22a-carousel-zooms.png"))
    frames = [c for c in captures if c["file"].startswith("frames/")]
    picked = [c for i, c in enumerate(frames) if i % FRAME_EVERY == 0]
    sheet([cell(c, FRAME_BOX) for c in picked], os.path.join(args.out, "m22a-carousel-frames.png"))
    cells = art_cells()
    sheet(cells[:len(ART_OFFSETS)], os.path.join(args.out, "m22a-carousel-art.png"))
    sheet(cells[len(ART_OFFSETS):], os.path.join(args.out, "m22a-ground-slots.png"))
    print(f"m22a review: OK ({len(tour['trace'])} ticks, {len(captures)} captures)")


if __name__ == "__main__":
    main()
