"""Shared, dependency-free helpers for the zoo art pipeline (stdlib only).

Importable from Blender's bundled Python and from `python3 -I`.

Coordinates: *game units* are the engine's world units (one tile = 32 units, one z unit = 1 px).
Projection (rotation 0) is verified against `Translate3DTo2DWithZ`
(src/openrct2/interface/Viewport.cpp:1919):  screen = (y - x, ((x + y) >> 1) - z).
Pixel convention: an image of size W x H has the anchor *world point* project to the continuous
point (ANCHOR_PX, ANCHOR_PX), i.e. the top-left corner of pixel (W/2, H/2). The engine draws image
pixel (i, j) at screen (S.x + x_off + i, S.y + y_off + j), so x_off = -(anchor_x - crop_x).
"""
import struct
import zlib

TILE_UNITS = 32
FLOOR_DIV = 2  # the engine halves (x+y) with a right shift


# Render-spec asset name -> object id (single source for make_all.sh, verify_sprites.py and contact_sheet.py).
ASSET_IDS = {
    "capybara": "zoo.animal.capybara",
    "flamingo": "zoo.animal.flamingo",
    "giant_tortoise": "zoo.animal.giant_tortoise",
    "meerkat": "zoo.animal.meerkat",
    "zebra": "zoo.animal.zebra",
    "otter": "zoo.animal.otter",
    "humboldt_penguin": "zoo.animal.humboldt_penguin",
    "scarlet_macaw": "zoo.animal.scarlet_macaw",
    "kookaburra": "zoo.animal.kookaburra",
    "zookeeper": "zoo.peep_animations.zookeeper",
    "vet": "zoo.peep_animations.vet",
    "fence_wood": "zoo.wall.fence_wood",
    "fence_gate": "zoo.wall.fence_gate",
    "fence_steel": "zoo.wall.fence_steel",
    "fence_rope": "zoo.wall.fence_rope",
    "fence_stone": "zoo.wall.fence_stone",
    "fence_bamboo": "zoo.wall.fence_bamboo",
    "glass_wall": "zoo.wall.glass",
    "net_wall": "zoo.wall.net",
    "net_door": "zoo.wall.net_door",
    "water_trough": "zoo.scenery_small.water_trough",
    "enrichment_log": "zoo.scenery_small.enrichment_log",
    "bush": "zoo.scenery_small.bush",
    "tall_grass": "zoo.scenery_small.tall_grass",
    "rock": "zoo.scenery_small.rock",
    "tree": "zoo.scenery_small.tree",
    "shade_rock": "zoo.scenery_small.shade_rock",
    "perch_post": "zoo.scenery_small.perch_post",
    "perch_branch": "zoo.scenery_small.perch_branch",
    "stall_food": "zoo.ride.food_stall",
    "stall_drink": "zoo.ride.drink_stall",
    "stall_toilets": "zoo.ride.toilets",
    "stall_info": "zoo.ride.info_kiosk",
    "stall_first_aid": "zoo.ride.first_aid",
    "stall_gift": "zoo.ride.gift_shop",
}


# Test-only assets (M10, D-2012): built from art/zoo/fixtures/<asset>.* into FIXTURE_OBJECTS/<id>/, never shipped.
FIXTURE_IDS = {
    "remap_cube": "zoo.test.remap_cube",
}
FIXTURE_OBJECTS = "test/tests/testdata/zoo/objects"


def object_dir(objects_root, asset):
    """Where an asset's packaged object lives: `objects_root/<id>` for a shipped asset, the test data dir for a
    fixture, None for anything else."""
    if asset in ASSET_IDS:
        return f"{objects_root}/{ASSET_IDS[asset]}"
    if asset in FIXTURE_IDS:
        return f"{FIXTURE_OBJECTS}/{FIXTURE_IDS[asset]}"
    return None


def project(x, y, z=0.0):
    """Game screen offset (px, continuous) of a world offset (units) at view rotation 0."""
    return (y - x, (x + y) / 2.0 - z)


def tile_local_to_centered(tx, ty):
    """Tile-local units (0..32) -> units relative to the tile centre (the Blender origin)."""
    return (tx - TILE_UNITS / 2.0, ty - TILE_UNITS / 2.0)


def footprint_corners_px(anchor_px, anchor_world_centered, tiles=(1, 1)):
    """Analytic pixel corners (N,E,S,W order = top,right,bottom,left) of the footprint diamond.

    anchor_world_centered: anchor point in units relative to the footprint centre.
    """
    hx, hy = tiles[0] * TILE_UNITS / 2.0, tiles[1] * TILE_UNITS / 2.0
    ax, ay = project(*anchor_world_centered)
    out = []
    for cx, cy in ((-hx, -hy), (-hx, hy), (hx, hy), (hx, -hy)):  # top, right, bottom, left
        px, py = project(cx, cy)
        out.append((anchor_px[0] + px - ax, anchor_px[1] + py - ay))
    return out


# ---- minimal PNG (8-bit RGBA, non-interlaced) -------------------------------------------------

