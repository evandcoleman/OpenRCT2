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

from base_gfx import edges, path, peeps, sheets, terrain, ui_gfx  # noqa: E402

TERRAIN_ICON = 5579                      # rct2.terrain_surface.grass image 0 (UI icon)
TERRAIN_ENTRY_RANGES = ((0, 3, 1915), (3, 23, 2663))  # (first entry, end, g1 index of first entry)
EDGE_ROCK_BASE = 1579                    # rct2.terrain_edge.rock: g1 1579.. = edge image offsets 0..43
GUEST_FIRST, GUEST_LAST = 6409, 11228    # rct2.peep_animations.guest animation images
GUEST_WALKING = (6409, 6433, 6457, 6481, 6505, 6537)  # 24-image walking blocks (6 frames x 4 facings)
GUEST_HANGING = (6813, 6824)             # direction independent (Paint.Peep.cpp)
HANDYMAN_FIRST, HANDYMAN_LAST = 11261, 11440
HANDYMAN_WALKING = 11261
HANDYMAN_HANGING = (11289, 11300)
TARMAC_IMAGES = 51                       # $RCT2:OBJDATA/TARMAC.DAT[0..50]
BLANK_TILE = 3123                        # SPR_BLANK_TILE: BlankTilesPaint, every tile beyond the map edge
BLANK_TILE_COLOUR = 10                   # black: the darkest palette entry an image can use (0..9 are reserved)


def build_terrain():
    named, entry_sprites = {}, {}
    for entry, tone in terrain.tones().items():
        for offset in range(terrain.IMAGES_PER_ENTRY):
            name = f"terrain.e{entry}.s{offset}"
            named[name] = terrain.render(offset, tone)
            entry_sprites.setdefault(entry, []).append(name)
    return named, entry_sprites


def build_blank_tile():
    """A flat tile's footprint in opaque black. Painted beyond the map edge; without it, stale pixels stay there."""
    rows, w, h, xo, yo = terrain.render(0, terrain.tones()[0])
    black = [[None if index is None else BLANK_TILE_COLOUR for index in row] for row in rows]
    return {"blank.tile": (black, w, h, xo, yo)}


def build_edges():
    named = {}
    for e, edge in enumerate(("bottomleft", "bottomright")):
        for kind in range(5):
            named[f"edge.rock.{e * 5 + kind}"] = edges.render(edge, kind)
    return named


def build_path():
    return {f"path.tarmac.{i}": path.render(i) for i in range(TARMAC_IMAGES)}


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default=os.path.join(HERE, "..", "..", "data", "zoo", "g1-open"))
    out = os.path.abspath(parser.parse_args().out)
    os.makedirs(out, exist_ok=True)

    terrain_named, entry_sprites = build_terrain()
    terrain_named.update(build_blank_tile())
    ui_named, ui_ranges = ui_gfx.build()
    records = {}
    for filename, named in (("terrain.png", terrain_named), ("edges.png", build_edges()),
                            ("path.png", build_path()), ("peeps.png", build_peeps()),
                            ("ui.png", ui_named)):
        records.update(sheets.pack(named, out, filename))

    g1 = [{"start": TERRAIN_ICON, "sprites": ["terrain.e0.s0"]}]
    for first, end, g1_start in TERRAIN_ENTRY_RANGES:
        g1.append({"start": g1_start,
                   "sprites": [n for e in range(first, end) for n in entry_sprites[e]]})
    g1.append({"start": BLANK_TILE, "sprites": ["blank.tile"]})
    g1.append({"start": EDGE_ROCK_BASE, "sprites": [f"edge.rock.{i}" for i in range(10)]})
    g1.append({"start": GUEST_FIRST,
               "sprites": peep_sequence("guest", GUEST_FIRST, GUEST_LAST, GUEST_WALKING, GUEST_HANGING)})
    g1.append({"start": HANDYMAN_FIRST,
               "sprites": peep_sequence("staff", HANDYMAN_FIRST, HANDYMAN_LAST, (HANDYMAN_WALKING,), HANDYMAN_HANGING)})
    g1.extend(ui_ranges)
    objdata = {"TARMAC.DAT": [{"start": 0, "sprites": [f"path.tarmac.{i}" for i in range(TARMAC_IMAGES)]}]}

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
    }
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh, indent=1, sort_keys=False)
        fh.write("\n")
    print(f"wrote {len(manifest['sprites'])} sprites, {sum(len(r['sprites']) for r in g1)} g1 slots -> {out}")


if __name__ == "__main__":
    main()
