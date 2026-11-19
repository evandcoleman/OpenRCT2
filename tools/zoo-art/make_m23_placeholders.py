"""Write the M23a placeholder objects (D-3324): the encounter kiosk "hatch" wall.

M23a is the simulation and content slice of the paid-encounter milestone, so the art it needs is a stand-in, made the way
M21a's was (D-3107): a recoloured copy of an existing zoo sprite with a magenta corner mark, flagged
`"placeholderArt": true` in its JSON, outside the Blender pipeline (not in zoo_common.ASSET_IDS, so the art guards
leave it alone). M23b replaces the files with the real booth render under the same id; nothing else changes.

The hatch is a fence-class wall (`zooBarrier: fence`, barrier strength 3 like the gate, not a door) tagged
`encounter`; the zoo reads that tag to find the kiosks on a pen's boundary. Idempotent.

    python3 -I tools/zoo-art/make_m23_placeholders.py [data/zoo/objects]
"""

import copy
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

MARK = (255, 0, 255, 255)
MARK_SIZE = 3

HATCH_ID = "zoo.wall.encounter_kiosk"
HATCH_NAME = "Encounter Hatch"
HATCH_DONOR = "zoo.wall.fence_steel"
HATCH_TINT = (214, 160, 70)
HATCH_BARRIER_STRENGTH = 3
HATCH_TAGS = ["encounter"]


def tint_rows(width, height, rows, tint):
    """Colourises by luma, keeps alpha, and stamps the placeholder mark in the top-left corner."""
    out = []
    for y in range(height):
        row = bytearray(rows[y])
        for x in range(width):
            r, g, b, a = row[x * 4:x * 4 + 4]
            if a < zc.ALPHA_OPAQUE_MIN:
                continue
            luma = (r * 299 + g * 587 + b * 114) / 1000 / 255
            scale = 0.45 + 0.85 * luma
            row[x * 4:x * 4 + 3] = bytes(min(255, int(c * scale)) for c in tint)
        out.append(row)
    for y in range(min(MARK_SIZE, height)):
        for x in range(min(MARK_SIZE, width)):
            out[y][x * 4:x * 4 + 4] = bytes(MARK)
    return out


def load(root, object_id):
    with open(os.path.join(root, object_id, "object.json")) as fh:
        return json.load(fh)


def write_hatch(root):
    donor = load(root, HATCH_DONOR)
    properties = copy.deepcopy(donor["properties"])
    for key in ("hasPrimaryColour", "colourSettings", "isDoor"):
        properties.pop(key, None)
    properties.update({"zooBarrier": "fence", "barrierStrength": HATCH_BARRIER_STRENGTH})
    folder = os.path.join(root, HATCH_ID)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    images = []
    for index, entry in enumerate(donor["images"]):
        width, height, rows = zc.read_png(os.path.join(root, HATCH_DONOR, entry["path"]))
        name = f"images/encounter_kiosk_{index:02d}.png"
        zc.write_png(os.path.join(folder, name), width, height, tint_rows(width, height, rows, HATCH_TINT))
        images.append({"path": name, "x": entry["x"], "y": entry["y"]})
    obj = {
        "id": HATCH_ID,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": "scenery_wall",
        "placeholderArt": True,
        "tags": HATCH_TAGS,
        "properties": properties,
        "images": images,
        "strings": {"name": {"en-GB": HATCH_NAME}},
    }
    with open(os.path.join(folder, "object.json"), "w") as fh:
        json.dump(obj, fh, indent=2)
        fh.write("\n")


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    write_hatch(root)
    print("wrote 1 placeholder object")


if __name__ == "__main__":
    main()