def _png_lines(path):
    """Decode a PNG to (width, height, bytes per pixel, unfiltered lines, palette, tRNS alphas)."""
    with open(path, "rb") as fh:
        data = fh.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, ihdr, palette, alphas = 8, b"", None, None, b""
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        elif kind == b"PLTE":
            palette = [bytes(body[i:i + 3]) + b"\xff" for i in range(0, len(body), 3)]
        elif kind == b"tRNS":
            alphas = body
    w, h, depth, ctype, _, _, interlace = ihdr
    if depth != 8 or interlace != 0 or ctype not in (2, 3, 6) or (ctype == 3 and palette is None):
        raise ValueError(f"{path}: unsupported PNG (depth={depth} type={ctype} interlace={interlace})")
    bpp = {6: 4, 2: 3, 3: 1}[ctype]
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        ft = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if ft == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pred) & 255
        elif ft != 0:
            raise ValueError(f"{path}: bad filter {ft}")
        prev = line
        rows.append(line)
    return w, h, bpp, rows, palette, alphas


def read_png(path):
    """Return (width, height, rows) where rows is a list of bytearrays of RGBA, 4 bytes per pixel."""
    w, h, bpp, lines, palette, alphas = _png_lines(path)
    rows = []
    for line in lines:
        if bpp == 1:  # palette (game screenshots): index -> RGBA, alpha from tRNS
            rows.append(bytearray(b"".join(
                palette[i][:3] + (bytes((alphas[i],)) if i < len(alphas) else b"\xff") for i in line)))
        elif bpp == 3:
            rgba = bytearray(w * 4)
            for i in range(w):
                rgba[i * 4:i * 4 + 3] = line[i * 3:i * 3 + 3]
                rgba[i * 4 + 3] = 255
            rows.append(rgba)
        else:
            rows.append(line)
    return w, h, rows


def read_png_indexed(path):
    """A paletted PNG (game screenshots) as (width, height, rows of palette indices, [(r, g, b)] * entries)."""
    w, h, bpp, lines, palette, _ = _png_lines(path)
    if bpp != 1:
        raise ValueError(f"{path}: not a paletted PNG")
    return w, h, lines, [tuple(entry[:3]) for entry in palette]


def write_png(path, width, height, rows):
    """Write RGBA rows (bytes-like, 4*width each) as a PNG. Deterministic (fixed compression level)."""
    def chunk(kind, body):
        crc = zlib.crc32(kind + body) & 0xFFFFFFFF
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", crc)

    raw = b"".join(b"\x00" + bytes(r) for r in rows)
    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    with open(path, "wb") as fh:
        fh.write(png)


ALPHA_OPAQUE_MIN = 128  # ImageImporter.cpp:377 treats alpha < 128 as transparent


def opaque_bbox(width, height, rows):
    """(x0, y0, x1, y1) inclusive bbox of pixels the importer keeps, or None if empty."""
    x0, y0, x1, y1 = width, height, -1, -1
    for y, row in enumerate(rows):
        for x in range(width):
            if row[x * 4 + 3] >= ALPHA_OPAQUE_MIN:
                x0, x1 = min(x0, x), max(x1, x)
                y0, y1 = min(y0, y), max(y1, y)
    return None if x1 < 0 else (x0, y0, x1, y1)


def ordered_manifest_images(manifest):
    """Images in packaged table order: per animation (manifest order), frame-major, direction-minor."""
    anims = {}
    for img in manifest["images"]:
        anims.setdefault(img["anim"], {}).setdefault(img["frame"], {})[img["dir"]] = img
    return [anims[a][f][d] for a in anims for f in sorted(anims[a]) for d in sorted(anims[a][f])]


# ---- stalls (M20, D-3001) ---------------------------------------------------------------------------------------
# A stall's image table is set by the paint code (RideObject.cpp, Shop.cpp, Facility.cpp): three preview slots (one
# per ride_type[]), then the car images. A shop draws base + d; a facility draws base + ((d + 2) & 3), so its slots
# hold directions 2, 3, 0, 1, then the door overlays it adds for direction 2 (base + 4) and direction 1 (base + 5).
STALL_PREVIEW_SLOTS = 3
STALL_PREVIEW_SIZE = 112  # NewRide.cpp: a 116 px list cell less its 2 px border on each side
SHOP_BODY_DIRS = (0, 1, 2, 3)
FACILITY_BODY_DIRS = (2, 3, 0, 1)
FACILITY_DOOR_DIRS = (2, 1)


def stall_slots(facility):
    """The packaged table as (anim, dir) per slot, slot 0 first."""
    body = FACILITY_BODY_DIRS if facility else SHOP_BODY_DIRS
    doors = FACILITY_DOOR_DIRS if facility else ()
    return ([("preview", None)] * STALL_PREVIEW_SLOTS + [("stall", d) for d in body] + [("door", d) for d in doors])


def stall_packaged_images(manifest):
    """The manifest images in packaged slot order (the one preview render fills every preview slot)."""
    by_view = {(img["anim"], img["dir"]): img for img in manifest["images"] if img["frame"] == 0}
    previews = [img for img in manifest["images"] if img["anim"] == "preview"]
    if len(previews) != 1:
        raise ValueError(f"{manifest['asset']}: a stall has exactly one preview render, found {len(previews)}")
    out = []
    for anim, d in stall_slots(bool(manifest.get("facility"))):
        img = previews[0] if anim == "preview" else by_view.get((anim, d))
        if img is None:
            raise ValueError(f"{manifest['asset']}: no {anim} render for direction {d}")
        out.append(img)
    return out

