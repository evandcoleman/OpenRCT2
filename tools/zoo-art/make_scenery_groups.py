"""Write the zoo scenery groups (M17, D-2713): three scenery-window tabs for the zoo's scenery and walls.

Each group is a `scenery_group` object under data/zoo/objects whose `entries` list its members and whose two images
(the tab icon and the object-selection preview) are composed from the members' own sprites at 1:1, so the icons
need no render and stay in the game palette. The stone fence stands for the fences because it has no remap
colour: the window draws a tab icon remapped to its own colour. Idempotent.

    python3 -I tools/zoo-art/make_scenery_groups.py [data/zoo/objects]
"""

import json
import os
import sys
from dataclasses import dataclass

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import zoo_common as zc  # noqa: E402

TAB_WIDTH, TAB_HEIGHT = 31, 27  # the scenery window's tab widget
CROP = 20  # a fence panel is wider than a tab; the icon shows its middle


@dataclass(frozen=True)
class Piece:
    object_id: str
    x: int  # where the sprite's top-left goes on the icon canvas
    y: int
    crop: bool = False
    crop_size: int = 20  # the square kept by a crop
    crop_top: bool = False  # keep the top of the sprite (the kiosk's roof and sign) rather than its middle


@dataclass(frozen=True)
class Group:
    object_id: str
    name: str
    priority: int
    entries: tuple
    pieces: tuple


# D-3600: RCT2's trees, shrubs, hedges and flower beds, and its fences and walls, ride in the zoo's own two groups, so
# the scenery window shows one plants tab and one fences tab. Every member of the four RCT2 groups is listed: none is a
# door (D-3601: the "g" walls are the same fences without the slope flag, and no member carries the door flag).
RCT2_PLANTS = (
    "rct2.scenery_small.tic",
    "rct2.scenery_small.tlc",
    "rct2.scenery_small.tmc",
    "rct2.scenery_small.tmp",
    "rct2.scenery_small.titc",
    "rct2.scenery_small.tghc",
    "rct2.scenery_small.tac",
    "rct2.scenery_small.tghc2",
    "rct2.scenery_small.tcj",
    "rct2.scenery_small.tmbj",
    "rct2.scenery_small.tcf",
    "rct2.scenery_small.tcl",
    "rct2.scenery_small.trf",
    "rct2.scenery_small.trf2",
    "rct2.scenery_small.tel",
    "rct2.scenery_small.tap",
    "rct2.scenery_small.tsp",
    "rct2.scenery_small.tmzp",
    "rct2.scenery_small.tcrp",
    "rct2.scenery_small.tbp",
    "rct2.scenery_small.tlp",
    "rct2.scenery_small.twp",
    "rct2.scenery_small.tas",
    "rct2.scenery_small.tmg",
    "rct2.scenery_small.tww",
    "rct2.scenery_small.tsb",
    "rct2.scenery_small.tvl",
    "rct2.scenery_small.tcy",
    "rct2.scenery_small.tns",
    "rct2.scenery_small.twn",
    "rct2.scenery_small.tce",
    "rct2.scenery_small.tco",
    "rct2.scenery_small.thl",
    "rct2.scenery_small.tcc",
    "rct2.scenery_small.tf1",
    "rct2.scenery_small.tf2",
    "rct2.scenery_small.tct",
    "rct2.scenery_small.th1",
    "rct2.scenery_small.th2",
    "rct2.scenery_small.tpm",
    "rct2.scenery_small.tropt1",
    "rct2.scenery_small.ts0",
    "rct2.scenery_small.ts1",
    "rct2.scenery_small.ts2",
    "rct2.scenery_small.ts3",
    "rct2.scenery_small.ts4",
    "rct2.scenery_small.ts5",
    "rct2.scenery_small.ts6",
    "rct2.scenery_small.tef",
    "rct2.scenery_small.tal",
    "rct2.scenery_small.tsq",
    "rct2.scenery_small.tht",
    "rct2.scenery_small.tcb",
    "rct2.scenery_small.tdm",
    "rct2.scenery_small.tsd",
    "rct2.scenery_small.torn1",
    "rct2.scenery_small.torn2",
    "rct2.scenery_small.tgs",
    "rct2.scenery_small.tus",
    "rct2.scenery_small.tbc",
    "rct2.scenery_small.tsc",
    "rct2.scenery_small.twf",
    "rct2.scenery_small.tsh0",
    "rct2.scenery_small.tsh1",
    "rct2.scenery_small.tsh2",
    "rct2.scenery_small.tsh3",
    "rct2.scenery_small.tsh4",
    "rct2.scenery_small.tsh5",
    "rct2.scenery_small.tdf",
    "rct2.scenery_small.tsh",
    "rct2.scenery_small.thrs",
    "rct2.scenery_small.tstd",
    "rct2.scenery_small.tbr",
    "rct2.scenery_small.ttf",
    "rct2.scenery_wall.whg",
    "rct2.scenery_wall.whgg",
    "rct2.scenery_wall.wch",
    "rct2.scenery_wall.wchg",
    "rct2.scenery_small.tck",
    "rct2.scenery_small.tg1",
    "rct2.scenery_small.tg2",
    "rct2.scenery_small.tg3",
    "rct2.scenery_small.tg4",
    "rct2.scenery_small.tg5",
    "rct2.scenery_small.tg6",
    "rct2.scenery_small.tg7",
    "rct2.scenery_small.tg8",
    "rct2.scenery_small.tg9",
    "rct2.scenery_small.tg10",
    "rct2.scenery_small.tg11",
    "rct2.scenery_small.tg12",
    "rct2.scenery_small.tg13",
    "rct2.scenery_small.tg14",
    "rct2.scenery_small.tg15",
    "rct2.scenery_small.tg16",
    "rct2.scenery_small.tg17",
    "rct2.scenery_small.tg18",
    "rct2.scenery_small.tg19",
    "rct2.scenery_small.tg20",
    "rct2.scenery_small.tg21"
)

