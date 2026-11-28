"""The exhibit houses (M26, D-3746): one 3 x 3 shell per theme from `house_parts.py`, built as flat-shaded boxes and
gable prisms about the centre tile's centre. Each theme's asset module (`house_<theme>.py`) builds through here. Sign
parts carry `zoo_sign` ("field" or "glyph") for the sign-truth pass (render_sprites.render_sign_mask_to), and the
renderer cuts the house into tile columns (render_sprites.render_building), as for the aquarium."""
import bpy

from models import house_parts as hp
from models.blender_helpers import box, material, model_root


def _gable(name, part, mat, parent):
    """A triangular prism, ridge along x over the middle of y."""
    x0, x1, y0, y1, z0, z1 = hp.extent(part)
    ym = (y0 + y1) / 2.0
    verts = [(x, y, z) for x in (x0, x1) for y, z in ((y0, z0), (y1, z0), (ym, z1))]
    faces = [(0, 2, 1), (3, 4, 5), (0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def build_theme(theme_name):
    theme = hp.THEMES[theme_name]
    root = model_root()
    materials = {role: material(f"house_{theme_name}_{role}", hp.linear(*shade))
                 for role, shade in theme.colours.items()}
    for part in hp.house(theme_name):
        x0, x1, y0, y1, z0, z1 = hp.extent(part)
        mat = materials[part["colour"]]
        if part["kind"] == "gable":
            obj = _gable(part["name"], part, mat, root)
        else:
            obj = box(part["name"], (x1 - x0, y1 - y0, z1 - z0), ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0),
                      mat, root)
        for sign in ("field", "glyph"):
            if sign in part["tags"]:
                obj["zoo_sign"] = sign
    return root


def pose(objs, animation, frame, frames):
    """One pose: the house does not move."""
