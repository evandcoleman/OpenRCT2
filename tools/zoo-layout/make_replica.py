#!/usr/bin/env python3
"""Writes replica v1, the Bronx Zoo laid out on its real paths, water and outlines (docs/zoo/replica/REFERENCE.md).

    python3 -I tools/zoo-layout/make_replica.py [out_dir]     # default: data/zoo/replica
    REPLICA_DEBUG=<dir> python3 -I tools/zoo-layout/make_replica.py   # also write the OSM overlay PNGs there

Writes bronx-v1.json, bronx-v1-height.png and bronx-v1.todo.md. Stdlib only and deterministic. Read the layout with
`openrct2-cli zoo buildpark data/zoo/replica/bronx-v1.json out.park`. The frozen bronx-v0 lives in
test/tests/testdata/zoo/layouts/.

Sources (M29, D-3770..D-3772). The OSM extract in docs/zoo/replica/sources gives the footways, water polygons and landuse;
the elevation grid and the OSM building boxes sit beside it. Gates, house tables, the v0 pens and kiosks are transcribed from
REFERENCE.md sections 3 to 6 (replica/tables.py). Pens, buildings and kiosks sit on the 160x160 grid at 10 m a tile.

Pieces. Paths follow the OSM footways (replica/paths.py), cut around the v0 pens and reserved footprints; the Bronx River
crossings are straight bridge decks (replica/bridges.py), the Wild Asia approach one added by hand. Water bodies are OSM
polygons with the shore rings of D-3775 (replica/water.py, terrain.py). The v0 pens grow over their zone outlines
(replica/pens.py). Trees are scattered from OSM landuse and inside pens (replica/vegetation.py, palette.py).

Terrain. Metres above sea level become land steps (1.5 m a step). Water bodies are dug to level-2 and their banks come down
the shore rings (ring 1 at the level, ring k at most level+2(k-1)). Pens follow the terrain (M25b, D-3714). Only what needs
level ground is flat: each pen's gate tile, pool and fixtures, every footprint, the entrance and the kiosks. A path tile may
only slope along its own straight run (D-3707), so corners and junctions are flat. Before it writes, the script checks the
result against the loader's own rules (a Python port of shore, settling and pin) and stops on any mismatch.
"""
import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from replica import debug, emit, monorail, park as parklib, track, validate, vegetation  # noqa: E402
from replica.tables import BRONX_META, SIZE  # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
LOW = 2


def greyscale_for(height, low, high):
    k = height - low
    value = -(-k * 255 // (high - low))
    assert 0 <= value <= 255 and low + (value * (high - low)) // 255 == height, (height, low, high)
    return value


def png_bytes(rows):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def zone_stats(park):
    from replica import outlines
    out = []
    for z in outlines.ZONES:
        pens = [p for p in park.pens if p["zone"] == z.id]
        tiles = sum(len(p["tiles"]) for p in pens)
        target = outlines.source_tiles(z)
        out.append({"id": z.id, "name": z.name, "tiles": tiles, "target": target, "share": tiles / target, "pens": len(pens),
                    "pen_ids": [p["id"] for p in pens], "lost": getattr(park, "overlap_loss", {}).get(z.id, 0)})
    return out


def build():
    """The laid-out park, its heights and settled slopes. Exits with the problems when the design does not hold."""
    park = parklib.Park()
    park.lay_network()
    park.lay_paths()
    park.lay_shops()
    park.grow_pens()
    if park.failures:
        sys.exit("\n".join(park.failures))
    park.prune_stubs()
    park.claim_pen_flats()
    queue = park.queue_tiles  # laid apart from the walking paths, but they are footpath to the terrain and the checks
    park.paths = park.paths | queue
    park.runs = validate.runs_of(park.paths - queue) + validate.runs_of(queue)
    heights = park.terrain()
    if park.failures:
        sys.exit("\n".join(park.failures))
    grid, slopes, problems = validate.check(park, heights)
    if problems:
        if os.environ.get("REPLICA_DEBUG"):
            debug.write_overlays(park, heights, os.environ["REPLICA_DEBUG"])
        sys.exit("replica design problems:\n  " + "\n  ".join(problems))
    park.grid = grid  # the settled terrain the check accepted, for tests and overlays
    try:
        park.ride = monorail.plan(park, grid, slopes)
    except track.NoSolution as e:
        sys.exit(f"replica monorail: no valid route on the settled terrain: {e}")
    ride_problems = monorail.problems(park, grid, slopes)
    if ride_problems:
        sys.exit("replica monorail problems:\n  " + "\n  ".join(ride_problems))
    park.fit_foliage(slopes)
    park.footprints = vegetation.footprint_entries(park)
    return park, heights, slopes


def write(out_dir, park, heights):
    """Writes the three files of a built park into out_dir. Returns the number of scatter regions."""
    high = max(heights.values()) + (max(heights.values()) % 2)
    rows = [[greyscale_for(heights[(py + 1, px + 1)], LOW, high) for px in range(SIZE - 2)] for py in range(SIZE - 2)]
    scatter = vegetation.scatter_entries()
    layout = emit.layout_json(park, heights, LOW, high, scatter, BRONX_META)  # before any file opens: a problem leaves the old files whole
    todo = emit.todo_text(park, {"zones": zone_stats(park)})
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, f"{BRONX_META['stem']}-height.png"), "wb") as f:
        f.write(png_bytes(rows))
    with open(os.path.join(out_dir, f"{BRONX_META['stem']}.json"), "w") as f:
        json.dump(layout, f, indent=1)
        f.write("\n")
    with open(os.path.join(out_dir, f"{BRONX_META['stem']}.todo.md"), "w") as f:
        f.write(todo)
    return len(scatter)


def main():
    out_dir = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "data", "zoo", "replica"))
    park, heights, slopes = build()
    try:
        scatter_count = write(out_dir, park, heights)
    except vegetation.ScatterProblem as problem:
        sys.exit(f"scatter: {problem}")
    populated = sum(1 for p in park.pens if p["species"])
    hilly = [p["id"] for p in park.pens if any(slopes[t] for t in p["tiles"])]
    print(f"{len(hilly)} pens stand on sloped ground: {', '.join(hilly)}")
    print(f"wrote {out_dir}: {len(park.pens)} pens ({populated} populated, {len(park.pens) - populated} empty), "
          f"{len(park.reserved)} reserved, {len(park.footprints)} footprints, {len(park.shops)} kiosks, {len(park.paths)} path tiles, "
          f"{len(park.decks)} bridges, {scatter_count} scatter regions")
    if os.environ.get("REPLICA_DEBUG"):
        for path in debug.write_overlays(park, heights, os.environ["REPLICA_DEBUG"]):
            print("overlay", path)


if __name__ == "__main__":
    main()
