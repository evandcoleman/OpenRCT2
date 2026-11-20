"""The aquarium house (M24c, D-3420): the exterior in `aquarium_parts.py`, built as flat-shaded boxes about the centre
tile's centre. Sign parts carry `zoo_sign` ("field" or "glyph") for the sign-truth pass the readability guard reads
(render_sprites.render_sign_mask_to). The renderer cuts the house into tile columns (render_sprites.render_building)."""
from models import aquarium_parts as ap
from models.blender_helpers import box, material, model_root


def build():
    root = model_root()
    materials = {key: material(f"aq_{key}", rgb) for key, rgb in ap.COLOURS.items()}
    for part in ap.aquarium():
        x0, x1, y0, y1, z0, z1 = ap.extent(part)
        obj = box(part["name"], (x1 - x0, y1 - y0, z1 - z0), ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0),
                  materials[part["colour"]], root)
        for sign in ("field", "glyph"):
            if sign in part["tags"]:
                obj["zoo_sign"] = sign
    return root


def pose(objs, animation, frame, frames):
    """One pose: the house does not move."""
