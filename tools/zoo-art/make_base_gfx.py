#!/usr/bin/env python3
"""Generate data/zoo/g1-open: open placeholder base graphics for ZOO_NO_RCT2 mode (no RCT2 data, no Blender).

    python3 -I tools/zoo-art/make_base_gfx.py [--out data/zoo/g1-open]

Output: sheets/*.png (palette-exact RGBA, imported by the engine in standard mode) and manifest.json mapping
g1 indices / `$RCT2:OBJDATA/<file>[i]` images to sprite records. Deterministic. See docs/zoo/BUILD.md.
"""
import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from base_gfx import (bridge, edges, font, monorail, path, peeps, railings, ride_slots, scenery, sheets,  # noqa: E402
                      shop_supports, terrain, track_kind, ui_gfx, water)

# Terrain surface objects: image 0 is the UI icon, 1..6 the smoothing patterns, then 19 slope images per entry.
# (first entry, end, g1 index of the first entry) per run of entries.
SURFACES = {
    "grass": {"icon": 5579, "patterns": 28959, "ranges": ((0, 3, 1915), (3, 23, 2663))},
    "sand": {"icon": 5580, "patterns": 28983, "ranges": ((0, 3, 2086),)},
}
EDGE_ROCK_ICON = 5593                    # rct2.terrain_edge.rock image 0 (UI icon)
# rct2.terrain_edge.rock image offsets -> g1: (first offset, last offset, g1 index of the first); the rest are LGX
EDGE_ROCK_RUNS = ((0, 43, 1579), (48, 75, 1627), (77, 77, 1656), (79, 83, 1658))
GUEST_FIRST, GUEST_LAST = 6409, 11228    # rct2.peep_animations.guest animation images
GUEST_WALKING = (6409, 6433, 6457, 6481, 6505, 6537)  # 24-image walking blocks (6 frames x 4 facings)
GUEST_HANGING = (6813, 6824)             # direction independent (Paint.Peep.cpp)
HANDYMAN_FIRST, HANDYMAN_LAST = 11261, 11440
HANDYMAN_WALKING = 11261
HANDYMAN_HANGING = (11289, 11300)
# Mechanic and security guard (rct2.peep_animations.mechanic / .security image lists): the core staff tabs stay in
# zoo parks (D-2115), so they draw the shared staff figure; the uniform colour is a runtime remap (D-2514).
MECHANIC_FIRST, MECHANIC_LAST, MECHANIC_WALKING, MECHANIC_HANGING = 11441, 11880, (11441,), (11469, 11480)
SECURITY_FIRST, SECURITY_LAST, SECURITY_WALKING, SECURITY_HANGING = 11881, 11972, (11881, 11949), (11909, 11920)
TARMAC_IMAGES = 51                       # $RCT2:OBJDATA/TARMAC.DAT[0..50]
RAILINGS_FIRST, RAILING_IMAGES = 73, 14  # rct2.footpath_railings.wood railingsImage + 0..13
BRIDGE_FIRST, BRIDGE_IMAGES = 109, 59    # bridgeImage + 0..58
BLANK_TILE = 3123                        # SPR_BLANK_TILE: BlankTilesPaint, every tile beyond the map edge
BLANK_TILE_COLOUR = 10                   # black: the darkest palette entry an image can use (0..9 are reserved)


def surface_tones():
    return {"grass": terrain.tones(), "sand": terrain.sand_tones()}


def surface_prefix(surface):
    return "terrain" if surface == "grass" else f"terrain.{surface}"   # grass keeps its M5 sprite ids


def build_terrain():
    """Slope images of every surface: {name: sprite}, {surface: {entry: [names]}}."""
    named, entry_sprites = {}, {}
    for surface, tones in surface_tones().items():
        for entry, tone in tones.items():
            for offset in range(terrain.IMAGES_PER_ENTRY):
                name = f"{surface_prefix(surface)}.e{entry}.s{offset}"
                named[name] = terrain.render(offset, tone)
                entry_sprites.setdefault(surface, {}).setdefault(entry, []).append(name)
    return named, entry_sprites


def build_patterns():
    """Six smoothing patterns per surface, from its normal entry's texture (raw: they are drawn through a mask)."""
    named = {f"pattern.{surface}.{level}": terrain.render_pattern(level, tones[0])
             for surface, tones in surface_tones().items() for level in range(terrain.PATTERN_COUNT)}
    named.update(build_masks())
    return named


def build_surface_icons():
    return {f"icon.{surface}": terrain.render_icon(tones[0]) for surface, tones in surface_tones().items()}


def surface_ranges(entry_sprites):
    out = []
    for surface, spec in SURFACES.items():
        out.append({"start": spec["icon"], "sprites": [f"icon.{surface}"]})
        out.append({"start": spec["patterns"],
                    "sprites": [f"pattern.{surface}.{level}" for level in range(terrain.PATTERN_COUNT)]})
        for first, end, g1_start in spec["ranges"]:
            out.append({"start": g1_start,
                        "sprites": [n for e in range(first, end) for n in entry_sprites[surface][e]]})
    return out


