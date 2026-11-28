"""Write art/zoo/staged/manifest.json (M26): which packaged images go to which object, in which order, for the art whose
object does not exist yet (zoo_common.merge_target staged it) and for the display icons appended to existing species.
Stdlib only; deterministic.

  python3 -I tools/zoo-art/staged_manifest.py [--objects data/zoo/objects]

For each staged object: its images array, in order (3 previews, 9 tile slices for each of the 4 views, then its
display-kind icons), each PNG under art/zoo/staged/<id>/images/. Wiring it once the object exists: re-run
`tools/zoo-art/make_all.sh <assets>`, which then packages into the object itself, and delete the stage; or by hand,
copy the PNGs into the object's images/ and set its `images` to this array. For each display species: the icon's path
and index (its last image; an M27 display-only species' only image), which `display.icon` names, and for a staged
species the repo-relative file that holds it.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import house_icon_guards as hig  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402


def manifest(objects, staged=zc.STAGED):
    out = {"note": zc.STAGED_NOTE, "staged": {}, "displayIcons": {}}
    if os.path.isdir(staged):
        for object_id in sorted(os.listdir(staged)):
            path = os.path.join(staged, object_id, "object.json")
            if os.path.isfile(path):
                with open(path) as fh:
                    out["staged"][object_id] = json.load(fh)["images"]
    for icon in hig.ALL_ICONS:
        if icon.group != "species":
            continue
        folder, obj = hig.load_target(icon.targets[0], objects)
        images = [e["path"] for e in obj["images"]]
        name = f"images/icon_{icon.name}.png"
        if name in images:
            entry = {"path": name, "index": images.index(name)}
            if obj.get("staged"):  # where the PNG waits (repo-relative) until the species object exists
                entry["file"] = os.path.relpath(os.path.join(folder, name), REPO)
            out["displayIcons"][icon.targets[0]] = entry
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--objects", default=sg.OBJECTS)
    args = ap.parse_args()
    data = manifest(args.objects)
    if not data["staged"]:
        print("staged manifest: nothing staged")
        return
    path = os.path.join(zc.STAGED, "manifest.json")
    with open(path, "w") as fh:
        json.dump(data, fh, indent=1)
        fh.write("\n")
    print(f"staged manifest: {path}")


if __name__ == "__main__":
    main()
