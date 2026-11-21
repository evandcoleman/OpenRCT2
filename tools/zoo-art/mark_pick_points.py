#!/usr/bin/env python3
"""Draws the click points of a D-3580 pick capture over its screenshot (stdlib only, no PIL).

    mark_pick_points.py <capture.png> <points.json> <out.png> [scale]

`points.json` is written by `ZooAnimalPick.WritesThePickCapture` (ZOO_PICK_CAPTURE=<dir>): points in the capture's own
pixels, each with the entity a click there resolves to. The output is the capture magnified by `scale` (default 6, nearest
neighbour, so native pixels stay square), with one square per point: green where the click resolves to an animal, blue
where it resolves to a guest.
"""
import json
import struct
import sys
import zlib

COLOURS = {"capybara": (0, 200, 0), "meerkat": (255, 150, 0), "guest": (40, 90, 255)}


def read_png(path):
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
    pos, chunks, plte = 8, [], None
    width = height = depth = ctype = None
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos : pos + 4])
        kind = data[pos + 4 : pos + 8]
        body = data[pos + 8 : pos + 8 + length]
        if kind == b"IHDR":
            width, height, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert interlace == 0 and depth == 8, "only 8-bit non-interlaced PNGs"
        elif kind == b"PLTE":
            plte = body
        elif kind == b"IDAT":
            chunks.append(body)
        pos += 12 + length
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(b"".join(chunks))
    stride = width * channels
    rows, prev = [], bytearray(stride)
    for y in range(height):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1 : (y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - channels] if i >= channels else 0
            b = prev[i]
            c = prev[i - channels] if i >= channels else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        rows.append(line)
        prev = line
    pixels = []
    for line in rows:
        row = []
        for x in range(width):
            px = line[x * channels : (x + 1) * channels]
            if ctype == 3:
                i = px[0] * 3
                row.append(tuple(plte[i : i + 3]))
            elif ctype in (0, 4):
                row.append((px[0],) * 3)
            else:
                row.append(tuple(px[:3]))
        pixels.append(row)
    return pixels


def write_png(path, pixels):
    height, width = len(pixels), len(pixels[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in pixels)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    out += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(out)


def main():
    capture, points_path, out = sys.argv[1:4]
    scale = int(sys.argv[4]) if len(sys.argv) > 4 else 6
    pixels = read_png(capture)
    points = json.load(open(points_path))["points"]
    big = [[px for px in row for _ in range(scale)] for row in pixels for _ in range(scale)]
    for p in points:
        colour = COLOURS.get(p["resolved"], (255, 0, 0))
        cx, cy = p["x"] * scale + scale // 2, p["y"] * scale + scale // 2
        for dy in range(-1, 2):
            for dx in range(-1, 2):
                if 0 <= cy + dy < len(big) and 0 <= cx + dx < len(big[0]):
                    big[cy + dy][cx + dx] = colour
    write_png(out, big)


if __name__ == "__main__":
    main()
