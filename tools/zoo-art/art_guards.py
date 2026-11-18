"""Art guards on the committed packaged objects (M14, D-2402). Stdlib only; run with `python3 -I`.

The guards read `data/zoo/objects/<id>/images/*.png` exactly as the engine imports them (the PNGs are already
quantised to the palette) and place each image at its packaged `x`/`y` offset, so two sprites compare as the game
draws them over the same anchor. They need no Blender and no `build/zoo-art`, so the unittest suites that use them
(`test_art_guards.py`) can run on any checkout.

A sprite set is one (asset, age) pair: `meerkat` or `meerkat/juvenile`. Each set has four view frames (frame 0 of
its walk, of walking for a peep, or of the scenery pose, in directions 0..3) and a readability frame (frame 0 of
idle in its tallest view, walking for a peep, the scenery pose for scenery), as verify_sprites.readability_frame
picks it.
"""
import json
import os
import re
import sys
from functools import lru_cache
from typing import NamedTuple

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
OBJECTS = os.path.join(ROOT, "data", "zoo", "objects")
ART = os.path.join(ROOT, "art", "zoo")
DIRECTIONS = range(4)
JUVENILE = "juvenile"


class Sprite(NamedTuple):
    """One packaged image placed at its anchor offset: `pixels` maps anchor-relative (x, y) to a palette index."""
    path: str
    width: int
    height: int
    pixels: dict

    @property
    def mask(self) -> frozenset:
        return frozenset(self.pixels)


class SpriteSet(NamedTuple):
    asset: str
    age: str  # "adult" or "juvenile"
    kind: str  # "animal", "peep" or "scenery"
    views: tuple  # four Sprites, direction 0..3
    readability: Sprite

    @property
    def name(self) -> str:
        return self.asset if self.age == "adult" else f"{self.asset}/{self.age}"


@lru_cache(maxsize=1)
def palette_index() -> dict:
    return {rgb: i for i, rgb in enumerate(zp.standard_palette())}


@lru_cache(maxsize=None)
def object_json(object_id: str, objects_root: str = OBJECTS) -> dict:
    with open(os.path.join(objects_root, object_id, "object.json"), encoding="utf-8") as handle:
        return json.load(handle)


@lru_cache(maxsize=None)
def sprite_spec(asset: str) -> dict:
    with open(os.path.join(ART, f"{asset}.sprite.json"), encoding="utf-8") as handle:
        return json.load(handle)


def asset_kind(asset: str) -> str:
    object_id = zc.ASSET_IDS[asset]
    if object_id.startswith("zoo.animal."):
        return "animal"
    if object_id.startswith("zoo.peep_animations."):
        return "peep"
    if object_id.startswith("zoo.scenery_small."):
        return "scenery"
    return "wall"


@lru_cache(maxsize=None)
def load_sprite(object_id: str, path: str, objects_root: str = OBJECTS) -> Sprite:
    """The packaged image `path` of `object_id`, placed at its x/y offset, as palette indices."""
    entry = next(e for e in object_json(object_id, objects_root)["images"] if e["path"] == path)
    width, height, rows = zc.read_png(os.path.join(objects_root, object_id, path))
    index_of = palette_index()
    pixels = {}
    for j, row in enumerate(rows):
        for i in range(width):
            px = row[i * 4:i * 4 + 4]
            if px[3] >= zc.ALPHA_OPAQUE_MIN:
                pixels[(entry["x"] + i, entry["y"] + j)] = index_of[tuple(px[:3])]
    return Sprite(path, width, height, pixels)


def image_path(asset: str, anim: str, frame: int, direction: int, age: str = "adult", zoom: int = 0) -> str:
    zoom_part = f"_z{zoom}" if zoom else ""
    age_part = f"_{JUVENILE}" if age == JUVENILE else ""
    return f"images/{asset}{zoom_part}{age_part}_{anim}_f{frame:02d}_d{direction}.png"


def view_anim(kind: str) -> str:
    return {"animal": "walk", "peep": "walking", "scenery": "scenery"}[kind]


