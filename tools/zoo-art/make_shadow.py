"""Add a ground-shadow mask to each packaged flier (M21c, D-3127).

Run after make_dung.py, before `zoom_sprites.py package`: for an animal whose `properties.gaits` has `fly`, appends
`images/<asset>_shadow.png` as the object's last image and records its index as `properties.shadowImage`; any other
species is left alone. The engine draws the image under a bird in flight, at the ground z under the bird, through
the darken palette (`FilterPaletteID::paletteDarken1`), so only its shape matters: a flat ellipse, centred on the
ground point, about the bird's body across (not its wingspan, so the shadow reads as a blot, not a second bird).
Idempotent.

    python3 -I tools/zoo-art/make_shadow.py data/zoo/objects/zoo.animal.scarlet_macaw [...]
"""

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

# Half-axes in screen px at zoom 0: the ellipse of a disc on the ground is twice as wide as it is tall.
SHADOW_HALF_WIDTH = {"scarlet_macaw": 5, "kookaburra": 4}
DEFAULT_HALF_WIDTH = 4
SHADOW_RGB = (40, 40, 40)  # any opaque colour: the mask's colours are not drawn


def ellipse(half_width: int) -> tuple:
    """(width, height, rows) of a filled 2:1 ellipse, centre at pixel (half_width, half_height)."""
    half_height = max(1, half_width // 2)
    width, height = 2 * half_width + 1, 2 * half_height + 1
    colour = bytes((*zp.nearest_rgb(SHADOW_RGB), 255))
    rows = []
    for j in range(height):
        row = bytearray()
        for i in range(width):
            dx, dy = (i - half_width) / (half_width + 0.5), (j - half_height) / (half_height + 0.5)
            row += colour if dx * dx + dy * dy <= 1.0 else bytes(4)
        rows.append(bytes(row))
    return width, height, rows


def add_shadow(object_dir: str) -> bool:
    path = os.path.join(object_dir, "object.json")
    with open(path, encoding="utf-8") as handle:
        obj = json.load(handle)
    if "fly" not in obj["properties"].get("gaits", {}):
        return False
    asset = obj["id"].split(".")[-1]
    half_width = SHADOW_HALF_WIDTH.get(asset, DEFAULT_HALF_WIDTH)
    width, height, rows = ellipse(half_width)
    name = f"images/{asset}_shadow.png"
    zc.write_png(os.path.join(object_dir, name), width, height, rows)
    images = [e for e in obj["images"] if e.get("path") != name]
    images.append({"path": name, "x": -half_width, "y": -(height // 2)})
    obj["images"] = images
    obj["properties"]["shadowImage"] = len(images) - 1
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(json.dumps(obj, indent=2) + "\n")
    print(f"shadow image {len(images) - 1} -> {object_dir}")
    return True


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("objects", nargs="+")
    for object_dir in ap.parse_args().objects:
        add_shadow(object_dir)


if __name__ == "__main__":
    main()
