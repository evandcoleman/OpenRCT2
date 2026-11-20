"""The aquarium's eight window icons (M24b, D-3419), built from `aquarium_icon_parts.py`: one empty per icon under the
model root, so the icon renderer (render_sprites.render_icons) shows one at a time and fits its camera to it."""
import math

import bpy

from models import aquarium_icon_parts as ip
from models.blender_helpers import box, cylinder, empty, material, model_root


def _mesh(name, verts, faces, parent, mat):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _ellipsoid(part, parent, mat):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=8, radius=1.0, location=part["loc"])
    obj = bpy.context.active_object
    obj.scale = part["radii"]
    obj.rotation_euler = part["rot"]
    bpy.ops.object.shade_smooth()
    obj.name = part["name"]
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def _prism(part, parent, mat):
    pts, y0, t = part["points"], part["y"], part["thickness"] / 2.0
    n = len(pts)
    verts = [(x, y0 - t, z) for x, z in pts] + [(x, y0 + t, z) for x, z in pts]
    faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
    faces += [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    return _mesh(part["name"], verts, faces, parent, mat)


def _arch(part, parent, mat):
    """A half annulus about the x axis, `length` long, its springing line at z."""
    inner, outer, half, z, k = part["inner"], part["outer"], part["length"] / 2.0, part["z"], part["segments"]
    x0 = part["x"]
    angles = [math.pi * i / k for i in range(k + 1)]
    ring = [(outer * math.cos(a), z + outer * math.sin(a)) for a in angles]
    ring += [(inner * math.cos(a), z + inner * math.sin(a)) for a in reversed(angles)]
    n = len(ring)
    verts = [(x0 - half, y, zz) for y, zz in ring] + [(x0 + half, y, zz) for y, zz in ring]
    faces = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
    # the two end faces as quads between the outer and inner arcs
    for end in (0, n):
        for i in range(k):
            faces.append((end + i, end + i + 1, end + n - 2 - i, end + n - 1 - i))
    return _mesh(part["name"], verts, faces, parent, mat)


def _make(part, parent, mat):
    kind = part["kind"]
    if kind == "ellipsoid":
        return _ellipsoid(part, parent, mat)
    if kind == "box":
        return box(part["name"], part["size"], part["loc"], mat, parent)
    if kind == "cylinder":
        obj = cylinder(part["name"], part["radius"], part["depth"], part["loc"], mat, parent, part["vertices"])
        return obj
    if kind == "prism":
        return _prism(part, parent, mat)
    if kind == "arch":
        return _arch(part, parent, mat)
    raise ValueError(f"unknown part kind {kind}")


def build():
    root = model_root()
    root.scale = (1.0, 1.0, 1.0)  # icons are fitted by their camera, not placed in the world
    materials = {key: material(f"aqi_{key}", rgb) for key, rgb in ip.COLOURS.items()}
    for icon in ip.ICONS:
        holder = empty(icon.name, parent=root)
        for part in ip.parts(icon.name):
            obj = _make(part, holder, materials[part["colour"]])
            obj.name = f"{icon.name}_{part['name']}"
    return root


def icon_objects(objs, name):
    """The mesh objects of one icon."""
    return [o for o in objs[name].children if o.type == "MESH"]


def pose(objs, animation, frame, frames):
    """Icon selection: the animation name is the icon name."""
    for icon in ip.ICONS:
        visible = icon.name == animation
        for child in objs[icon.name].children:
            child.hide_render = not visible


def icons():
    """The icons to render, in the order the packager writes them."""
    return ip.ICONS