def build_blank_tile():
    """A flat tile's footprint in opaque black. Painted beyond the map edge; without it, stale pixels stay there."""
    rows, w, h, xo, yo = terrain.render(0, terrain.tones()[0])
    black = [[None if index is None else BLANK_TILE_COLOUR for index in row] for row in rows]
    return {"blank.tile": (black, w, h, xo, yo)}


def build_edges():
    named = {f"edge.rock.{offset}": sprite for offset, sprite in sorted(edges.rock_images().items())}
    named["edge.rock.icon"] = edges.render_icon()
    return named


def edge_ranges():
    out = [{"start": EDGE_ROCK_ICON, "sprites": ["edge.rock.icon"]}]
    for first, last, g1 in EDGE_ROCK_RUNS:
        out.append({"start": g1, "sprites": [f"edge.rock.{o}" for o in range(first, last + 1)]})
    return out


WATER_MASK, WATER_OVERLAY, WATER_OFFSETS = 5048, 5053, 5   # Paint.Surface.h SPR_WATER_MASK / SPR_WATER_OVERLAY


def build_water():
    named = {f"water.mask.{o}": water.render_mask(o) for o in range(WATER_OFFSETS)}
    named.update({f"water.overlay.{o}": water.render_overlay(o) for o in range(WATER_OFFSETS)})
    return named


def water_ranges():
    return [{"start": WATER_MASK, "sprites": [f"water.mask.{o}" for o in range(WATER_OFFSETS)]},
            {"start": WATER_OVERLAY, "sprites": [f"water.overlay.{o}" for o in range(WATER_OFFSETS)]}]


def build_masks():
    return {f"mask.{edge}.{offset}": edges.render_mask(edge, offset)
            for edge in edges.MASK_BASES for offset in range(terrain.IMAGES_PER_ENTRY)}


def mask_ranges():
    return [{"start": base, "sprites": [f"mask.{edge}.{o}" for o in range(terrain.IMAGES_PER_ENTRY)]}
            for edge, base in edges.MASK_BASES.items()]


def build_path():
    named = {f"path.tarmac.{i}": path.render(i) for i in range(TARMAC_IMAGES)}
    named.update({f"railing.wood.{i}": sprite for i, sprite in railings.images().items()})
    named.update({f"bridge.wood.{i}": sprite for i, sprite in bridge.images().items()})
    named.update(shop_supports.images())   # stall floors; the stall supports reuse the bridge sprites (D-2520)
    return named


BOUNDARY_FENCES = 22872                  # SPR_TERRAIN_BOUNDARY_FENCES_1..6 (Paint.Surface.h)
SCENERY_FILES = {"WFW1.DAT": "wall.wfw1", "WPF.DAT": "wall.wpf", "PKENT1.DAT": "entrance.pkent1",
                 "BURGB.DAT": "shop.burgb"}


def build_scenery():
    """Walls, the boundary fence, the park entrance and the burger bar (D-2515)."""
    named = {f"wall.wfw1.{i}": s for i, s in scenery.walls("wfw1").items()}
    named.update({f"wall.wpf.{i}": s for i, s in scenery.walls("wpf").items()})
    named.update({f"fence.boundary.{i}": s for i, s in scenery.boundary_fences().items()})
    named.update({f"entrance.pkent1.{i}": s for i, s in scenery.entrance_images().items()})
    named.update({f"shop.burgb.{i}": s for i, s in scenery.shop_images().items()})
    return named


def scenery_objdata(named):
    out = {}
    for file, prefix in SCENERY_FILES.items():
        count = len([n for n in named if n.startswith(prefix + ".")])
        out[file] = [{"start": 0, "sprites": [f"{prefix}.{i}" for i in range(count)]}]
    return out


def tarmac_ranges():
    """TARMAC.DAT: the surface (0..50), the wood railings (73..86) and the box supports and decks (109..167).
    The queue railings and banners (87..108) are out of scope (D-2505)."""
    return [{"start": 0, "sprites": [f"path.tarmac.{i}" for i in range(TARMAC_IMAGES)]},
            {"start": RAILINGS_FIRST, "sprites": [f"railing.wood.{i}" for i in range(RAILING_IMAGES)]},
            {"start": BRIDGE_FIRST, "sprites": [f"bridge.wood.{i}" for i in range(BRIDGE_IMAGES)]}]


def build_peeps():
    named = {}
    for hat, who in ((False, "guest"), (True, "staff")):
        for d in range(4):
            named[f"{who}.stand.{d}"] = peeps.figure(d, 0, False, hat)
            for f in range(peeps.FRAMES):
                named[f"{who}.walk.{f}.{d}"] = peeps.figure(d, f, True, hat)
    return named


