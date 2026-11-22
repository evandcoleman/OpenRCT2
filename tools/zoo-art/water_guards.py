"""M21b water-exhibit art guards on the committed packaged objects (D-3120). Stdlib only; run with `python3 -I`.

Built on art_guards (each image placed at its packaged x/y offset, as palette indices), so the measures hold for the art
the engine draws and need no Blender:

  swim readability   a swim frame shows only what is above the water, so it is judged on its own: tall enough to see,
                     two tone groups that each cover a real share, and a light-to-dark span (the D-2008 measures);
  swim distinctness  every two swimmers (the otter, the penguin, the capybara, the elephant) are told apart in the
                     water, view for view and age for age;
  low in the water   the capybara (D-3610) and the elephant (D-3651) show only their head and back: the tallest column
                     of coat is at most SWIM_MAX_RISE_SHARE of the tallest standing (idle frame 0, same view and age),
                     or the species' named SWIM_RISE_ALLOWANCE;
  waterline          a swim image ends where the water surface does: its geometry's lowest point is z = 0 (the
                     sprite-truth file), and its lowest opaque row is where that geometry's lowest point projects;
  wading             a wader (the flamingo, D-3652) has no swim gait: its swim slot holds a wade pose for shallows, held
                     to the waterline rule but not to the swimmers' rise rule. Its body stands above the water on legs
                     cut at the shins: its top sits between WADE_MIN_RISE_SHARE and WADE_MAX_RISE_SHARE of its height
                     standing (idle frame 0, same view and age), and a row of bare shins shows just above the water;
  glass pane         the pane mask (slots 6 and 7, drawn as glass in the wall's colour) fills the opening between the
                     frame's posts, rail and sill, and never spills outside the frame.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import art_guards as ag  # noqa: E402

SWIMMERS = ("otter", "humboldt_penguin", "capybara", "elephant", "tiger", "polar_bear", "hippo", "nile_crocodile")
LOW_SWIMMERS = ("capybara", "elephant", "tiger", "polar_bear", "hippo", "nile_crocodile")  # swimmers whose coat ramps (`rampAllowlist`) tell the animal from its foam
SWIM_FRAMES = 8
TRUTH = os.path.join(ag.ROOT, "test", "tests", "testdata", "zoo", "sprite-truth")
GLASS_WALL = "glass_wall"
FRAME_SLOTS = {"x": 0, "y": 1}  # panel_x, panel_y (Paint.Wall.cpp image offsets for a flat wall)
GLASS_OFFSET = 6  # PaintWallWall draws image + 6 as the glass

# Thresholds, calibrated on the first committed art (2026-11-19, D-3120), every frame, view and age of both swimmers:
#   swim height min 4 px (the penguin chick), second tone group min 0.19 (adult otter), luma span min 83.6 (the penguin
#   chick); otter vs penguin colour dE min 15.5 (adult, frame 6, view 0), so they are distinct on colour alone
#   (art_guards.DISTINCT_MIN_COLOUR_DE 10). A one-colour sprite has one group and a span of 0; an otter recoloured as a
#   penguin scores dE 0 and silhouettes 0 apart.
SWIM_MIN_HEIGHT = 3  # px; a swimmer is mostly under water, so half the D-2008 land floor of 8, less one for the pups
SWIM_MIN_GROUPS = 2
SWIM_MIN_GROUP_SHARE = 0.15
SWIM_MIN_LUMA_SPAN = 64.0
WATERLINE_TOL_PX = 1.0
# D-3610: geometry puts the capybara's saddle crown 3.6 and its ears 6.4 units out of the water against 17 units standing
# (0.38), and the projection adds the head's length; 0.6 refuses a capybara swimming on all fours (the walk frame: ~1.0).
SWIM_MAX_RISE_SHARE = 0.6
# D-3660: per-species allowances, each with its reason; the global rule is not loosened.
#   elephant  the raised trunk (D-3651) stands clear of the water in front of the face. Adult views 0 and 3 measure 0.64
#             (16 of 25 px) with it and 0.56 / 0.60 with the trunk hanging in the water; 0.65 refuses one px more, and
#             an elephant standing on all fours (~1.0) still fails.
SWIM_RISE_ALLOWANCE = {"elephant": 0.65}
# The pane covers at least this share of the opening (the frame's bbox less the frame's own pixels) and spills outside
# the frame's bbox by at most PANE_SPILL_MAX_PX pixels. Committed: 1.0 cover and 0 spill on both edges.
PANE_MIN_COVER = 0.85
PANE_SPILL_MAX_PX = 4


def art_object_properties() -> dict:
    """asset -> `properties` of art/zoo/<asset>.object.json, for every asset that has one with gaits (the animals)."""
    found = {}
    for asset in sorted(ag.zc.ASSET_IDS):
        path = os.path.join(ag.ART, f"{asset}.object.json")
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8") as handle:
            properties = json.load(handle).get("properties", {})
        if "gaits" in properties:
            found[asset] = properties
    return found


def swimmers_from_data(art: dict = None) -> tuple:
    """D-3653: the assets whose object data gives them a swim gait. SWIMMERS must equal this."""
    art = art_object_properties() if art is None else art
    return tuple(asset for asset, properties in art.items() if properties["gaits"].get("swim", 0) > 0)


def roster_problems(listed: tuple, art: dict) -> list:
    """Differences between a hand-kept swimmer list and what the object data says."""
    from_data = set(swimmers_from_data(art))
    return [f"{a} swims in its object data but is not in SWIMMERS" for a in sorted(from_data - set(listed))] + [
        f"{a} is in SWIMMERS but its object data has no swim gait" for a in sorted(set(listed) - from_data)
    ]


def committed_juvenile_animations(asset: str):
    """The packaged object's `juvenileAnimations`, or None when it has none."""
    return ag.object_json(ag.zc.ASSET_IDS[asset])["properties"].get("juvenileAnimations")