RCT2_FENCES = (
    "rct2.scenery_wall.wmf",
    "rct2.scenery_wall.wmfg",
    "rct2.scenery_wall.wsw",
    "rct2.scenery_wall.wswg",
    "rct2.scenery_wall.wfw1",
    "rct2.scenery_wall.wfwg",
    "rct2.scenery_wall.wpf",
    "rct2.scenery_wall.wpfg",
    "rct2.scenery_wall.wsw1",
    "rct2.scenery_wall.wsw2",
    "rct2.scenery_wall.wbr1",
    "rct2.scenery_wall.wbrg",
    "rct2.scenery_wall.wbr2",
    "rct2.scenery_wall.wbr3",
    "rct2.scenery_wall.wallmm16",
    "rct2.scenery_wall.wallmm17"
)

GROUPS = (
    Group("zoo.scenery_group.plants", "Trees & Plants", 1,
          ("zoo.scenery_small.bush", "zoo.scenery_small.rock", "zoo.scenery_small.tall_grass", "zoo.scenery_small.tree")
          + RCT2_PLANTS,
          (Piece("zoo.scenery_small.rock", 12, 0), Piece("zoo.scenery_small.tall_grass", 0, 2),
           Piece("zoo.scenery_small.bush", 5, 6))),
    Group("zoo.scenery_group.fences", "Fences & Walls", 2,
          ("zoo.wall.fence_bamboo", "zoo.wall.fence_gate", "zoo.wall.fence_rope", "zoo.wall.fence_steel",
           "zoo.wall.fence_stone", "zoo.wall.fence_wood") + RCT2_FENCES,
          (Piece("zoo.wall.fence_stone", 0, 0, crop=True),)),
    Group("zoo.scenery_group.care", "Care & Enrichment", 3,
          ("zoo.scenery_small.enrichment_log", "zoo.scenery_small.water_trough"),
          (Piece("zoo.scenery_small.enrichment_log", 0, 0), Piece("zoo.scenery_small.water_trough", 9, 5))),
    # M21 (D-3101): the exhibit pieces, researched together (Habitats).
    Group("zoo.scenery_group.exhibits", "Exhibits", 4,
          ("zoo.scenery_small.perch_branch", "zoo.scenery_small.perch_post", "zoo.scenery_small.shade_rock",
           "zoo.wall.glass", "zoo.wall.net", "zoo.wall.net_door"),
          (Piece("zoo.wall.glass", 0, 0, crop=True), Piece("zoo.scenery_small.perch_branch", 9, 3),
           Piece("zoo.scenery_small.shade_rock", 0, 8))),
    # M23 (D-3315): the paid-encounter hatch, researched on its own (shown as Care & enrichment).
    Group("zoo.scenery_group.encounters", "Encounters", 5, ("zoo.wall.encounter_kiosk",),
          (Piece("zoo.wall.encounter_kiosk", 0, 0, crop=True, crop_size=26, crop_top=True),)),
)