def peep_sequence(who, first, last, walking_starts, hanging):
    """Sprite ids for every g1 index in [first, last]."""
    out = []
    for index in range(first, last + 1):
        if hanging[0] <= index <= hanging[1]:
            out.append(f"{who}.stand.0")
            continue
        d = (index - first) % 4
        start = next((s for s in walking_starts if s <= index < s + 24), None)
        out.append(f"{who}.walk.{(index - start) // 4}.{d}" if start is not None else f"{who}.stand.{d}")
    return out


MONORAIL_TRUTH = os.path.join(HERE, "..", "..", "docs", "zoo", "audit", "m22b-monorail-paint-truth.json")
# The monorail's track, support and station drawers (M22b step 15, base_gfx/monorail.py). Its entrance slots are the
# plain station's, drawn by ride_slots (D-3217).
MONORAIL_DRAWERS = monorail.drawers
MONORAIL_DRAWN_ELSEWHERE = frozenset({"entrance"})


def build_track(truth, drawers):
    """The procedural `track` kind (D-3224): ({sprite name: sprite}, g1 blocks) for every id of the paint truth but the
    entrance slots, or nothing while no drawer is registered."""
    return track_kind.build(truth, drawers, MONORAIL_DRAWN_ELSEWHERE) if drawers else ({}, [])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default=os.path.join(HERE, "..", "..", "data", "zoo", "g1-open"))
    out = os.path.abspath(parser.parse_args().out)
    os.makedirs(out, exist_ok=True)

    terrain_named, entry_sprites = build_terrain()
    terrain_named.update(build_blank_tile())
    terrain_named.update(build_surface_icons())
    terrain_named.update(build_water())
    ui_named, ui_ranges = ui_gfx.build()
    scenery_named = build_scenery()
    truth = track_kind.load_truth(MONORAIL_TRUTH)
    track_named, track_ranges = build_track(truth, MONORAIL_DRAWERS(truth))
    records = {}
    for filename, named in (("terrain.png", terrain_named), ("edges.png", build_edges()),
                            ("path.png", build_path()), ("peeps.png", build_peeps()),
                            ("scenery.png", scenery_named),
                            ("rides.png", ride_slots.images()), ("track.png", track_named),
                            ("ui.png", ui_named)):
        records.update(sheets.pack(named, out, filename))
    records.update(sheets.pack(build_patterns(), out, "smoothing.png", raw=True))
    font_named, fonts = font.build()
    records.update(sheets.pack(font_named, out, "font.png"))

    g1 = surface_ranges(entry_sprites) + edge_ranges() + mask_ranges() + water_ranges()
    g1.append({"start": BLANK_TILE, "sprites": ["blank.tile"]})
    g1.append({"start": GUEST_FIRST,
               "sprites": peep_sequence("guest", GUEST_FIRST, GUEST_LAST, GUEST_WALKING, GUEST_HANGING)})
    g1.append({"start": HANDYMAN_FIRST,
               "sprites": peep_sequence("staff", HANDYMAN_FIRST, HANDYMAN_LAST, (HANDYMAN_WALKING,), HANDYMAN_HANGING)})
    for first, last, walking, hanging in ((MECHANIC_FIRST, MECHANIC_LAST, MECHANIC_WALKING, MECHANIC_HANGING),
                                          (SECURITY_FIRST, SECURITY_LAST, SECURITY_WALKING, SECURITY_HANGING)):
        g1.append({"start": first, "sprites": peep_sequence("staff", first, last, walking, hanging)})
    g1.extend(ui_ranges)
    objdata = {"TARMAC.DAT": tarmac_ranges(), **scenery_objdata(scenery_named)}
    g1.append({"start": BOUNDARY_FENCES, "sprites": [f"fence.boundary.{i}" for i in range(6)]})
    g1.extend(shop_supports.g1_ranges())
    g1.extend(ride_slots.g1_ranges())   # the carousel's floor, fences, entrance and exit (M22a, D-3217)
    g1.extend(track_ranges)             # the monorail's track, supports, station and entrance (M22b, D-3224)

    # Sprites with no pixels (a surface seen edge-on) have no record: leave those slots null (blank).
    def blank_missing(ranges):
        return [{"start": r["start"], "sprites": [n if records.get(n) else None for n in r["sprites"]]} for r in ranges]

    g1 = blank_missing(g1)
    objdata = {file: blank_missing(ranges) for file, ranges in objdata.items()}

    manifest = {
        "version": 1,
        "description": "Open placeholder base graphics for ZOO_NO_RCT2 mode (generated by tools/zoo-art/make_base_gfx.py)",
        "sprites": {name: records[name] for name in sorted(records) if records[name] is not None},
        "g1": g1,
        "objdata": objdata,
        # Sprite-font glyphs by fonts.dat offset (style * glyphCount + slot), overlaid in open mode (D-2518).
        "fonts": fonts,
    }
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=1, sort_keys=False)
        fh.write("\n")
    print(f"wrote {len(manifest['sprites'])} sprites, {sum(len(r['sprites']) for r in g1)} g1 slots -> {out}")


if __name__ == "__main__":
    main()
