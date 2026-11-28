"""Shared, dependency-free helpers for the zoo art pipeline (stdlib only).

Importable from Blender's bundled Python and from `python3 -I`.

Coordinates: *game units* are the engine's world units (one tile = 32 units, one z unit = 1 px).
Projection (rotation 0) is verified against `Translate3DTo2DWithZ`
(src/openrct2/interface/Viewport.cpp:1919):  screen = (y - x, ((x + y) >> 1) - z).
Pixel convention: an image of size W x H has the anchor *world point* project to the continuous
point (ANCHOR_PX, ANCHOR_PX), i.e. the top-left corner of pixel (W/2, H/2). The engine draws image
pixel (i, j) at screen (S.x + x_off + i, S.y + y_off + j), so x_off = -(anchor_x - crop_x).
"""
import os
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
    "giraffe": "zoo.animal.giraffe",
    "otter": "zoo.animal.otter",
    "humboldt_penguin": "zoo.animal.humboldt_penguin",
    "ring_tailed_lemur": "zoo.animal.ring_tailed_lemur",
    "red_panda": "zoo.animal.red_panda",
    "red_kangaroo": "zoo.animal.red_kangaroo",
    "lion": "zoo.animal.lion",
    "elephant": "zoo.animal.elephant",
    "gorilla": "zoo.animal.gorilla",
    "white_rhino": "zoo.animal.white_rhino",
    "tiger": "zoo.animal.tiger",
    "polar_bear": "zoo.animal.polar_bear",
    "hippo": "zoo.animal.hippo",
    "nile_crocodile": "zoo.animal.nile_crocodile",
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
    "encounter_kiosk": "zoo.wall.encounter_kiosk",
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
    "carousel": "zoo.ride.carousel",
    "monorail": "zoo.ride.monorail",
    # M24b: the aquarium's window icons, merged into the aquarium (tank icons, its last images) and the four tank
    # species (image 0); the id is the primary target (package_parkobj.package_icons).
    "aquarium": "zoo.ride.aquarium",
    "aquarium_icons": "zoo.ride.aquarium",
    # M26 (D-3746): one 3 x 3 exhibit-house shell per theme, and the display icons, merged into the theme objects (kind
    # icons after the house's own images) and the D-3735 species (after every other image, `display.icon`); the id is
    # the primary target.
    "house_reptile": "zoo.ride.house_reptile",
    "house_bird": "zoo.ride.house_bird",
    "house_nocturnal": "zoo.ride.house_nocturnal",
    "house_small_mammal": "zoo.ride.house_small_mammal",
    "house_jungle": "zoo.ride.house_jungle",
    "house_icons": "zoo.ride.house_reptile",
    # M27: the display-only species' icons, each its species' image 0 (staged while the species object does not
    # exist, merge_target). Packaging reads only the objects root from the id, and the guards class an asset by its
    # id, so it is the reptile house's (as house_icons), not a species'.
    "display_icons": "zoo.ride.house_reptile",
}


# Test-only assets (M10, D-2012): built from art/zoo/fixtures/<asset>.* into FIXTURE_OBJECTS/<id>/, never shipped.
FIXTURE_IDS = {
    "remap_cube": "zoo.test.remap_cube",
}
FIXTURE_OBJECTS = "test/tests/testdata/zoo/objects"
# Staged packaging (M26): art for an object that does not exist yet is packaged into STAGED/<id>/ (its PNGs and a stub
# object.json holding only the id and the images array, flagged "staged"), outside the installed objects. Once the
# object exists under the objects root, make_all.sh packages into it instead and the stage is stale.
STAGED = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "art", "zoo", "staged"))


def packaged_dir(objects_root, object_id, staged=STAGED):
    """Where an object's packaged art is: `objects_root/<id>` when that object exists, else `staged/<id>` when the
    art was staged for it, else `objects_root/<id>` (so a missing object fails where it is expected)."""
    real = os.path.join(objects_root, object_id)
    if os.path.isfile(os.path.join(real, "object.json")):
        return real
    stage = os.path.join(staged, object_id)
    if os.path.isfile(os.path.join(stage, "object.json")):
        return stage
    return real


STAGED_NOTE = ("staged art (M26): the object does not exist yet; at merge, append these images to it in this order, or "
               "re-run tools/zoo-art/make_all.sh for its assets once it exists")


def merge_target(objects_root, object_id, staged=STAGED):
    """(dir, object) that art merged into `object_id` goes to: the object itself when it exists, else its stage (a stub
    holding only the id and the images, created when missing)."""
    import json
    real = os.path.join(objects_root, object_id)
    folder = real if os.path.isfile(os.path.join(real, "object.json")) else os.path.join(staged, object_id)
    path = os.path.join(folder, "object.json")
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as fh:
            return folder, json.load(fh)
    os.makedirs(folder, exist_ok=True)
    return folder, {"id": object_id, "staged": STAGED_NOTE, "images": []}