def first_sprite(objects_root: str, object_id: str) -> tuple:
    path = os.path.join(objects_root, object_id)
    image = json.load(open(os.path.join(path, "object.json")))["images"][0]
    return zc.read_png(os.path.join(path, image["path"]))


def crop_middle(width: int, height: int, rows: list, size: int = CROP, top: bool = False) -> tuple:
    bbox = zc.opaque_bbox(width, height, rows)
    x0 = max(0, (bbox[0] + bbox[2] + 1 - size) // 2)
    y0 = bbox[1] if top else max(0, (bbox[1] + bbox[3] + 1 - size) // 2)
    w, h = min(size, width - x0), min(size, height - y0)
    return w, h, [bytes(r[x0 * 4:(x0 + w) * 4]) for r in rows[y0:y0 + h]]


def compose(objects_root: str, pieces: tuple) -> tuple:
    """Paints the pieces in order (later ones in front) and trims to the opaque box: (width, height, rows)."""
    canvas = [bytearray(TAB_WIDTH * 4) for _ in range(TAB_HEIGHT)]
    for piece in pieces:
        w, h, rows = first_sprite(objects_root, piece.object_id)
        if piece.crop:
            w, h, rows = crop_middle(w, h, rows, piece.crop_size, piece.crop_top)
        for y in range(h):
            for x in range(w):
                px = rows[y][x * 4:x * 4 + 4]
                cx, cy = piece.x + x, piece.y + y
                if px[3] >= zc.ALPHA_OPAQUE_MIN and cx < TAB_WIDTH and cy < TAB_HEIGHT:
                    canvas[cy][cx * 4:cx * 4 + 4] = px
    x0, y0, x1, y1 = zc.opaque_bbox(TAB_WIDTH, TAB_HEIGHT, canvas)
    return x1 - x0 + 1, y1 - y0 + 1, [bytes(r[x0 * 4:(x1 + 1) * 4]) for r in canvas[y0:y1 + 1]]


def award_icons(folder: str) -> list:
    """The award icons make_award_icons.py keeps after the care group's own two images (D-3561), carried over so a
    rerun of this script does not drop them."""
    path = os.path.join(folder, "object.json")
    if not os.path.isfile(path):
        return []
    with open(path) as fh:
        images = json.load(fh).get("images", [])
    return [e for e in images[2:] if e.get("path", "").startswith("images/award_")]


def write_group(objects_root: str, group: Group) -> None:
    folder = os.path.join(objects_root, group.object_id)
    os.makedirs(os.path.join(folder, "images"), exist_ok=True)
    width, height, rows = compose(objects_root, group.pieces)
    zc.write_png(os.path.join(folder, "images", "tab.png"), width, height, rows)
    # Centred in the tab; the object-selection preview draws image 1 at its own offset.
    icon = {"path": "images/tab.png", "x": (TAB_WIDTH - width) // 2, "y": (TAB_HEIGHT - height) // 2 + 1}
    obj = {
        "id": group.object_id,
        "authors": ["Blackpaw Studio"],
        "version": "1.0",
        "sourceGame": ["custom"],
        "objectType": "scenery_group",
        "properties": {"priority": group.priority, "entries": list(group.entries)},
        "images": [icon, dict(icon)] + award_icons(folder),
        "strings": {"name": {"en-GB": group.name}},
    }
    with open(os.path.join(folder, "object.json"), "w") as fh:
        json.dump(obj, fh, indent=2)
        fh.write("\n")


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    objects_root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "..", "..", "data", "zoo", "objects")
    for group in GROUPS:
        write_group(objects_root, group)
        print(f"wrote {group.object_id}")


main()
