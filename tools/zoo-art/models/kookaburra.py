"""Laughing kookaburra (M21c, D-3124): a stocky kingfisher with a big off-white head and a dark brown stripe through the
eye, a brown crown, a long heavy bill (dark above, pale below), a cream breast, dark brown wings with a pale sky-blue
shoulder patch, and a rufous tail barred in black, held cocked. Faces -x, feet on z = 0; perched it stands about 22
units tall. In flight the dark wings show a white patch at the base of the primaries. The rig and poses are shared
with the macaw (models.bird_parts); the silhouette differs (a big square head and bill, a short tail) as well as the
colours, so the two birds stay apart even as specks."""
from models import bird_parts as bp
from models.blender_helpers import box, ellipsoid, empty, material, model_root, set_pitch

CREAM = (0.96, 0.92, 0.8)
BROWN = (0.36, 0.22, 0.11)
BROWN_DARK = (0.17, 0.1, 0.05)
RUFOUS = (0.72, 0.36, 0.12)
BAR = (0.1, 0.06, 0.04)
SKY = (0.45, 0.72, 0.9)
WHITE = (0.98, 0.98, 0.96)
BILL_DARK = (0.12, 0.1, 0.08)
BILL_PALE = (0.86, 0.8, 0.66)
LEG = (0.62, 0.6, 0.52)

SHAPE = bp.Shape(hip_z=3.0, body_centre=(0.6, 5.5), belly=5.0, shoulder=(3.0, 8.5), tail_angle=14.0,
                 fly_clearance=1.0)
HEAD_POS = (-0.6, 0, 12.0)
TAIL_POS = (3.0, 0, 0.6)
HALF_SPAN = 13.5


def _wing(name, parent, side, mats):
    """A spread wing along side * y: brown coverts with the blue patch, dark primaries with a white flash."""
    def seg(label, y0, y1, chord, x_back, mat, z=0.0):
        box(f"{name}_{label}", (chord, y1 - y0, 0.9), (x_back - chord / 2, side * (y0 + y1) / 2, z), mat, parent)
    seg("coverts", 0.0, 6.0, 6.4, 3.2, mats["brown"], 0.2)
    seg("blue", 0.5, 5.5, 3.0, 0.0, mats["sky"], 0.4)
    seg("primaries", 6.0, HALF_SPAN, 5.2, 3.8, mats["brown_dark"])
    seg("flash", 6.4, 10.6, 4.6, 3.2, mats["white"], 0.2)


def build():
    mats = {k: material(f"kb_{k}", v) for k, v in (
        ("cream", CREAM), ("brown", BROWN), ("brown_dark", BROWN_DARK), ("rufous", RUFOUS), ("bar", BAR),
        ("sky", SKY), ("white", WHITE), ("bill_dark", BILL_DARK), ("bill_pale", BILL_PALE), ("leg", LEG))}
    root = model_root()
    objs = bp.make_rig(root, SHAPE, HEAD_POS, TAIL_POS)
    body, head = objs["body"], objs["head"]
    cx, cz = SHAPE.body_centre
    ellipsoid("breast", (5.0, 4.4, 6.2), (cx, 0, cz), mats["cream"], body, segments=12, rings=7)
    ellipsoid("back", (4.2, 4.6, 5.6), (cx + 1.4, 0, cz + 0.8), mats["brown"], body, segments=10, rings=6)
    ellipsoid("head_mesh", (4.6, 4.1, 3.9), (-0.4, 0, 1.8), mats["cream"], head, segments=10, rings=6)
    ellipsoid("crown", (3.6, 3.6, 1.8), (0.6, 0, 4.2), mats["brown"], head, segments=8, rings=5)
    box("eye_stripe", (5.6, 8.4, 1.3), (1.2, 0, 2.0), mats["brown_dark"], head)
    box("bill_upper", (7.0, 2.4, 2.2), (-7.2, 0, 1.6), mats["bill_dark"], head)
    box("bill_lower", (6.4, 2.2, 1.4), (-6.9, 0, 0.0), mats["bill_pale"], head)
    for side, fold in ((-1, objs["fold_l"]), (1, objs["fold_r"])):
        ellipsoid(f"fold_wing_{side}", (4.6, 1.2, 5.0), (1.6, side * 4.0, 6.6), mats["brown_dark"], fold,
                  segments=8, rings=5)
        ellipsoid(f"fold_blue_{side}", (1.8, 1.3, 1.6), (-0.2, side * 4.3, 9.0), mats["sky"], fold,
                  segments=6, rings=4)
    tail_dir = empty("tail_dir", (0, 0, 0), objs["tail"])
    set_pitch(tail_dir, SHAPE.tail_angle)
    box("tail_mesh", (11.0, 3.4, 1.2), (5.5, 0, 0), mats["rufous"], tail_dir)
    for i, x in enumerate((4.0, 7.0, 10.0)):
        box(f"tail_bar_{i}", (1.1, 3.6, 1.35), (x, 0, 0), mats["bar"], tail_dir)
    _wing("wing_l", objs["wing_l"], -1, mats)
    _wing("wing_r", objs["wing_r"], 1, mats)
    for sy in (-1.5, 1.5):
        box(f"leg_{sy}", (1.2, 1.0, SHAPE.hip_z), (0, sy, SHAPE.hip_z / 2), mats["leg"], objs["legs"])
        box(f"toes_{sy}", (2.6, 1.2, 0.8), (-0.2, sy, 0.4), mats["leg"], objs["legs"])


def juvenile(objs):
    """A fledgling (D-2007): a bigger head, a shorter bill and tail."""
    objs["head"].scale = (1.15, 1.15, 1.15)
    objs["tail_dir"].scale = (0.6, 1.0, 1.0)


def pose(objs, animation, frame, frames):
    bp.pose(objs, SHAPE, animation, frame, frames)
