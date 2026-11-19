"""The zoo carousel (M22a, D-3210), built in Blender from `carousel_parts.py`.

Hierarchy under MODEL: the fixed deck; ROTOR (turned per frame) with the turning floor, column, canopy, poles and the
16 mounts (MOUNT_<position>_<ring> empties, lifted per frame); RIDERS (turned to the rider frame's mount step) with the
outer and inner rider. `pose` sets a structure frame (riders hidden) or a rider frame (riders shown, the structure at
the frame the engine draws under them)."""
import math

import bpy

import zoo_common as zc
from models import carousel_parts as cp
from models.blender_helpers import box, ellipsoid, empty, material, model_root


def _mesh(name, verts, faces, mat, parent):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _disc(name, radius, z0, z1, mat, parent, sides=32):
    bpy.ops.mesh.primitive_cylinder_add(vertices=sides, radius=radius, depth=z1 - z0, location=(0, 0, (z0 + z1) / 2))
    obj = bpy.context.active_object
    obj.name = name
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _part(prefix, part, mats, parent):
    kind, name, colour, dims, centre = part
    if kind == "box":
        return box(f"{prefix}_{name}", dims, centre, mats[colour], parent)
    return ellipsoid(f"{prefix}_{name}", dims, centre, mats[colour], parent, segments=12, rings=8)


def _canopy(rotor, mats):
    n = cp.CANOPY_SEGMENTS
    apex = (0.0, 0.0, cp.CANOPY_APEX_Z)
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        p0 = (cp.CANOPY_RADIUS * math.cos(a0), cp.CANOPY_RADIUS * math.sin(a0), cp.CANOPY_RIM_Z)
        p1 = (cp.CANOPY_RADIUS * math.cos(a1), cp.CANOPY_RADIUS * math.sin(a1), cp.CANOPY_RIM_Z)
        roof = mats["green" if i % 2 == 0 else "cream"]
        _mesh(f"canopy_{i:02d}", [apex, p0, p1], [(0, 1, 2)], roof, rotor)
        low = cp.CANOPY_RIM_Z - cp.VALANCE_DEPTH
        valance = mats["red" if i % 2 == 0 else "cream"]
        _mesh(f"valance_{i:02d}", [p0, p1, (p1[0], p1[1], low), (p0[0], p0[1], low)], [(0, 1, 2, 3)], valance, rotor)
    _disc("finial", 1.4, cp.CANOPY_APEX_Z - 1.0, cp.FINIAL_TOP, mats["brass"], rotor, sides=8)


def build():
    root = model_root()
    mats = {name: material(f"carousel_{name}", rgb, remap=None) for name, rgb in cp.COLOURS.items()
            if name != "shirt"}
    for ring, channel in cp.RIDER_REMAP.items():
        mats[f"shirt_{ring}"] = material(f"carousel_shirt_{ring}", cp.COLOURS["shirt"], remap=channel)
    _disc("deck", cp.DECK_RADIUS, 0.0, cp.DECK_TOP, mats["deck"], root)
    rotor = empty("ROTOR", parent=root)
    _disc("platform", cp.PLATFORM_RADIUS, cp.DECK_TOP, cp.PLATFORM_TOP, mats["boards"], rotor)
    _disc("column", cp.COLUMN_RADIUS, cp.PLATFORM_TOP, cp.CANOPY_RIM_Z, mats["cream"], rotor, sides=16)
    _disc("column_band", cp.COLUMN_RADIUS + 0.4, 24.0, 28.0, mats["red"], rotor, sides=16)
    _canopy(rotor, mats)
    step_deg = 360.0 / zc.CAROUSEL_STEPS
    for position in range(8):
        for ring, radius in cp.RINGS.items():
            angle = math.radians(45.0 * position + cp.RING_STEP_OFFSET[ring] * step_deg)
            species = cp.MOUNTS[(cp.parity(position), ring)]
            mount = empty(f"MOUNT_{position}_{ring}", parent=rotor)
            mount.location = (radius * math.cos(angle), radius * math.sin(angle), cp.SEAT_Z)
            mount.rotation_euler = (0.0, 0.0, angle + math.pi / 2)
            mount.scale = (cp.FIGURE_SCALE,) * 3
            for part in cp.mount_parts(species):
                _part(f"m{position}{ring[0]}", part, mats, mount)
            heading = angle + math.pi / 2
            ahead = cp.POLE_AHEAD * cp.FIGURE_SCALE
            px = radius * math.cos(angle) + ahead * math.cos(heading)
            py = radius * math.sin(angle) + ahead * math.sin(heading)
            pole_len = cp.CANOPY_RIM_Z - cp.PLATFORM_TOP
            bpy.ops.mesh.primitive_cylinder_add(vertices=6, radius=cp.POLE_RADIUS, depth=pole_len,
                                                location=(px, py, cp.PLATFORM_TOP + pole_len / 2))
            pole = bpy.context.active_object
            pole.name = f"pole_{position}_{ring}"
            pole.parent = rotor
            pole.data.materials.append(mats["brass"])
    riders = empty("RIDERS", parent=root)
    for ring, radius in cp.RINGS.items():
        seat = empty(f"RIDER_{ring}", parent=riders)
        angle = math.radians(cp.RING_STEP_OFFSET[ring] * step_deg)
        seat.location = (radius * math.cos(angle), radius * math.sin(angle), cp.SEAT_Z)
        seat.rotation_euler = (0.0, 0.0, angle + math.pi / 2)
        seat.scale = (cp.FIGURE_SCALE,) * 3
        for part in cp.rider_parts():
            colour = f"shirt_{ring}" if part[2] == "shirt" else part[2]
            _part(f"r{ring[0]}", (part[0], part[1], colour, part[3], part[4]), mats, seat)
    return root


def _set_structure(objs, frame):
    objs["ROTOR"].rotation_euler = (0.0, 0.0, math.radians(zc.carousel_step_angle(frame)))
    for position in range(8):
        step = frame + zc.CAROUSEL_MOUNT_SPACING * position
        for ring in cp.RINGS:
            objs[f"MOUNT_{position}_{ring}"].location.z = cp.SEAT_Z + cp.bob(cp.ring_step(step, ring))


def _rider_meshes(objs):
    return [o for o in objs.values() if o.type == "MESH" and o.name.startswith(("ro_", "ri_"))]


def pose(objs, animation, frame, frames):
    if animation == "structure":
        _set_structure(objs, frame)
        for o in _rider_meshes(objs):
            o.hide_render = True
    elif animation == "riders":
        step = zc.carousel_rider_step(frame)
        _set_structure(objs, zc.carousel_structure_frame_for_rider(frame))
        objs["RIDERS"].rotation_euler = (0.0, 0.0, math.radians(zc.carousel_step_angle(step)))
        for ring in cp.RINGS:
            objs[f"RIDER_{ring}"].location.z = cp.SEAT_Z + cp.bob(cp.ring_step(step, ring))
        for o in _rider_meshes(objs):
            o.hide_render = False
    else:
        raise ValueError(f"carousel: unknown animation {animation!r}")
    bpy.context.view_layer.update()
