"""Write the donation-box footpath addition object (M6, D-1507).

The box is drawn, not rendered: a small wooden box on a post, built from an isometric cube mask and snapped
to the game palette. It paints with the lamp draw type (`renderAs: lamp`), whose paint code
(Paint.PathAddition.cpp, GetFootpathLampImage) reads `image + edge(1..4) + (broken ? 4 : 0)`, so the object
carries 9 images: 0 the picker preview, 1-4 the NE/SE/SW/NW posts, 5-8 their broken variants. A box aligned
to the tile axes looks the same from every edge, so the four posts share one sprite. Idempotent.

    python3 -I tools/zoo-art/make_donation_box.py data/zoo/objects/zoo.footpath_addition.donation_box
"""

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

OBJECT_ID = "zoo.footpath_addition.donation_box"
EDGES = ("ne", "se", "sw", "nw")
LAMP_IMAGE_COUNT = 1 + 2 * len(EDGES)  # preview + intact + broken, per GetFootpathLampImage

HALF = 4  # the lid diamond is 2*HALF+1 wide and HALF+1 high (2:1 isometric)
BOX_HEIGHT = 6
POST_HEIGHT = 8
PREVIEW_SCALE = 2
# Paint.PathAddition.cpp draws the preview at the window centre minus (22, 24), plus the image offset.
PREVIEW_CENTRE = (22, 24)

COLOURS = {
    "outline": (44, 30, 16),
    "lid": (176, 132, 72),
    "left": (136, 96, 52),
    "right": (100, 68, 36),
    "slot": (24, 20, 16),
    "coin": (232, 192, 48),
    "post": (92, 64, 36),
    "dent": (70, 48, 26),
}


def in_diamond(x: int, y: int, top: int) -> bool:
    """Inside the lid diamond whose top vertex is at row `top` (centre column HALF)."""
    row = y - top
    if row < 0 or row > HALF:
        return False
    half_span = 2 * min(row, HALF - row)
    return abs(x - HALF) <= half_span


def classify(x: int, y: int, broken: bool) -> str | None:
    width = 2 * HALF + 1
    if not 0 <= x < width:
        return None
    if in_diamond(x, y, 0):
        if y == HALF // 2 and abs(x - HALF) <= 1:
            return "dent" if broken else "slot"
        return "dent" if broken and x < HALF else "lid"
    if any(in_diamond(x, y, d) for d in range(1, BOX_HEIGHT + 1)):
        if x == HALF:
            return "outline"
        if x == 2 and y == HALF + 2 and not broken:
            return "coin"
        return "left" if x < HALF else "right"
    box_bottom = HALF + BOX_HEIGHT
    if box_bottom < y <= box_bottom + POST_HEIGHT and abs(x - HALF) <= 1:
        return "post"
    return None


def draw(broken: bool, scale: int = 1) -> tuple:
    width, height = 2 * HALF + 1, HALF + BOX_HEIGHT + POST_HEIGHT + 1
    cells = [[classify(x, y, broken) for x in range(width)] for y in range(height)]

    def solid(x, y):
        return 0 <= x < width and 0 <= y < height and cells[y][x] is not None

    rows = []
    for y in range(height):
        row = bytearray()
        for x in range(width):
            kind = cells[y][x]
            edge = kind is not None and not all(solid(x + dx, y + dy) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            colour = COLOURS["outline"] if edge and kind not in ("slot", "coin") else COLOURS.get(kind)
            pixel = bytes((*zp.nearest_rgb(colour), 255)) if colour else bytes(4)
            row += pixel * scale
        rows.extend([bytes(row)] * scale)
    return width * scale, height * scale, rows


def write_object(object_dir: str) -> None:
    images_dir = os.path.join(object_dir, "images")
    os.makedirs(images_dir, exist_ok=True)

    width, height, rows = draw(broken=False, scale=PREVIEW_SCALE)
    zc.write_png(os.path.join(images_dir, "donation_box_preview.png"), width, height, rows)
    images = [{"path": "images/donation_box_preview.png", "x": PREVIEW_CENTRE[0] - width // 2,
               "y": PREVIEW_CENTRE[1] - height // 2}]
    for broken in (False, True):
        width, height, rows = draw(broken)
        name = f"images/donation_box{'_broken' if broken else ''}.png"
        zc.write_png(os.path.join(object_dir, name), width, height, rows)
        # the post foot (bottom row, centre column) sits on the paint anchor
        images += [{"path": name, "x": -(width // 2), "y": -(height - 1)} for _ in EDGES]
    assert len(images) == LAMP_IMAGE_COUNT

    obj = {
        "id": OBJECT_ID,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": "footpath_item",
        "properties": {
            "renderAs": "lamp",
            "cursor": "CURSOR_LAMPPOST_DOWN",
            "price": 30,
            "isDonationBox": True,
            "isAllowedOnQueue": False,
            "isAllowedOnSlope": True,
        },
        "images": images,
        "strings": {"name": {"en-GB": "Donation Box"}},
    }
    with open(os.path.join(object_dir, "object.json"), "w") as fh:
        fh.write(json.dumps(obj, indent=2) + "\n")
    print(f"donation box: {len(images)} images -> {object_dir}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("object_dir")
    write_object(ap.parse_args().object_dir)


if __name__ == "__main__":
    main()
