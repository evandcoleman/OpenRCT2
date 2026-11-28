"""The M27 display species' window icons, built from `display_icon_parts.py` the way the M26 house icons are
(house_icons.py): one empty per icon under the model root, so the icon renderer (render_sprites.render_icons) shows
one at a time and fits its camera to it."""
from models import display_icon_parts as dp
from models.aquarium_icons import _make
from models.blender_helpers import empty, material, model_root


def build():
    root = model_root()
    root.scale = (1.0, 1.0, 1.0)  # icons are fitted by their camera, not placed in the world
    materials = {key: material(f"di_{key}", rgb) for key, rgb in dp.COLOURS.items()}
    for icon in dp.ICONS:
        holder = empty(icon.name, parent=root)
        for part in dp.parts(icon.name):
            obj = _make(part, holder, materials[part["colour"]])
            obj.name = f"{icon.name}_{part['name']}"
    return root


def icon_objects(objs, name):
    """The mesh objects of one icon."""
    return [o for o in objs[name].children if o.type == "MESH"]


def pose(objs, animation, frame, frames):
    """Icon selection: the animation name is the icon name."""
    for icon in dp.ICONS:
        visible = icon.name == animation
        for child in objs[icon.name].children:
            child.hide_render = not visible


def icons():
    """The icons to render, in the order the packager writes them: one per species."""
    return dp.placements()
