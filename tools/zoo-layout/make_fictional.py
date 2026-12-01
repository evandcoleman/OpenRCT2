#!/usr/bin/env python3
"""Fictional zoo layouts from recipes (M31 S5, D-3809).

    make_fictional.py <recipe.json ...> [out_dir]   one layout per recipe (out_dir: the current directory)
    make_fictional.py --all [out_dir]               every recipe in data/zoo/recipes
    make_fictional.py --fixtures                    the test fixtures into test/tests/testdata/zoo/layouts/pack

Each recipe writes <id>.json and <id>-height.png. The output depends only on the recipe (no hash seed, clock or set order).
"""
import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from fictional import layout, recipe  # noqa: E402
from fictional.placement import LayoutProblem  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
RECIPES = os.path.join(ROOT, "data", "zoo", "recipes")
FIXTURES = os.path.join(HERE, "tests", "fixtures", "recipes")
FIXTURE_OUT = os.path.join(ROOT, "test", "tests", "testdata", "zoo", "layouts", "pack")


def recipe_paths(args):
    """(recipe paths, out dir) from the command line."""
    if args[:1] == ["--fixtures"]:
        return sorted(glob.glob(os.path.join(FIXTURES, "*.json"))), FIXTURE_OUT
    if args[:1] == ["--all"]:
        return sorted(glob.glob(os.path.join(RECIPES, "*.json"))), (args[1] if len(args) > 1 else ".")
    paths = [a for a in args if a.endswith(".json")]
    rest = [a for a in args if not a.endswith(".json")]
    if not paths or len(rest) > 1:
        raise SystemExit(__doc__)
    return paths, (rest[0] if rest else ".")


def main(args):
    paths, out = recipe_paths(args)
    os.makedirs(out, exist_ok=True)
    failed = 0
    for path in paths:
        try:
            r = recipe.load(path, winnable=not os.path.abspath(path).startswith(FIXTURES))  # fixtures probe the generator
            for name, data in layout.files(r).items():
                with open(os.path.join(out, name), "wb") as f:
                    f.write(data)
            print(f"{r.id}: wrote {r.id}.json")
        except (recipe.RecipeError, LayoutProblem) as e:
            failed += 1
            print(f"{os.path.basename(path)}: {e}", file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
