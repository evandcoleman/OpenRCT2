"""The zoo monorail's cars (M22b, D-3206, D-3209), built in Blender from `monorail_car_parts.py`.

Hierarchy under MODEL: one empty per car (CAR_front, CAR_middle) at the car's reference point, the engine path point
the sprite is anchored at; under it each part as the convex hull of its vertices. `pose_vehicle` shows one car,
turns it to the heading and pitches it nose up about the reference point. The rear cab is not built: it reuses the
front cab's renders (vehicle_kind.rear_slot)."""
import math

import bmesh
import bpy

from models import monorail_car_parts as mcp
from models.blender_helpers import empty, material, model_root


def _hull_mesh(name, verts, mat, parent):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    for v in verts:
        bm.verts.new(v)
    bmesh.ops.convex_hull(bm, input=list(bm.verts))
    # drop any interior points the hull left unconnected
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def build():
    root = model_root()
    mats = {name: material(f"monorail_{name}", rgb) for name, rgb in mcp.COLOURS.items()}
    for car in mcp.CARS:
        holder = empty(f"CAR_{car}", parent=root)
        for name, colour, verts in mcp.car_parts(car):
            _hull_mesh(f"{car}_{name}", verts, mats[colour], holder)
    return root


def pose_vehicle(objs, car, heading_deg, pitch_deg):
    """Show only `car`, pointed along `heading_deg` (world atan2(y, x), game axes) and pitched nose up by `pitch_deg`
    about its reference point (Blender's +y rotation lowers +x, hence the minus)."""
    if car not in mcp.CARS:
        raise ValueError(f"monorail: unknown car {car!r}")
    for name in mcp.CARS:
        visible = name == car
        for o in objs.values():
            if o.type == "MESH" and o.name.startswith(f"{name}_"):
                o.hide_render = not visible
    objs[f"CAR_{car}"].rotation_euler = (0.0, math.radians(-pitch_deg), math.radians(heading_deg))
    bpy.context.view_layer.update()
