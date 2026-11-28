"""Exhibit-house readability, distinctness and tiling (M26, D-3746). Stdlib only.

  python3 -I tools/zoo-art/house_guards.py export build/zoo-art/house_reptile/ \
      --out test/tests/testdata/zoo/sign-truth/zoo.ride.house_reptile.json

Every theme is the aquarium's 3 x 3 shell (models/house_parts.py), packaged the aquarium's way: three previews, then
nine tile slices per view, anchored on the centre tile's top corner (zoo_common.building_slots), then the theme's
display-kind icons in theme order (D-3732). So the measurements are the aquarium guards' (aquarium_guards.py), read on
the committed, quantised PNGs of each theme object, or of its stage while track A's object does not exist yet
(zoo_common.packaged_dir). Where the sign is comes from each whole view's sign-mask render, exported as the theme's
"sign truth".
"""
import argparse
import itertools
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import aquarium_guards as ag  # noqa: E402
import house_parts as hp  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402

# D-3732: the display kinds each theme allows, in the order its window icons follow its building images.
THEME_KINDS = {
    "reptile": ("terrarium", "habitatCase"),
    "bird": ("aviaryRoom", "habitatCase"),
    "nocturnal": ("nocturnalCase", "terrarium"),
    "small_mammal": ("habitatCase", "nocturnalCase"),
    "jungle": ("habitatCase", "terrarium", "aviaryRoom"),
}


def object_id(theme):
    return f"zoo.ride.house_{theme}"


def load(theme, objects=sg.OBJECTS):
    """(dir, object) of a theme's packaged art."""
    folder = zc.packaged_dir(objects, object_id(theme))
    return sg.load_object(os.path.basename(folder), os.path.dirname(folder))


def view_pixels(theme, view, objects=sg.OBJECTS):
    folder, obj = load(theme, objects)
    return ag.view_pixels(folder, obj, view)


def load_truth(theme, truth_dir=sg.SIGN_TRUTH):
    with open(os.path.join(truth_dir, f"{object_id(theme)}.json")) as fh:
        return json.load(fh)


def icon_paths(theme):
    """The theme's window icons, as the packaged image paths that follow its building images."""
    return [f"images/icon_kind_{kind}.png" for kind in THEME_KINDS[theme]]


def close_pairs(ramps, min_gap):
    """[(a, b)] of the named identity ramps closer than `min_gap` degrees of hue, sorted."""
    return [(a, b) for a, b in itertools.combinations(sorted(ramps), 2) if sg.hue_gap(ramps[a], ramps[b]) < min_gap]


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    ex = sub.add_parser("export")
    ex.add_argument("render_dir")
    ex.add_argument("--out", required=True)
    args = ap.parse_args()
    with open(os.path.join(args.render_dir, "manifest.json")) as fh:
        manifest = json.load(fh)
    truth = {"asset": manifest["asset"], "views": ag.sign_truth(args.render_dir, manifest)}
    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as fh:
        json.dump(truth, fh, indent=1, sort_keys=True)
        fh.write("\n")
    print(f"sign truth: {args.out}")


if __name__ == "__main__":
    main()
