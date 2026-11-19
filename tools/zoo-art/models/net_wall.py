"""Aviary netting (M21c, D-3125): a tall see-through net panel per tile edge for walk-through aviaries, 112 units
(wall height 14) from a timber kickboard to a steel top cable with a strip of roof netting, between two dark timber
posts. Two variants like the panel fences: panel_x (along x) and panel_y (along y); the wall is never placed on a
slope, so there are no slope images."""
from models import net_parts as npt
from models.blender_helpers import material, model_root
from models.wall_helpers import panel

VARIANTS = {"panel_x": True, "panel_y": False}


def build():
    net, post = material("nw_net", npt.NET), material("nw_post", npt.POST)
    kick, cable = material("nw_kick", npt.KICK), material("nw_cable", npt.CABLE)
    root = model_root()
    for name, along_x in VARIANTS.items():
        parent = panel(name, root)
        npt.posts(name, parent, along_x, post)
        npt.kickboard(name, parent, along_x, kick)
        npt.mesh(name, parent, along_x, net, 3.0, 29.0, npt.KICK_H, npt.NET_TOP - npt.CABLE_H)
        npt.top(name, parent, along_x, net, cable)


def pose(objs, animation, frame, frames):
    """Variant selection: animation names are variant names."""
    for name in VARIANTS:
        visible = name == animation
        objs[name].hide_render = not visible
        for child in objs[name].children:
            child.hide_render = not visible
