"""Aviary netting (M21c, D-3125): a tall see-through net panel per tile edge for walk-through aviaries, 112 units
(wall height 14) from a timber kickboard to a steel top cable with a strip of roof netting, between two dark timber
posts. The panel fences' variants: panel_x (along x), panel_y (along y) and four sloped ones (M25b, wall_helpers)."""
from models import net_parts as npt
from models.blender_helpers import material, model_root
from models.wall_helpers import build_variants, panel, pose  # noqa: F401  (pose is the model's entry point)


def build():
    net, post = material("nw_net", npt.NET), material("nw_post", npt.POST)
    kick, cable = material("nw_kick", npt.KICK), material("nw_cable", npt.CABLE)
    root = model_root()

    def make_panel(name, root, along_x):
        parent = panel(name, root)
        npt.posts(name, parent, along_x, post)
        npt.kickboard(name, parent, along_x, kick)
        npt.mesh(name, parent, along_x, net, 3.0, 29.0, npt.KICK_H, npt.NET_TOP - npt.CABLE_H)
        npt.top(name, parent, along_x, net, cable)
        return parent

    build_variants("net_wall", root, make_panel)
