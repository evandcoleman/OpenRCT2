"""Build the procedural placeholder models into art/zoo/<asset>.blend (deterministic).

  /Applications/Blender.app/Contents/MacOS/Blender -b -P tools/zoo-art/build_models.py -- \
      --out art/zoo capybara zookeeper fence_wood
"""
import argparse
import importlib
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("assets", nargs="+")
    args = ap.parse_args(argv)
    for asset in args.assets:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        importlib.import_module(f"models.{asset}").build()
        path = os.path.abspath(os.path.join(args.out, f"{asset}.blend"))
        bpy.ops.wm.save_as_mainfile(filepath=path, compress=True)
        print(f"built {path}")


main()
