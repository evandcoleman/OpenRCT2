"""The exhibit houses' window icons (M26, D-3732, D-3735), built from `house_icon_parts.py` the way the aquarium's are
(aquarium_icons.py): one empty per icon under the model root, so the icon renderer (render_sprites.render_icons) shows
one at a time and fits its camera to it. A kind icon is rendered once per theme that shows it (`icons()`)."""
from models import house_icon_parts as hp
from models.aquarium_icons import _make
from models.blender_helpers import empty, material, model_root


def build():
    root = model_root()
    root.scale = (1.0, 1.0, 1.0)  # icons are fitted by their camera, not placed in the world
    materials = {key: material(f"hi_{key}", rgb) for key, rgb in hp.COLOURS.items()}
    for icon in hp.ICONS:
        holder = empty(icon.name, parent=root)
        for part in hp.parts(icon.name):
            obj = _make(part, holder, materials[part["colour"]])
            obj.name = f"{icon.name}_{part['name']}"
    return root


def icon_objects(objs, name):
    """The mesh objects of one icon."""
    return [o for o in objs[name].children if o.type == "MESH"]


def pose(objs, animation, frame, frames):
    """Icon selection: the animation name is the icon name."""
    for icon in hp.ICONS:
        visible = icon.name == animation
        for child in objs[icon.name].children:
            child.hide_render = not visible


def icons():
    """The icons to render, in the order the packager writes them: each kind once per theme, then the species."""
    return hp.placements()