def readability_anim(kind: str) -> str:
    return {"animal": "idle", "peep": "walking", "scenery": "scenery"}[kind]


def sprite_height(sprite: Sprite) -> int:
    ys = [y for _, y in sprite.pixels]
    return max(ys) - min(ys) + 1 if ys else 0


def readability_sprite(asset: str, age: str = "adult", zoom: int = 0) -> Sprite:
    """Frame 0 of the readability animation in its tallest view (ties go to the lowest direction)."""
    kind = asset_kind(asset)
    object_id = zc.ASSET_IDS[asset]
    zoom0 = [load_sprite(object_id, image_path(asset, readability_anim(kind), 0, d, age)) for d in DIRECTIONS]
    best = max(DIRECTIONS, key=lambda d: (sprite_height(zoom0[d]), -d))
    if zoom == 0:
        return zoom0[best]
    return load_sprite(object_id, image_path(asset, readability_anim(kind), 0, best, age, zoom))


def has_juvenile(asset: str) -> bool:
    return "juvenile" in sprite_spec(asset)


def sprite_set(asset: str, age: str = "adult") -> SpriteSet:
    kind = asset_kind(asset)
    object_id = zc.ASSET_IDS[asset]
    views = tuple(load_sprite(object_id, image_path(asset, view_anim(kind), 0, d, age)) for d in DIRECTIONS)
    return SpriteSet(asset, age, kind, views, readability_sprite(asset, age))


def all_sprite_sets() -> list:
    """Every animal (adult and juvenile), both staff and the scenery objects; walls are compared as fence rows."""
    sets = []
    for asset in zc.ASSET_IDS:
        kind = asset_kind(asset)
        if kind == "wall":
            continue
        sets.append(sprite_set(asset))
        if kind == "animal" and has_juvenile(asset):
            sets.append(sprite_set(asset, JUVENILE))
    return sets


# ---- tone groups (the same grouping verify_sprites uses for readability, D-2008) -------------------------------------

def tone_group(index: int) -> tuple:
    """(ramp, third) for the 12-shade ramps 10..225 and the primary remap ramp 243..254; every other palette index
    is its own group. The packaged images carry remap pixels where verify_sprites' renders still have grey, so the
    primary remap ramp groups like any other ramp ("primary", third)."""
    if 10 <= index <= 225:
        return ((index - 10) // 12, ((index - 10) % 12) // 4)
    if 243 <= index <= 254:
        return ("primary", (index - 243) // 4)
    return (index, None)


def ramp_of(index: int) -> "int | str":
    """The 12-shade ramp an index sits in (0 = the grey ramp 10..21), or the remap channel name."""
    kind = zp.index_type(index)
    if kind != "normal":
        return kind
    if 10 <= index <= 225:
        return (index - 10) // 12
    return f"index{index}"


def tone_shares(sprite: Sprite) -> dict:
    counts = {}
    for index in sprite.pixels.values():
        group = tone_group(index)
        counts[group] = counts.get(group, 0) + 1
    total = len(sprite.pixels)
    return {group: n / total for group, n in counts.items()} if total else {}


def tone_difference(a: Sprite, b: Sprite) -> float:
    """Half the L1 distance between the two tone-group distributions (D-2113)."""
    sa, sb = tone_shares(a), tone_shares(b)
    return sum(abs(sa.get(g, 0.0) - sb.get(g, 0.0)) for g in set(sa) | set(sb)) / 2


def silhouette_difference(a: Sprite, b: Sprite) -> float:
    """1 - IoU of the two anchor-aligned opaque masks."""
    ma, mb = a.mask, b.mask
    union = len(ma | mb)
    return 1.0 - len(ma & mb) / union if union else 0.0


def luma_of(index: int) -> float:
    return zp.luma(zp.standard_palette()[index])


# ---- re-usable sprite measurements ------------------------------------------------------------------------------------

def bbox(sprite: Sprite) -> tuple:
    xs = [x for x, _ in sprite.pixels]
    ys = [y for _, y in sprite.pixels]
    return (min(xs), min(ys), max(xs), max(ys))

