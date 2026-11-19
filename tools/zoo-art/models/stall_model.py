"""Build a stall (M20) in Blender from its parts list in `stall_parts.py`. Each mesh object keeps its tags as custom
properties: `zoo_facade` (the facility door overlay, render_sprites.FACADE_PROP) and `zoo_sign` ("field" or "glyph",
for the sign-truth pass that the readability guard reads)."""
import math

import bpy

from models.blender_helpers import box, material, model_root
from models.stall_parts import COLOURS, STALLS


def _link(obj, name, parent, mat):
    obj.name = name
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _cylinder(part, parent, mat):
    depth = part["z1"] - part["z0"]
    loc = (part["loc"][0], part["loc"][1], part["z0"] + depth / 2.0)
    bpy.ops.mesh.primitive_cone_add(vertices=part["vertices"], radius1=part["radius"], radius2=part["radiusTop"],
                                    depth=depth, location=loc)
    obj = bpy.context.active_object
    # a flat side (not a corner) faces each axis, as the walls do
    obj.rotation_euler = (0.0, 0.0, math.pi / part["vertices"])
    return _link(obj, part["name"], parent, mat)


def _gable(part, parent, mat):
    hx, hy, z0, rise = part["width"] / 2.0, part["length"] / 2.0, part["z0"], part["rise"]
    cx, cy = part["loc"]
    verts = [(cx - hx, cy - hy, z0), (cx + hx, cy - hy, z0), (cx, cy - hy, z0 + rise),
             (cx - hx, cy + hy, z0), (cx + hx, cy + hy, z0), (cx, cy + hy, z0 + rise)]
    faces = [(0, 2, 1), (3, 4, 5), (0, 3, 5, 2), (1, 2, 5, 4), (0, 1, 4, 3)]
    mesh = bpy.data.meshes.new(part["name"])
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(part["name"], mesh)
    bpy.context.scene.collection.objects.link(obj)
    return _link(obj, part["name"], parent, mat)


def build_stall(asset):
    builder = STALLS[asset][0]
    root = model_root()
    materials = {}
    for part in builder():
        colour = part["colour"]
        if colour not in materials:
            materials[colour] = material(f"stall_{colour}", COLOURS[colour])
        mat = materials[colour]
        if part["kind"] == "box":
            obj = box(part["name"], part["size"], part["loc"], mat, root)
        elif part["kind"] == "cylinder":
            obj = _cylinder(part, root, mat)
        elif part["kind"] == "gable":
            obj = _gable(part, root, mat)
        else:
            raise ValueError(f"{asset}: unknown part kind {part['kind']}")
        if "facade" in part["tags"]:
            obj["zoo_facade"] = True
        for sign in ("field", "glyph"):
            if sign in part["tags"]:
                obj["zoo_sign"] = sign
    return root
