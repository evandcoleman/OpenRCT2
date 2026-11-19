"""Every packaged monorail car frame at native pixels (M22b step 15). Stdlib only.

One row per car and slope group (rank), one column per engine yaw (slopes12 fills yaws 0, 8, 16, 24). Each image is
drawn at its anchor + (x, y) as the engine draws it, over the rail plane it must sit on: yellow dots along the slot's
truth heading and measured pitch through the anchor (the car's engine path point), and a red anchor pixel. The rear cab
row shows the front cab's frames as the engine indexes them (D-3209).

  python3 -I tools/zoo-art/vehicle_frame_sheet.py --out docs/zoo/screenshots/m22b-car-frames.png
"""
import argparse
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sprite_sheet as ss  # noqa: E402
import vehicle_guards as vg  # noqa: E402
import vehicle_kind as vk  # noqa: E402
import zoo_common as zc  # noqa: E402

BG = (58, 66, 58)
CELL_BG = (86, 98, 80)
RAIL = (255, 214, 64)
ANCHOR = (255, 48, 48)
LABEL_RGB = (240, 240, 230)
GAP = 2
LABEL_W = 132
RAIL_HALF_LENGTH = 22       # units of rail drawn either side of the anchor
ROW_NAMES = {("slopeFlat", 0): "flat", ("slopes12", 0): "gentle up", ("slopes12", 1): "gentle down",
             ("slopes25", 0): "steep up", ("slopes25", 1): "steep down"}


def car_label(car):
    return "rear" if car.get("reversed") else car["render"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    with open(vg.SPEC) as fh:
        spec = json.load(fh)
    obj = vg.load_object()
    poses = vg.slot_poses()
    images = []   # (row, column, pose, pixels)
    for car_index, car in enumerate(spec["cars"]):
        for index, pose in enumerate(poses):
            entry = obj["images"][vk.PREVIEW_SLOTS + car_index * len(poses) + index]
            row = car_index * len(ROW_NAMES) + list(ROW_NAMES).index((pose.slot.group, pose.slot.rank))
            images.append((row, pose.slot.yaw, pose, vg.image_pixels(vg.OBJECT_DIR, entry)))
    xs = [x for *_r, px in images for x, _y in px]
    ys = [y for *_r, px in images for _x, y in px]
    x0, x1, y0, y1 = min(xs) - 2, max(xs) + 3, min(ys) - 2, max(ys) + 3
    cell_w, cell_h = x1 - x0, y1 - y0
    rows = len(spec["cars"]) * len(ROW_NAMES)
    width = LABEL_W + vk.YAWS * (cell_w + GAP) + GAP
    height = rows * (cell_h + GAP) + GAP
    canvas = [bytearray(bytes(BG) + b"\xff") * width for _ in range(height)]

    def fill(x, y, w, h, rgb):
        for yy in range(max(0, y), min(height, y + h)):
            lo, hi = max(0, x), min(width, x + w)
            if hi > lo:
                canvas[yy][lo * 4:hi * 4] = (bytes(rgb) + b"\xff") * (hi - lo)

    ss.FONT_SCALE = 1
    for r in range(rows):
        car = spec["cars"][r // len(ROW_NAMES)]
        label = f"{car_label(car)} {list(ROW_NAMES.values())[r % len(ROW_NAMES)]}"
        oy = GAP + r * (cell_h + GAP)
        ss.LABEL_RGB = LABEL_RGB
        ss.draw_text(fill, label, 4, oy + cell_h // 2 - 2)
        for c in range(vk.YAWS):
            fill(LABEL_W + GAP + c * (cell_w + GAP), oy, cell_w, cell_h, CELL_BG)
    for row, column, pose, pixels in images:
        ox, oy = LABEL_W + GAP + column * (cell_w + GAP) - x0, GAP + row * (cell_h + GAP) - y0
        for t in range(-RAIL_HALF_LENGTH * 2, RAIL_HALF_LENGTH * 2 + 1):
            if t % 2:
                continue
            sx, sy = zc.project(*vg.pose_point((t / 2, 0.0, vg.mcp.RAIL_Z), pose.heading_deg, pose.pitch_deg))
            fill(ox + math.floor(sx), oy + math.floor(sy), 1, 1, RAIL)
        for (x, y), rgb in pixels.items():
            fill(ox + x, oy + y, 1, 1, rgb)
        fill(ox, oy, 1, 1, ANCHOR)
    zc.write_png(args.out, width, height, canvas)
    print(f"wrote {args.out} ({width}x{height}, {len(images)} frames)")


if __name__ == "__main__":
    main()
