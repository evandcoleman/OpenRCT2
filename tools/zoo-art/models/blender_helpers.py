"""Blender-side helpers for building procedural placeholder models. Authored in *game units*
(1 unit = 1 px of height, 32 units = 1 tile); the MODEL empty carries scale 1/32 so 1 BU = 1 tile."""
import bpy
import math


REMAP_CHANNELS = ("primary", "secondary", "tertiary")


def material(name, rgb, remap=None):
    """A flat material. `remap` ("primary", "secondary" or "tertiary") makes it a recolour mask (M10, D-2012): its
    pixels are packaged in that channel's palette range, shaded by luminance, so the engine recolours them."""
    if remap is not None and remap not in REMAP_CHANNELS:
        raise ValueError(f"material {name}: remap must be one of {REMAP_CHANNELS}, got {remap!r}")
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.diffuse_color = (rgb[0], rgb[1], rgb[2], 1.0)
    mat.use_nodes = False
    if remap is not None:
        mat["zoo_remap"] = remap
    return mat


def _finish(obj, name, parent, mat):
    obj.name = name
    obj.parent = parent
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def box(name, size, loc, mat, parent=None):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    obj = bpy.context.active_object
    obj.scale = size
    return _finish(obj, name, parent, mat)


def ellipsoid(name, radii, loc, mat, parent=None, segments=10, rings=6):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segments, ring_count=rings, radius=1.0, location=loc)
    obj = bpy.context.active_object
    obj.scale = radii
    return _finish(obj, name, parent, mat)


def cylinder(name, radius, depth, loc, mat, parent=None, vertices=8):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth, location=loc)
    obj = bpy.context.active_object
    return _finish(obj, name, parent, mat)


def empty(name, loc=(0, 0, 0), parent=None):
    obj = bpy.data.objects.new(name, None)
    bpy.context.scene.collection.objects.link(obj)
    obj.location = loc
    obj.parent = parent
    return obj


def model_root(name="MODEL"):
    """Root empty; children are authored in game units, so scale to BU (1 tile)."""
    root = empty(name)
    root.scale = (1 / 32.0,) * 3
    return root


def set_pitch(obj, degrees):
    """Rotate about the Y axis (swing in the x-z plane). Positive swings -z toward -x (forward)."""
    obj.rotation_euler = (0.0, math.radians(degrees), 0.0)
