"""The encounter kiosk (M23b, D-3348): the booth front in `kiosk_parts.py`, built for both edge axes like the panel
fences, panel_x along x at y 0..2 and panel_y along y at x 0..2 (wall_helpers). Sign parts carry `zoo_sign` ("field"
or "glyph") for the sign-truth pass the readability guard reads (render_sprites.render_sign_mask_to).

M25b: on a sloped edge (wall_helpers.VARIANTS) the booth stays level, a land step up, so its sign reads straight; the
posts and the counter reach down to the ground under them along the run."""
import bpy

from models import kiosk_parts as kp
from models.blender_helpers import box, material, model_root
from models.wall_helpers import SLOPE_MODE, build_variants, centred, panel, pose  # noqa: F401  (pose: entry point)

# parts that stand on the ground on a slope; the rest of the booth stays level above the high end
GROUNDED = ("post_a", "post_b", "counter")


def _to_tile(u, c, along_x):
    """Edge-frame (u along, c across) -> centred Blender (x, y)."""
    return (centred(u), centred(c)) if along_x else (centred(c), centred(u))


def _box(part, name, parent, along_x, mat):
    u0, u1, c0, c1, z0, z1 = kp.extent(part)
    du, dc = u1 - u0, c1 - c0
    x, y = _to_tile((u0 + u1) / 2.0, (c0 + c1) / 2.0, along_x)
    size = (du, dc, z1 - z0) if along_x else (dc, du, z1 - z0)
    return box(name, size, (x, y, (z0 + z1) / 2.0), mat, parent)


def _pediment(part, name, parent, along_x, mat):
    u0, u1, c0, c1, z0, ridge = kp.extent(part)
    profile = [(u0, z0), (u1, z0), ((u0 + u1) / 2.0, ridge)]
    verts = [(*_to_tile(u, c, along_x), z) for c in (c0, c1) for u, z in profile]
    faces = [(0, 1, 2), (3, 5, 4), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    obj.parent = parent
    obj.data.materials.append(mat)
    return obj


def build():
    root = model_root()
    materials = {key: material(f"ek_{key}", rgb) for key, rgb in kp.COLOURS.items()}

    def make_panel(vname, root, along_x):
        parent = panel(vname, root)
        for part in kp.kiosk():
            name = f"{vname}_{part['name']}"
            make = _box if part["kind"] == "box" else _pediment
            obj = make(part, name, parent, along_x, materials[part["colour"]])
            obj[SLOPE_MODE] = "ground" if part["name"] in GROUNDED else "level"
            for sign in ("field", "glyph"):
                if sign in part["tags"]:
                    obj["zoo_sign"] = sign
        return parent

    build_variants("encounter_kiosk", root, make_panel)
    return root
