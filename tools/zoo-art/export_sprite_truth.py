"""Export per-image geometry ground truth for the in-engine sprite anchor test (PLAN 5.4 #2).

  python3 -I tools/zoo-art/export_sprite_truth.py build/zoo-art/<asset>/manifest.json --out <truth.json>

The truth comes from the model geometry recorded in the render manifest, never from pixels, so
`test/tests/zoo/ZooSpriteAnchorTests.cpp` can compare what the engine draws (packaged image + offsets)
against it. Images are listed in packaged table order (adult animations, then any `juvenile_<anim>` set; each
frame-major, direction-minor; an animation appended after the dung pile last, D-3610). When an animation is appended,
every image also carries `index`, its packaged table index (one past the dung pile for the appended ones). Coordinates are
screen px relative to the entity position (the anchor), view rotation 0:
  bbox     [x0, y0, x1, y1]  analytic projection of every model vertex (continuous, exclusive max)
  contacts [[x, y], ...]     projected ground-contact vertices (z = 0)
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402


def round2(value: float) -> float:
    return round(value, 2)


def image_truth(img: dict, waterline: set) -> dict:
    geo = img["geometry"]
    contacts = [[round2(c) for c in zc.project(x, y, 0.0)] for x, y in geo.get("contactsWorld", [])]
    truth = {
        "anim": img["anim"],
        "frame": img["frame"],
        "dir": img["dir"],
        "bbox": [round2(v) for v in geo["bboxRel"]],
        "contacts": contacts,
    }
    if img["anim"] in waterline:
        # A swim frame (M21b): cut at the water surface, its lowest point is z = 0 (the entity's z when it swims)
        truth["waterline"] = True
        truth["zMin"] = round2(geo["zMin"])
    return truth


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("manifest")
    parser.add_argument("--out", required=True)
    args = parser.parse_args()

    with open(args.manifest) as fh:
        manifest = json.load(fh)
    truth = {
        "asset": manifest["asset"],
        "footprintTiles": manifest["footprintTiles"],
        "images": [image_truth(img, set(manifest.get("waterline", []))) for img in zc.ordered_manifest_images(manifest)],
    }
    if manifest.get("appended"):
        # D-3610: past the dung pile an image's table index is not its place in this list, so every image says it
        for entry, index in zip(truth["images"], zc.packaged_indices(manifest)):
            entry["index"] = index
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w") as fh:
        fh.write(json.dumps(truth, indent=1, sort_keys=True) + "\n")
    print(f"sprite truth: {len(truth['images'])} images -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