def swim_spec_problems(asset: str, spec: dict, juvenile) -> list:
    """A swimmer's sprite spec and packaged juvenile set: swim at SWIM_FRAMES frames, cut at the waterline (adult), and a
    juvenile swim of the same length."""
    problems = []
    swim = spec.get("animations", {}).get("swim")
    if swim is None:
        problems.append(f"{asset}: the sprite spec has no swim animation")
    else:
        if swim.get("frames") != SWIM_FRAMES:
            problems.append(f"{asset}: swim has {swim.get('frames')} frames, wants {SWIM_FRAMES} frames")
        if not swim.get("waterline"):
            problems.append(f"{asset}: swim has no waterline")
    juvenile_swim = (juvenile or {}).get("swim")
    if juvenile_swim is None or len(juvenile_swim.get("frameOffsets", [])) != SWIM_FRAMES:
        problems.append(f"{asset}: no juvenile swim of {SWIM_FRAMES} frames")
    return problems


def swim_sprite(asset: str, frame: int, direction: int, age: str = "adult") -> ag.Sprite:
    return ag.load_sprite(ag.zc.ASSET_IDS[asset], ag.image_path(asset, "swim", frame, direction, age))


def readability_problems(sprite: ag.Sprite, min_height: int = SWIM_MIN_HEIGHT) -> list:
    """What makes a swim frame unreadable (empty when it reads)."""
    if not sprite.pixels:
        return ["empty"]
    shares = sorted(ag.tone_shares(sprite).values(), reverse=True)
    lumas = [ag.luma_of(i) for i in sprite.pixels.values()]
    problems = []
    if ag.sprite_height(sprite) < min_height:
        problems.append(f"height {ag.sprite_height(sprite)}")
    if sum(1 for share in shares if share >= SWIM_MIN_GROUP_SHARE) < SWIM_MIN_GROUPS:
        problems.append(f"tone groups {[round(share, 2) for share in shares[:4]]}")
    if max(lumas) - min(lumas) < SWIM_MIN_LUMA_SPAN:
        problems.append(f"luma span {max(lumas) - min(lumas):.1f}")
    return problems


def coat_height(sprite: ag.Sprite, ramps: set) -> int:
    """The tallest column of coat (pixels in the asset's own ramps, not the foam), in px: how far the animal stands up
    from what it stands on (or in), measured per column so the body's length in the projection does not count."""
    columns = {}
    for (x, y), index in sprite.pixels.items():
        if ag.ramp_of(index) in ramps:
            columns.setdefault(x, []).append(y)
    return max((max(ys) - min(ys) + 1 for ys in columns.values()), default=0)


def rise_limit(asset: str) -> float:
    """The highest share of its standing height a swimmer's coat may rise out of the water."""
    return SWIM_RISE_ALLOWANCE.get(asset, SWIM_MAX_RISE_SHARE)


def low_in_water_problems(asset: str, swim: ag.Sprite, standing: ag.Sprite) -> list:
    """A swim frame against the same view and age standing: only the head and back clear the water."""
    ramps = set(ag.sprite_spec(asset)["rampAllowlist"])
    rise, stand = coat_height(swim, ramps), coat_height(standing, ramps)
    if stand <= 0:
        return ["no coat standing"]
    if rise <= 0:
        return ["no coat above the water"]
    share = rise / stand
    return [] if share <= rise_limit(asset) else [f"rises {rise} px of {stand} standing ({share:.2f})"]


def truth_images(asset: str) -> list:
    with open(os.path.join(TRUTH, f"{ag.zc.ASSET_IDS[asset]}.json"), encoding="utf-8") as handle:
        return json.load(handle)["images"]


