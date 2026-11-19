"""M21c aviary art guards on the committed packaged objects (D-3128). Stdlib only; run with `python3 -I`.

Built on art_guards (each image placed at its packaged x/y offset, as palette indices), so the measures hold for the
art the engine draws and need no Blender:

  fly readability   every fly frame (both birds, both ages, every view) is big enough to see and has a light-to-dark
                    structure: the D-2008 measures, with a flier's own height floor;
  macaw vs kookaburra  the two birds are told apart view for view and age for age, in every animation the sim shows;
  fly anchor        a flier is drawn where the sim puts it: the frame's geometry has its lowest point (the tucked feet)
                    on the anchor (truth zMin = 0), its drawn bottom row is where that geometry projects, and its body
                    sits over the anchor, so landing (fly -> idle) does not shift the bird;
  perch top         a perch's highest pixel over the tile centre is the projection of its object height, the z the sim
                    lands a bird at (D-3109), in every rotation;
  tall net          the net and its door reach NET_TOP = the wall height (14 x 8), the door's net meets the panel's,
                    and a flier at the aviary ceiling (kAviaryCeilingRise, read from FlightPath.h) is drawn below it;
  see-through net   the mesh covers a minority of the panel, so birds and guests behind it show.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import art_guards as ag  # noqa: E402

BIRDS = ("scarlet_macaw", "kookaburra")
FLY_FRAMES = 8
LAND_ANIMS = {"walk": 8, "idle": 4, "eat": 6}
TRUTH = os.path.join(ag.ROOT, "test", "tests", "testdata", "zoo", "sprite-truth")
FLIGHT_PATH_H = os.path.join(ag.ROOT, "src", "openrct2", "zoo", "entity", "FlightPath.h")
PERCHES = {"perch_post": 40, "perch_branch": 24}  # asset -> object height (world z), the sim's perch z
NET_WALL, NET_DOOR = "net_wall", "net_door"
WALL_HEIGHT_UNITS = 14
NET_TOP = WALL_HEIGHT_UNITS * 8
EDGE_DROP_PX = 16  # a panel along a 32-unit tile edge falls 16 px across the screen
DOOR_CLOSED = {"x": 0, "y": 2}  # DirectionToDoorImageOffset: the closed door's pair for each edge

# Thresholds, calibrated on the first committed art (2026-11-19, D-3128); see test_aviary_guards for the red cases.
FLY_MIN_HEIGHT = 4  # px; a bird seen edge-on with its wings level is short, but never a line
FLY_MIN_AREA = 12  # px; the smallest fledgling's fly frame
FLY_MIN_GROUPS = 2
FLY_MIN_GROUP_SHARE = 0.12
FLY_MIN_LUMA_SPAN = 64.0
TRUTH_ROW_TOL_PX = 1.0
FLY_CENTRE_TOL_PX = 4.0  # the body's centre from the anchor column, and from the idle pose's centre
TOP_FACE_PX = 3  # a perch bar about 3 units across: its top face rises 1.5 px behind the landing point, plus a row
PERCH_CENTRE_HALF_WIDTH = 1  # columns either side of the tile centre that must not stand above the perch top
NET_HEIGHT_TOL_PX = 1
NET_MIN_COVER, NET_MAX_COVER = 0.2, 0.55


def bird_sprite(asset: str, anim: str, frame: int, direction: int, age: str = "adult") -> ag.Sprite:
    return ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, anim, frame, direction, age))


def object_image(asset: str, name: str) -> ag.Sprite:
    return ag.load_sprite(ag.zc.ASSET_IDS[asset], f"images/{asset}_{name}_f00_d0.png")


def perch_sprite(asset: str, direction: int) -> ag.Sprite:
    return ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "scenery", 0, direction))


def centroid(sprite: ag.Sprite) -> tuple:
    n = len(sprite.pixels)
    return (sum(x for x, _ in sprite.pixels) / n, sum(y for _, y in sprite.pixels) / n)


def readability_problems(sprite: ag.Sprite) -> list:
    """What makes a fly frame unreadable (empty when it reads)."""
    if not sprite.pixels:
        return ["empty"]
    shares = sorted(ag.tone_shares(sprite).values(), reverse=True)
    lumas = [ag.luma_of(i) for i in sprite.pixels.values()]
    problems = []
    if ag.sprite_height(sprite) < FLY_MIN_HEIGHT:
        problems.append(f"height {ag.sprite_height(sprite)}")
    if len(sprite.pixels) < FLY_MIN_AREA:
        problems.append(f"area {len(sprite.pixels)}")
    if sum(1 for share in shares if share >= FLY_MIN_GROUP_SHARE) < FLY_MIN_GROUPS:
        problems.append(f"tone groups {[round(share, 2) for share in shares[:4]]}")
    if max(lumas) - min(lumas) < FLY_MIN_LUMA_SPAN:
        problems.append(f"luma span {max(lumas) - min(lumas):.1f}")
    return problems


def truth_images(asset: str) -> list:
    with open(os.path.join(TRUTH, f"{ag.zc.ASSET_IDS[asset]}.json"), encoding="utf-8") as handle:
        return json.load(handle)["images"]


def fly_truth(asset: str, frame: int, direction: int, age: str = "adult") -> dict:
    anim = "fly" if age == "adult" else f"{ag.JUVENILE}_fly"
    return next(t for t in truth_images(asset) if t["anim"] == anim and t["frame"] == frame and t["dir"] == direction)


def anchor_problems(sprite: ag.Sprite, truth: dict, idle: ag.Sprite) -> list:
    """A fly frame against its geometry truth and the idle pose it lands in."""
    problems = []
    if abs(truth.get("zMin", float("nan"))) > 0.6:
        problems.append(f"lowest point z {truth.get('zMin')} is not on the anchor")
    if not sprite.pixels:
        return problems + ["empty"]
    bottom = max(y for _, y in sprite.pixels) + 1  # exclusive, anchor relative, like the truth bbox
    if abs(bottom - truth["bbox"][3]) > TRUTH_ROW_TOL_PX:
        problems.append(f"lowest row {bottom} is not the projected geometry {truth['bbox'][3]}")
    cx, _ = centroid(sprite)
    if abs(cx) > FLY_CENTRE_TOL_PX:
        problems.append(f"body centre {cx:.1f} px off the anchor column")
    if idle.pixels and abs(cx - centroid(idle)[0]) > FLY_CENTRE_TOL_PX:
        problems.append(f"landing shifts the body {cx - centroid(idle)[0]:.1f} px")
    return problems


def perch_top_problems(sprite: ag.Sprite, height: int) -> list:
    """The perch under the landing point against its object height. The perch is painted at tile offset (15, 15) and
    a bird lands at the tile centre (16, 16), one unit further along x and y: screen (0, +1), then up `height`, so the
    bird's feet are on row 1 - height. The perch must be drawn there, and its top in that column may rise above it only
    by the back half of a top face (TOP_FACE_PX), never more: a bird stands on it, not in it or above it."""
    landing = 1 - height
    centre = [y for (x, y) in sprite.pixels if x in (-1, 0)]
    if not centre:
        return ["nothing at the tile centre"]
    problems = []
    if not any((x, y) in sprite.pixels for x in (-1, 0) for y in (landing - 1, landing)):
        problems.append(f"nothing drawn where the perch z projects to (row {landing}); top over the centre at {min(centre)}")
    if min(centre) > landing:
        problems.append(f"top over the centre at {min(centre)}, below where the perch z projects to ({landing})")
    near = [y for (x, y) in sprite.pixels if abs(x) <= PERCH_CENTRE_HALF_WIDTH + 1]
    if min(near) < landing - TOP_FACE_PX:
        problems.append(f"something stands above the perch top at the centre (row {min(near)}, the perch z projects to"
                        f" {landing})")
    return problems


def ceiling_rise() -> int:
    """kAviaryCeilingRise from FlightPath.h, in world z (N * kCoordsZStep)."""
    with open(FLIGHT_PATH_H, encoding="utf-8") as handle:
        match = re.search(r"kAviaryCeilingRise\s*=\s*(\d+)\s*\*\s*kCoordsZStep", handle.read())
    if match is None:
        raise SystemExit("aviary_guards: kAviaryCeilingRise not found in FlightPath.h")
    return int(match.group(1)) * 8


def tallest_flier_px() -> int:
    """How far above its anchor any fly frame of either bird is drawn (adults; fledglings are smaller)."""
    return max(-min(y for _, y in bird_sprite(b, "fly", f, d).pixels)
               for b in BIRDS for f in range(FLY_FRAMES) for d in ag.DIRECTIONS)


def net_height_problems(sprite: ag.Sprite) -> list:
    if not sprite.pixels:
        return ["empty"]
    expected = NET_TOP + EDGE_DROP_PX
    if abs(ag.sprite_height(sprite) - expected) > NET_HEIGHT_TOL_PX + 1:
        return [f"height {ag.sprite_height(sprite)} px, a {NET_TOP}-unit net along an edge is {expected}"]
    return []


def net_cover(sprite: ag.Sprite) -> float:
    """Share of the net's middle (between kickboard and cable, inside the posts) that is strand."""
    x0, y0, x1, y1 = ag.bbox(sprite)
    xs = range(x0 + 4, x1 - 3)
    box = [(x, y) for x in xs for y in range(y0 + 12, y1 - 20)]
    inside = []
    for x in xs:  # the panel is a parallelogram: keep each column between its own top and bottom
        ys = [y for (px, y) in sprite.pixels if px == x]
        if ys:
            inside += [(x, y) for y in range(min(ys) + 8, max(ys) - 10)]
    cells = set(inside) & set(box) or set(inside)
    return round(sum(1 for p in cells if p in sprite.pixels) / len(cells), 2) if cells else 0.0


def door_pair(axis: str) -> tuple:
    """(leaf, upper) of the closed door on edge `axis`."""
    offset = DOOR_CLOSED[axis]
    return object_image(NET_DOOR, f"{offset:02d}_leaf"), object_image(NET_DOOR, f"{offset:02d}_lintel")


def door_meets_net(upper: ag.Sprite, panel: ag.Sprite) -> list:
    """The door's net and cable reach the panel's top: no notch in the skyline of the aviary."""
    if not upper.pixels:
        return ["empty"]
    top_door, top_panel = ag.bbox(upper)[1], ag.bbox(panel)[1]
    if abs(top_door - top_panel) > NET_HEIGHT_TOL_PX:
        return [f"door top row {top_door}, net top row {top_panel}"]
    return []
