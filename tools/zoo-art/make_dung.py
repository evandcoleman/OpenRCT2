"""Add a dung-pile sprite to each packaged animal object (M5, D-1408).

Run after package_parkobj.py, which rewrites the image list: appends `images/<asset>_dung.png` as the
object's last image and records its index as `properties.dungImage`. The pile is drawn from a small
hand-made mask (no render), sized per species, and snapped to the game palette. Idempotent.

    python3 -I tools/zoo-art/make_dung.py data/zoo/objects/zoo.animal.capybara [...]
"""

import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

# '.' clear, 'o' outline, 'b' body, 'h' highlight. The bottom row sits on the ground point.
MASKS = {  # sized to the D-1601 species scales (guest = 18 px), with 3x2 as the smallest pile that still reads
    1: (".o.",
        "obo"),
    2: (".oo.",
        "obho",
        "oooo"),
    3: ("..oo.",
        ".obho",
        "obbbo",
        "ooooo"),
}
COLOURS = {"o": (58, 38, 20), "b": (104, 70, 38), "h": (150, 112, 64)}
PILE_SIZE = {"capybara": 2, "flamingo": 1, "giant_tortoise": 2, "meerkat": 1, "zebra": 3, "ring_tailed_lemur": 1,
             "red_panda": 1, "giraffe": 3,
             "red_kangaroo": 2, "lion": 3,
             "elephant": 3, "gorilla": 2, "white_rhino": 3, "tiger": 3, "polar_bear": 3, "hippo": 3, "nile_crocodile": 2}


def draw(mask: tuple) -> tuple:
    rows = []
    for line in mask:
        row = bytearray()
        for ch in line:
            row += bytes((*zp.nearest_rgb(COLOURS[ch]), 255)) if ch in COLOURS else bytes(4)
        rows.append(bytes(row))
    return len(mask[0]), len(mask), rows


def write_pile(object_dir: str, asset: str) -> dict:
    """Draws the species' pile into `object_dir`/images and returns its image entry."""
    width, height, rows = draw(MASKS[PILE_SIZE.get(asset, 2)])
    name = f"images/{asset}_dung.png"
    zc.write_png(os.path.join(object_dir, name), width, height, rows)
    return {"path": name, "x": -(width // 2), "y": -(height - 1)}


def add_dung(object_dir: str) -> None:
    """The pile keeps its slot when the packager already placed it (D-3610: a species with animations appended after
    the pile); otherwise it is appended as the last image."""
    path = os.path.join(object_dir, "object.json")
    obj = json.load(open(path))
    asset = obj["id"].split(".")[-1]
    entry = write_pile(object_dir, asset)
    images = list(obj["images"])
    slot = next((i for i, e in enumerate(images) if e.get("path") == entry["path"]), None)
    if slot is None:
        images.append(entry)
        slot = len(images) - 1
    else:
        images[slot] = {**entry, **{k: v for k, v in images[slot].items() if k == "zoom"}}
    obj["images"] = images
    obj["properties"]["dungImage"] = slot
    with open(path, "w") as fh:
        fh.write(json.dumps(obj, indent=2) + "\n")
    print(f"dung image {slot} -> {object_dir}")


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("objects", nargs="+")
    for object_dir in ap.parse_args().objects:
        add_dung(object_dir)


if __name__ == "__main__":
    main()