def object_dir(objects_root, asset):
    """Where an asset's packaged object lives: `objects_root/<id>` for a shipped asset, the test data dir for a
    fixture, None for anything else."""
    if asset in ASSET_IDS:
        return packaged_dir(objects_root, ASSET_IDS[asset])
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


# ---- views per kind (M22b) ---------------------------------------------------------------------------------------
# Every kind but the vehicle is drawn in the four view directions; a vehicle is drawn at the engine's 32 yaws.
DIRECTION_COUNT = {"vehicle": 32}
DEFAULT_DIRECTION_COUNT = 4


def direction_count(kind):
    """How many view directions (yaws, for a vehicle) a sprite set of `kind` has."""
    return DIRECTION_COUNT.get(kind, DEFAULT_DIRECTION_COUNT)


# D-3225: the monorail's running surface is this many world units under the car's engine path (track base +
# subposition z + the ride type's VehicleZOffset). The track renderer (base_gfx/track_kind.py drawers) and the car
# renderer (vehicle_kind.py, the model's wheels and bogies) both import it; each guard checks its own art against the
# engine path, never track art against car art. 0 until the art step measures the beam against the car's bogies.
RAIL_TOP_BELOW_PATH = 0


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


def table_order(anims, appended, dirs=4):
    """(animation names in packaged table order, index of the dung slot or None). `anims` is [(name, frames)] in
    render order. An animation in `appended` (D-3610: one a species gains after its first art pass, such as the
    capybara's swim) is packaged after the dung pile, which keeps the index every land animal has for it, so no image
    before it moves (D-2010). With nothing appended the order is the render order and the dung pile goes last."""
    base = [name for name, _ in anims if name not in appended]
    late = [name for name, _ in anims if name in appended]
    if not late:
        return base, None
    frames = dict(anims)
    return base + late, sum(frames[name] * dirs for name in base)


def table_offsets(anims, appended, dirs=4):
    """{animation: first image index} in the packaged table (see table_order)."""
    order, dung = table_order(anims, appended, dirs)
    frames, offsets, at = dict(anims), {}, 0
    for name in order:
        if at == dung:
            at += 1
        offsets[name] = at
        at += frames[name] * dirs
    return offsets


def manifest_animations(manifest):
    """{anim: {frame: {dir: img}}} in render order."""
    anims = {}
    for img in manifest["images"]:
        anims.setdefault(img["anim"], {}).setdefault(img["frame"], {})[img["dir"]] = img
    return anims


def _image_counts(anims):
    return [(name, sum(len(dirs) for dirs in frames.values())) for name, frames in anims.items()]


def ordered_manifest_images(manifest):
    """Rendered images in packaged table order: per animation (render order, appended animations last), frame-major,
    direction-minor. The dung pile is not rendered and not listed (packaged_indices places each image)."""
    anims = manifest_animations(manifest)
    order, _ = table_order(_image_counts(anims), set(manifest.get("appended", [])), dirs=1)
    return [anims[a][f][d] for a in order for f in sorted(anims[a]) for d in sorted(anims[a][f])]


def packaged_indices(manifest):
    """The table index of each of ordered_manifest_images: its position, plus one past the dung slot (D-3610)."""
    anims = manifest_animations(manifest)
    counts = _image_counts(anims)
    order, dung = table_order(counts, set(manifest.get("appended", [])), dirs=1)
    offsets = table_offsets(counts, set(manifest.get("appended", [])), dirs=1)
    return [offsets[a] + i for a in order for i in range(dict(counts)[a])]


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



# ---- flat rides: the carousel (M22a) ------------------------------------------------------------------------------
# paint/track/gentle/MerryGoRound.cpp draws, for a rotation offset r in 0..127 (128 steps a revolution):
#   the structure   base + (r & 31): 32 frames cover a quarter turn, so the structure repeats every 90 degrees;
#   rider pair i    base + 32 + ((kMerryGoRoundRiderOffsets[i] + r) % 128 - 13), skipped unless that is in 0..67
#                   (an unsigned subtraction: steps 0..12 wrap past 67). Offsets {0, 32, 64, 96, 16, 48, 80, 112}: eight
#                   mount positions 45 degrees apart, each carrying two riders (peep i*2 with the primary shirt remap,
#                   peep i*2+1 with the secondary).
# So a rider image shows the pair at mount step p = k + 13 and the riders behind the column (steps 81..127, 0..12)
# are never drawn. The world angle of step p, atan2(y, x) at view rotation 0, is CAROUSEL_STEP0_DEG + p * 360 / 128:
# step 48 faces the viewer (+x +y, 45 degrees) and the drawn steps 13..80 are the front half. Increasing steps turn
# the ride counter-clockwise seen from above. View rotation adds 32 steps (MerryGoRound.cpp: rotation << 5).
CAROUSEL_STEPS = 128
CAROUSEL_ROTATION_FRAMES = 32
CAROUSEL_RIDER_FRAMES = 68
CAROUSEL_FIRST_RIDER_STEP = 13
CAROUSEL_RIDER_OFFSETS = (0, 32, 64, 96, 16, 48, 80, 112)
CAROUSEL_STEP0_DEG = -90.0
CAROUSEL_MOUNT_SPACING = 16  # steps between neighbouring mount positions (45 degrees)
FLATRIDE_PREVIEW_SLOTS = 3


