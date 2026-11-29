"""Overlay PNGs for REPLICA_DEBUG=<dir> (M29 S8b): the generator's park over the OSM it was drawn from, at tile scale.

Layers, bottom to top: height shading, OSM landuse (woods, lawn, plaza), OSM water polygons (blue), the raw OSM footways
(orange lines), the emitted path network (white), bridge decks (yellow), pens (red populated, orange empty), reserved
footprints and houses (purple), kiosks and the entrance (gold). One PNG per area, and the whole park.
"""
import os
import struct
import zlib

from . import osm, vegetation, paths as netpaths

SCALE = 8
AREAS = {  # name: (x0, y0, x1, y1) in tiles
    "overview": (0, 0, 120, 160),
    "bronx-river-gate": (58, 24, 96, 60),
    "wild-asia": (50, 45, 96, 145),
    "wild-asia-bridge": (66, 52, 94, 74),
    "wooded-path": (41, 69, 69, 93),  # the path with the most woods around it, centred on (55, 81)
    "bison-and-tiger": (40, 20, 90, 75),
    "african-plains": (0, 80, 60, 130),
}
LAYERS = {"woods": (40, 110, 50), "lawn": (110, 170, 90), "plaza": (190, 190, 200)}


def png_bytes(rows):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def tile_colours(park, heights):
    hi = max(heights.values()) if heights else 2
    col = {}
    for (x, y), h in heights.items():
        shade = 70 + int(110 * (h - 2) / max(hi - 2, 1))
        col[(x, y)] = (shade, min(shade + 10, 255), max(shade - 40, 0))
    for name, tiles in vegetation.landuse_classes().items():
        for t in tiles:
            col[t] = LAYERS[name]
    for b in park.bodies:
        for t in b.tiles:
            col[t] = (40, 90, 210)
    for t in osm.water_tiles():
        col.setdefault(t, (90, 130, 220))
    for f in osm.load_features("footways"):
        if netpaths.keep_footway(f):
            for line in osm.lines(f):
                pts = [osm.tile_of(p) for p in line]
                for a, b in zip(pts, pts[1:]):
                    for t in osm.line_tiles(a, b):
                        col[t] = (235, 150, 40)
    for t in park.paths:
        col[t] = (245, 245, 245)
    for d in park.decks:
        for t in d.tiles:
            col[t] = (255, 225, 30)
    for p in park.pens:
        for t in p["tiles"]:
            col[t] = (200, 60, 60) if p["species"] else (235, 140, 60)
    for r in park.reserved:
        for t in r["tiles"]:
            col[t] = (150, 90, 200)
    for s in park.shops:
        col[s["tile"]] = (255, 215, 0)
    for t in park.entrance_tiles:
        col[t] = (255, 215, 0)
    return col


def write_overlays(park, heights, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    col = tile_colours(park, heights)
    paths_written = []
    for name, (x0, y0, x1, y1) in AREAS.items():
        rows = []
        for y in range(y0, y1 + 1):
            line = []
            for x in range(x0, x1 + 1):
                c = col.get((x, y), (20, 20, 24))
                line.extend([c] * SCALE)
            rows.extend([line] * SCALE)
        path = os.path.join(out_dir, f"{name}.png")
        with open(path, "wb") as f:
            f.write(png_bytes(rows))
        paths_written.append(path)
    return paths_written
