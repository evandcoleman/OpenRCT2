"""Art guards for every ground-pen species (S0 of the new-species work). Stdlib only; run with `python3 -I`.

Built on art_guards, in the style of aviary_guards and water_guards:

  roster      WALKERS lists every pen walker; `pen_species_in_assets` reads the same set from art/zoo/assets.txt, so a
              species added to the art but not to WALKERS (or the reverse) fails test_land_guards;
  distinct    each walker is told apart from every other sprite set in the roster (the birds, staff and scenery
              included), view for view (art_guards.confusable_frames: silhouette and DISTINCT_MIN_COLOUR_DE);
  readable    every view of every walker, adult and juvenile, is big enough and has light-to-dark structure;
  no crop     no image has an opaque pixel on its canvas edge: an edge pixel means the render was cut off.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import art_guards as ag  # noqa: E402
import aviary_guards as vg  # noqa: E402

WALKERS = ("capybara", "flamingo", "giant_tortoise", "meerkat", "zebra", "otter", "humboldt_penguin",
           "ring_tailed_lemur", "red_panda", "giraffe", "red_kangaroo", "lion", "elephant", "gorilla", "white_rhino", "tiger", "polar_bear",
           "hippo", "nile_crocodile")
ASSETS_TXT = os.path.join(ag.ART, "assets.txt")

READ_MIN_HEIGHT = 3  # px; calibrated on the committed walkers: the smallest (meerkat pup, side views) is 3 tall
READ_MIN_GROUPS = 2
READ_MIN_GROUP_SHARE = 0.06  # calibrated on the committed walkers (2026-11-21): the weakest second tone is 0.07
READ_MIN_LUMA_SPAN = 64.0


def pen_species_in_assets() -> list:
    """Every animal asset in assets.txt that lives in a ground pen (all but the aviary birds)."""
    with open(ASSETS_TXT, encoding="utf-8") as handle:
        assets = [line.strip() for line in handle if line.strip()]
    return [a for a in assets if a in ag.zc.ASSET_IDS and ag.asset_kind(a) == "animal" and a not in vg.BIRDS]


def age_sets(asset: str) -> list:
    sets = [("adult", ag.sprite_set(asset))]
    if ag.has_juvenile(asset):
        sets.append((ag.JUVENILE, ag.sprite_set(asset, ag.JUVENILE)))
    return sets


def roster_pairs() -> list:
    """Every (walker set, other set) pair from different assets, each unordered pair once."""
    everything = ag.all_sprite_sets()
    pairs = []
    for i, a in enumerate(everything):
        for b in everything[i + 1:]:
            if a.asset != b.asset and (a.asset in WALKERS or b.asset in WALKERS):
                pairs.append((a, b))
    return pairs


def readability_problems(sprite: ag.Sprite) -> list:
    if not sprite.pixels:
        return ["empty"]
    shares = sorted(ag.tone_shares(sprite).values(), reverse=True)
    lumas = [ag.luma_of(i) for i in sprite.pixels.values()]
    problems = []
    if ag.sprite_height(sprite) < READ_MIN_HEIGHT:
        problems.append(f"height {ag.sprite_height(sprite)}")
    if sum(1 for share in shares if share >= READ_MIN_GROUP_SHARE) < READ_MIN_GROUPS:
        problems.append(f"tone groups {[round(share, 2) for share in shares[:4]]}")
    if max(lumas) - min(lumas) < READ_MIN_LUMA_SPAN:
        problems.append(f"luma span {max(lumas) - min(lumas):.1f}")
    return problems


def crop_problems(canvas: tuple, opaque: dict) -> list:
    """Opaque pixels on the edge of a canvas of (width, height) whose anchor is at (width // 2, height // 2), given
    as anchor-relative (x, y) keys: a pixel there means the render was cut off by the canvas."""
    width, height = canvas
    left, top = -(width // 2), -(height // 2)
    right, bottom = left + width - 1, top + height - 1
    edge = sorted(p for p in opaque if p[0] in (left, right) or p[1] in (top, bottom))
    return [f"{len(edge)} opaque edge pixels, first at {edge[0]}"] if edge else []


def image_crop_problems(asset: str) -> list:
    """['<path>: ...'] for every zoom-0 image of `asset` with an opaque pixel on its render canvas edge. The canvas is
    the sprite spec's renderSize, anchored at its centre (render_sprites.anchor_px); zoom sprites are resamples of it."""
    object_id = ag.zc.ASSET_IDS[asset]
    canvas = tuple(ag.sprite_spec(asset)["renderSize"])
    problems = []
    for entry in ag.object_json(object_id)["images"]:
        if re.search(r"_z\d", entry["path"]):
            continue
        problems += [f"{entry['path']}: {p}"
                     for p in crop_problems(canvas, ag.load_sprite(object_id, entry["path"]).pixels)]
    return problems