def carousel_rider_frame(rotation_offset, rider_offset):
    """The rider image index (0..67) MerryGoRound.cpp draws for a rider pair, or None when it skips it."""
    k = ((rider_offset + rotation_offset) % CAROUSEL_STEPS - CAROUSEL_FIRST_RIDER_STEP) & 0xFFFFFFFF
    return k if k < CAROUSEL_RIDER_FRAMES else None


def carousel_rider_step(frame):
    """The mount step a rider image shows."""
    return frame + CAROUSEL_FIRST_RIDER_STEP


def carousel_step_angle(step):
    """World angle in degrees (atan2(y, x), view rotation 0) of mount step `step`."""
    return CAROUSEL_STEP0_DEG + step * 360.0 / CAROUSEL_STEPS


def carousel_structure_frame_for_rider(frame):
    """The structure frame drawn under a rider image whose pair sits on an even mount (offsets 0, 32, 64, 96)."""
    return carousel_rider_step(frame) % CAROUSEL_ROTATION_FRAMES


def flatride_slots():
    """The packaged table as (anim, frame) per slot: 3 previews, 32 structure frames, 68 rider frames."""
    return ([("preview", 0)] * FLATRIDE_PREVIEW_SLOTS
            + [("structure", f) for f in range(CAROUSEL_ROTATION_FRAMES)]
            + [("riders", k) for k in range(CAROUSEL_RIDER_FRAMES)])


def flatride_packaged_images(manifest):
    """The manifest images in packaged slot order (the one preview render fills every preview slot)."""
    by_slot = {(img["anim"], img["frame"]): img for img in manifest["images"] if img["anim"] != "preview"}
    previews = [img for img in manifest["images"] if img["anim"] == "preview"]
    if len(previews) != 1:
        raise ValueError(f"{manifest['asset']}: a flat ride has exactly one preview render, found {len(previews)}")
    out = []
    for anim, frame in flatride_slots():
        img = previews[0] if anim == "preview" else by_slot.get((anim, frame))
        if img is None:
            raise ValueError(f"{manifest['asset']}: no {anim} render for frame {frame}")
        out.append(img)
    return out


# ---- the aquarium house: a building drawn one tile column at a time (M24c, D-3420) ------------------------------

BUILDING_VIEWS = 4
BUILDING_TILES = 9
BUILDING_PREVIEW_SLOTS = 3
# Each tile of the 3 x 3 piece by its screen position index (TrackPaint.h kTrackMap3x3 maps a sequence to it): the
# tile's corner as a view-space offset (units) from the centre tile's corner, as the flatTrack3x3 sequences lie in
# direction 0 (TED.FlatRide.h). 1 is the top of the screen, 3 the right, 6 the left, 7 the bottom.
BUILDING_TILE_OFFSETS = ((0, 0), (-32, -32), (-32, 0), (-32, 32), (0, -32), (0, 32), (32, -32), (32, 32), (32, 0))


def building_slots():
    """The packaged table as (anim, view, tile) per slot: 3 previews, then each view's nine tile slices."""
    return ([("preview", 0, 0)] * BUILDING_PREVIEW_SLOTS
            + [("slice", v, p) for v in range(BUILDING_VIEWS) for p in range(BUILDING_TILES)])


def building_slot(view, tile):
    """The packaged index of a view's tile slice (the paint code's image offset from the first preview)."""
    return BUILDING_PREVIEW_SLOTS + view * BUILDING_TILES + tile


def building_packaged_images(manifest):
    """The manifest images in packaged slot order (the one preview render fills every preview slot)."""
    by_slot = {(img["dir"], img["tile"]): img for img in manifest["images"] if img["anim"] == "slice"}
    previews = [img for img in manifest["images"] if img["anim"] == "preview"]
    if len(previews) != 1:
        raise ValueError(f"{manifest['asset']}: a building has exactly one preview render, found {len(previews)}")
    out = []
    for anim, view, tile in building_slots():
        img = previews[0] if anim == "preview" else by_slot.get((view, tile))
        if img is None:
            raise ValueError(f"{manifest['asset']}: no slice for view {view}, tile {tile}")
        out.append(img)
    return out


def building_tile_column(tile):
    """(x0, x1, bottom) of a tile's diamond in screen px relative to the centre tile's top corner: its left and right
    vertices' x and its bottom vertex's y."""
    ox, oy = BUILDING_TILE_OFFSETS[tile]
    sx, sy = (int(v) for v in project(ox, oy))  # exact: the offsets are whole tiles
    return sx - TILE_UNITS, sx + TILE_UNITS, sy + TILE_UNITS


def building_draw_order():
    """Tile indices back to front, as the engine's painter sorts tile columns of equal height: by x + y in view space,
    then y."""
    return sorted(range(BUILDING_TILES), key=lambda p: (sum(BUILDING_TILE_OFFSETS[p]), BUILDING_TILE_OFFSETS[p][1]))
