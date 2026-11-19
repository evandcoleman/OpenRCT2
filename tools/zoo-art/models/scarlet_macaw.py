"""Scarlet macaw (M21c, D-3124): a scarlet body and head, a bare white face patch round a pale eye, a big pale upper bill
with a black lower bill, wings in three bands (scarlet coverts, a yellow bar with green-tipped edges, blue flight
feathers) and a long scarlet tail with a blue tip. Faces -x, feet on z = 0; perched it stands about 24 units tall
with the tail sweeping back; spread, the wings are blue at the tips and scarlet and yellow at the root, which is how
a macaw reads in flight. The rig and poses are shared with the kookaburra (models.bird_parts)."""
from models import bird_parts as bp
from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

SCARLET = (0.86, 0.05, 0.04)
SCARLET_DARK = (0.55, 0.02, 0.03)
YELLOW = (1.0, 0.8, 0.05)
GREEN = (0.15, 0.55, 0.2)
BLUE = (0.07, 0.26, 0.86)
BLUE_DARK = (0.04, 0.12, 0.45)
FACE = (0.97, 0.95, 0.92)
BILL = (0.93, 0.88, 0.76)
BLACK = (0.05, 0.04, 0.05)
LEG = (0.3, 0.3, 0.32)

SHAPE = bp.Shape(hip_z=4.0, body_centre=(0.8, 6.5), belly=4.6, shoulder=(3.0, 10.0), tail_angle=16.0,
                 fly_clearance=1.2)
HEAD_POS = (-0.8, 0, 14.5)
TAIL_POS = (2.6, 0, 1.4)
HALF_SPAN = 15.0


def _wing(name, parent, side, mats):
    """A spread wing along side * y: scarlet coverts at the root, the yellow bar, then long blue flight feathers."""
    def seg(label, y0, y1, chord, x_back, mat, z=0.0):
        box(f"{name}_{label}", (chord, y1 - y0, 0.9), (x_back - chord / 2, side * (y0 + y1) / 2, z), mat, parent)
    seg("coverts", 0.0, 6.0, 6.0, 3.0, mats["scarlet"], 0.3)
    seg("bar", 0.0, 7.5, 2.4, 4.6, mats["yellow"], 0.1)
    seg("bar_edge", 5.5, 7.5, 2.0, 2.8, mats["green"], 0.2)
    seg("primaries", 6.0, HALF_SPAN, 5.6, 4.4, mats["blue"])
    seg("tips", 11.5, HALF_SPAN, 3.6, 4.4, mats["blue_dark"], -0.1)


def build():
    mats = {k: material(f"mc_{k}", v) for k, v in (
        ("scarlet", SCARLET), ("scarlet_dark", SCARLET_DARK), ("yellow", YELLOW), ("green", GREEN), ("blue", BLUE),
        ("blue_dark", BLUE_DARK), ("face", FACE), ("bill", BILL), ("black", BLACK), ("leg", LEG))}
    root = model_root()
    objs = bp.make_rig(root, SHAPE, HEAD_POS, TAIL_POS)
    body, head = objs["body"], objs["head"]
    ellipsoid("torso", (4.6, 4.0, 7.5), (*SHAPE.body_centre[:1], 0, SHAPE.body_centre[1]), mats["scarlet"], body,
              segments=12, rings=7)
    ellipsoid("rump", (2.6, 2.8, 2.4), (2.6, 0, 1.2), mats["blue"], body, segments=8, rings=5)
    ellipsoid("head_mesh", (3.6, 3.3, 3.4), (-0.6, 0, 1.6), mats["scarlet"], head, segments=10, rings=6)
    ellipsoid("face", (1.9, 3.45, 2.0), (-2.2, 0, 1.2), mats["face"], head, segments=8, rings=5)
    box("bill_upper", (2.6, 1.9, 2.6), (-4.7, 0, 1.5), mats["bill"], head)
    box("bill_hook", (1.8, 1.7, 2.0), (-5.5, 0, 0.2), mats["bill"], head)
    box("bill_lower", (2.0, 1.7, 1.4), (-4.3, 0, -0.5), mats["black"], head)
    for sy in (-1, 1):
        box(f"eye_{sy}", (0.9, 0.6, 0.9), (-2.0, sy * 3.2, 1.9), mats["black"], head)
    for side, fold in ((-1, objs["fold_l"]), (1, objs["fold_r"])):
        ellipsoid(f"fold_coverts_{side}", (4.4, 1.3, 4.8), (1.2, side * 3.6, 10.0), mats["scarlet_dark"], fold,
                  segments=8, rings=5)
        ellipsoid(f"fold_bar_{side}", (4.0, 1.4, 3.2), (1.8, side * 3.8, 6.8), mats["yellow"], fold,
                  segments=8, rings=5)
        box(f"fold_flight_{side}", (4.2, 1.4, 8.0), (3.0, side * 3.5, 2.4), mats["blue"], fold)
    tail_dir = empty("tail_dir", (0, 0, 0), objs["tail"])
    set_pitch(tail_dir, SHAPE.tail_angle)  # +x points back and down
    box("tail_root", (8.0, 3.0, 1.8), (4.0, 0, 0), mats["scarlet"], tail_dir)
    box("tail_tip", (9.0, 2.8, 1.8), (12.5, 0, 0), mats["blue"], tail_dir)
    _wing("wing_l", objs["wing_l"], -1, mats)
    _wing("wing_r", objs["wing_r"], 1, mats)
    for sy in (-1.4, 1.4):
        box(f"leg_{sy}", (1.2, 1.0, SHAPE.hip_z), (0, sy, SHAPE.hip_z / 2), mats["leg"], objs["legs"])
        box(f"toes_{sy}", (2.6, 1.2, 0.8), (-0.2, sy, 0.4), mats["leg"], objs["legs"])


def juvenile(objs):
    """A fledgling (D-2007): a bigger head and a tail about half grown."""
    objs["head"].scale = (1.2, 1.2, 1.2)
    objs["tail_dir"].scale = (0.55, 1.0, 1.0)


def pose(objs, animation, frame, frames):
    bp.pose(objs, SHAPE, animation, frame, frames)
