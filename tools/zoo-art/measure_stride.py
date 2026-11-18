"""Measure each animal's walk stride from its rig: how far the planted foot moves per walk frame (M17, D-2705).

The walk cycle swings the legs about the hips. A foot on the ground moves backward relative to the body; for the
feet not to slide, the body has to advance by that same distance. Summed over the cycle, that is the stride: the
world units an animal covers per walk cycle. The engine advances the walk frame by distance (one frame per
stride / frames units), so this number is what keeps the hooves planted.

Runs inside Blender (stdlib + bpy), builds each model from tools/zoo-art/models, poses every walk frame, and takes
the lowest point of each leg (its foot) in authored units, scaled by the sprite's modelScale (1 world unit = 1 authored unit at
scale 1).

  /Applications/Blender.app/Contents/MacOS/Blender -b -P tools/zoo-art/measure_stride.py -- \
      zebra meerkat capybara flamingo giant_tortoise [--json out.json]
"""
import argparse
import importlib
import json
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ART = os.path.join(HERE, "..", "..", "art", "zoo")
AUTHORED_PER_BU = 32.0  # model_root scales authored units to Blender units (1 BU = 1 tile)


def leg_roots(objs):
    return [o for o in objs.values() if o.name.startswith("leg_") and o.type == "EMPTY"]


def lowest_point(leg):
    """(x, z) in authored units of the lowest vertex under `leg`, averaged in x over the vertices at that z."""
    depsgraph = bpy.context.evaluated_depsgraph_get()
    points = []
    for child in leg.children_recursive:
        if child.type != "MESH":
            continue
        evaluated = child.evaluated_get(depsgraph)
        world = evaluated.matrix_world
        points.extend(world @ v.co for v in evaluated.data.vertices)
    low = min(p.z for p in points)
    near = [p for p in points if p.z <= low + 1e-4]
    return (sum(p.x for p in near) / len(near) * AUTHORED_PER_BU, low * AUTHORED_PER_BU)


def measure(asset):
    spec = json.load(open(os.path.join(ART, f"{asset}.sprite.json")))
    frames = spec["animations"]["walk"]["frames"]
    scale = spec.get("modelScale", 1.0)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    module = importlib.import_module(f"models.{asset}")
    module.build()
    objs = {o.name: o for o in bpy.data.objects}
    legs = leg_roots(objs)
    samples = []
    for frame in range(frames):
        module.pose(objs, "walk", frame, frames)
        bpy.context.view_layer.update()
        samples.append({leg.name: lowest_point(leg) for leg in legs})
    per_frame = []
    for frame in range(frames):
        a, b = samples[frame], samples[(frame + 1) % frames]
        # The legs only pitch (no lift), so the planted pair is the one sweeping backward: the model faces -x, so a
        # foot on the ground moves toward +x relative to the body, by as much as the body has to advance.
        per_frame.append(max(b[name][0] - a[name][0] for name in a) * scale)
    return {"asset": asset, "frames": frames, "modelScale": scale,
            "perFrame": [round(d, 3) for d in per_frame], "stride": round(sum(per_frame), 2)}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("assets", nargs="+")
    ap.add_argument("--json")
    args = ap.parse_args(argv)
    results = [measure(asset) for asset in args.assets]
    for r in results:
        print(f"stride {r['asset']}: {r['stride']} units per {r['frames']} frames; per frame {r['perFrame']}")
    if args.json:
        with open(args.json, "w") as fh:
            json.dump(results, fh, indent=2)
            fh.write("\n")


main()