def waterline_problems(sprite: ag.Sprite, truth: dict) -> list:
    """A swim image against its geometry truth: cut at the surface, and drawn down to exactly where the cut projects."""
    problems = []
    if not truth.get("waterline"):
        problems.append("not cut at the waterline")
    elif abs(truth.get("zMin", float("nan"))) > 0.0:
        problems.append(f"lowest point z {truth.get('zMin')} is not the water surface")
    if not sprite.pixels:
        return problems + ["empty"]
    bottom = max(y for _, y in sprite.pixels) + 1  # exclusive, anchor relative, like the truth bbox
    if abs(bottom - truth["bbox"][3]) > WATERLINE_TOL_PX:
        problems.append(f"lowest row {bottom} is not the projected waterline {truth['bbox'][3]}")
    return problems


# D-3652: waders stand in shallows with the surface at their shins. They are not swimmers (no `gaits.swim`, so the
# D-3653 roster leaves them out) and SWIM_MAX_RISE_SHARE does not apply. The swim slot holds the wade pose.
WADERS = ("flamingo",)
# The ramps a wader's legs quantise to: the flamingo's lit legs go pink (4, the body's ramp too), peach (8) or tan (17,
# the bill's too). Colour alone cannot tell a leg, so the shins are found by shape: in the band just above the water
# (WADE_LEG_BAND of the rise, up from the anchor row) a row holds only the shins, 1 to WADE_SHIN_MAX_PX leg-coloured
# pixels, where a body sunk to the surface is wider (the adult flamingo's body is 4 to 6 px, its two shins 1 or 2).
WADE_LEG_RAMPS = {"flamingo": (4, 8, 17)}
WADE_LEG_BAND = 0.3
WADE_SHIN_MAX_PX = 3
# Rise is the wade frame's top above the anchor (the water surface) over the standing frame's top above the anchor (the
# ground). A bird drawn whole on the surface is 1.0; one sunk to its body (no legs out) is below the minimum: the
# flamingo's belly is at 16 of its 36 units (0.56 out with the belly on the surface). Committed (2026-11-22, D-3652):
# adult 0.83 to 0.89, chick 0.83 to 0.88 (5.5 units of water on 17-unit legs, the neck's sway moving the top 1 px).
WADE_MIN_RISE_SHARE = 0.6
WADE_MAX_RISE_SHARE = 0.92


def rise_above_anchor(sprite: ag.Sprite) -> int:
    """Rows from the sprite's top down to the anchor row (exclusive): how high it stands above what it stands on."""
    return -min((y for _, y in sprite.pixels), default=0)


def legs_above_water(asset: str, wade: ag.Sprite) -> bool:
    """A row of bare shins in the band just above the water surface (the anchor row): the body stands clear of it."""
    legs, top = set(WADE_LEG_RAMPS[asset]), -math.ceil(rise_above_anchor(wade) * WADE_LEG_BAND)
    widths = {}
    for (_, y), index in wade.pixels.items():
        if top <= y <= 0 and ag.ramp_of(index) in legs:
            widths[y] = widths.get(y, 0) + 1
    return any(width <= WADE_SHIN_MAX_PX for width in widths.values())


def wade_problems(asset: str, wade: ag.Sprite, standing: ag.Sprite) -> list:
    """A wade frame against the same view and age standing: the body above the water, the legs cut at the shins."""
    if not wade.pixels:
        return ["empty"]
    stand = rise_above_anchor(standing)
    if stand <= 0:
        return ["nothing standing"]
    problems = []
    share = rise_above_anchor(wade) / stand
    if share > WADE_MAX_RISE_SHARE:
        problems.append(f"legs not cut: rises {share:.2f} of standing")
    if share < WADE_MIN_RISE_SHARE:
        problems.append(f"body in the water: rises {share:.2f} of standing")
    if not legs_above_water(asset, wade):
        problems.append("no legs above the water")
    return problems


def wall_sprite(slot: int) -> ag.Sprite:
    object_id = ag.zc.ASSET_IDS[GLASS_WALL]
    return ag.load_sprite(object_id, ag.object_json(object_id)["images"][slot]["path"])


def pane_measures(frame: ag.Sprite, pane: ag.Sprite) -> tuple:
    """(share of the frame's opening the pane covers, pane pixels outside the frame's bbox)."""
    x0, y0, x1, y1 = ag.bbox(frame)
    box = {(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)}
    # the opening: inside the frame's bbox, between its edges along each column (the frame is a parallelogram)
    opening = set()
    for x in range(x0, x1 + 1):
        ys = [y for (px, y) in frame.pixels if px == x]
        if ys:
            opening |= {(x, y) for y in range(min(ys), max(ys) + 1) if (x, y) not in frame.pixels}
    cover = len(opening & pane.mask) / len(opening) if opening else 0.0
    return round(cover, 2), len(pane.mask - box)
