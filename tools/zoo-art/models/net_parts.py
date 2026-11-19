"""Shared pieces of the aviary netting and its door (M21c, D-3125).

The net is a square mesh of 1-unit strands (a strand projects to a 1 px line, so the net is drawn, not stippled) on
a timber kickboard, between two dark posts, with a steel top cable and a strip of roof netting either side of it:
the canopy. Every piece is authored in tile-local units along one tile edge (models.wall_helpers) and is
NET_TOP = 112 units tall, the wall's height 14 x 8: the sim keeps a flier's anchor at least 16 below that (the
aviary ceiling, kAviaryCeilingRise = 96, D-3109), so a bird at the top of its arc still shows inside the net."""
from models.wall_helpers import edge_box

NET_TOP = 112.0
MESH = 6.0  # strand spacing: about a third of the net is strand, two thirds see-through
STRAND = 1.0
KICK_H = 6.0
CABLE_H = 2.0
POST_W = 2.0
CANOPY_REACH = 4.0  # roof netting either side of the top cable, across the edge
NET = (0.2, 0.22, 0.2)
POST = (0.24, 0.16, 0.09)
KICK = (0.42, 0.29, 0.16)
CABLE = (0.5, 0.54, 0.58)


def posts(name, parent, along_x, mat):
    for a in (1.0, 31.0):
        edge_box(f"{name}_post_{int(a)}", parent, along_x, a, POST_W, 2.0, NET_TOP, 0.0, mat)


def mesh(name, parent, along_x, mat, a0, a1, z0, z1):
    """Strands over the rectangle [a0, a1] x [z0, z1] of the edge: verticals every MESH along it, horizontals every
    MESH up it (both ends included)."""
    a = a0
    i = 0
    while a <= a1 + 1e-6:
        edge_box(f"{name}_v{i}", parent, along_x, a, STRAND, 0.3, z1 - z0, z0, mat)
        a += MESH
        i += 1
    z = z0
    i = 0
    while z <= z1 - STRAND + 1e-6:
        edge_box(f"{name}_h{i}", parent, along_x, (a0 + a1) / 2, a1 - a0 + STRAND, 0.3, STRAND, z, mat)
        z += MESH
        i += 1


def top(name, parent, along_x, net, cable):
    """The top cable and the canopy strip of roof netting across it."""
    edge_box(f"{name}_cable", parent, along_x, 16.0, 32.0, 1.6, CABLE_H, NET_TOP - CABLE_H, cable)
    a = 3.0
    i = 0
    while a <= 29.0 + 1e-6:
        edge_box(f"{name}_tie{i}", parent, along_x, a, STRAND, 2 * CANOPY_REACH + 2.0, STRAND, NET_TOP - STRAND, net)
        a += MESH
        i += 1
    for k, depth in enumerate((1.0 - CANOPY_REACH, 1.0 + CANOPY_REACH)):
        edge_box(f"{name}_eave{k}", parent, along_x, 16.0, 28.0, STRAND, STRAND, NET_TOP - STRAND, net,
                 depth_centre=depth)


def kickboard(name, parent, along_x, mat):
    edge_box(f"{name}_kick", parent, along_x, 16.0, 28.0, 1.4, KICK_H, 0.0, mat)
