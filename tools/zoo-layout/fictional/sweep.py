#!/usr/bin/env python3
"""Seed sweeps for fictional layouts (M31 S5): every style, a run of seeds, each map size asked for; reports the seeds that
do not lay out and the ones that needed a re-drawn terrain (layout.laid_out).

    python3 -I tools/zoo-layout/fictional/sweep.py [--sizes 64 96] [--seeds 40] [--first 1] [--jobs 8]

Each style is swept with its 64x64 test fixture's recipe (tests/fixtures/recipes/fixture-<style>.json), the seed, size
and level swapped in (the levels taken in turn). Stdlib only.
"""
import argparse
import dataclasses
import os
import sys
from concurrent.futures import ProcessPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from fictional import layout as fl, recipe, terrain as ft  # noqa: E402

RECIPES = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tests", "fixtures", "recipes")
LEVELS = ("empty", "rundown", "working")


def case(style, size, seed):
    base = recipe.load(os.path.join(RECIPES, f"fixture-{style}.json"))
    return dataclasses.replace(base, id=f"sweep-{style}-{size}-{seed}", size=size, seed=seed,
                               level=LEVELS[seed % len(LEVELS)])


def run(args):
    """(style, size, seed, draw or None, problem)."""
    style, size, seed = args
    try:
        _, _, draw = fl.laid_out(case(style, size, seed))
        return style, size, seed, draw, ""
    except ValueError as e:
        return style, size, seed, None, str(e).splitlines()[0][:200]


def sweep(cases, jobs=1):
    if jobs <= 1:
        return [run(c) for c in cases]
    with ProcessPoolExecutor(jobs) as pool:
        return list(pool.map(run, cases))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sizes", type=int, nargs="+", default=[64])
    parser.add_argument("--seeds", type=int, default=40)
    parser.add_argument("--first", type=int, default=1)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = parser.parse_args(argv)
    cases = [(st, sz, sd) for st in ft.STYLES for sz in args.sizes for sd in range(args.first, args.first + args.seeds)]
    results = sweep(cases, args.jobs)
    for style in ft.STYLES:
        mine = [r for r in results if r[0] == style]
        failed = [r for r in mine if r[3] is None]
        redrawn = [r for r in mine if r[3]]
        print(f"{style:13s} built {len(mine) - len(failed)}/{len(mine)}  redrawn {len(redrawn)}"
              + (f"  ({', '.join(f'{r[1]}:{r[2]}' for r in redrawn)})" if redrawn else ""))
        for r in failed:
            print(f"  FAIL {r[1]} seed {r[2]}: {r[4]}")
    return 1 if any(r[3] is None for r in results) else 0


if __name__ == "__main__":
    sys.exit(main())
