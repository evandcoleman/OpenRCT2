"""Review sheet for exhibit houses (M26, D-3746): each house's four views as the engine draws them (the nine tile
slices back to front), then its window icons, at native pixels and scaled up nearest-neighbour. Stdlib only.

  python3 -I tools/zoo-art/house_sheet.py --out sheet.png --scale 3 zoo.ride.aquarium zoo.ride.house_reptile ...
  python3 -I tools/zoo-art/house_sheet.py --out icons.png --scale 3 --icons-only zoo.animal.gorilla ...

Objects are read where make_all.sh packaged them: data/zoo/objects/<id>, or art/zoo/staged/<id> while the object
itself does not exist yet (zoo_common.packaged_dir). Views sit on a grass ground, icons on the ride window's page
colour (aquarium_icon_guards.page_colour), so both are judged against what they are drawn on in the game.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import aquarium_icon_guards as aig  # noqa: E402
import stall_guards as sg  # noqa: E402
import zoo_common as zc  # noqa: E402
import zoo_palette as zp  # noqa: E402

GRASS = zp.standard_palette()[zp.RAMP_FIRST + zp.RAMP_SIZE * 5 + 5]
GAP = 8
VIEW_BOX = (200, 196)  # a view's cell: the 3 x 3 house is 192 px wide at zoom 0, up to 96 + 32 above the anchor
ICON_BOX = 28


def view_pixels(object_dir, obj, view):
    out = {}
    for tile in zc.building_draw_order():
        entry = obj["images"][zc.building_slot(view, tile)]
        out.update({(x + entry["x"], y + entry["y"]): rgb for (x, y), rgb in sg.load_image(object_dir, entry).items()})
    return out


def icon_entries(obj):
    return [e for e in obj.get("images", []) if e.get("path", "").startswith("images/icon_")]


def is_building(obj):
    return len(obj.get("images", [])) >= len(zc.building_slots()) and obj.get("objectType", "ride") == "ride"


def row_for(object_id, objects, icons_only):
    """[(kind, pixels)] for one object: its four views (unless icons_only), then its icons."""
    folder = zc.packaged_dir(objects, object_id)
    _, obj = sg.load_object(os.path.basename(folder), os.path.dirname(folder))
    cells = []
    if not icons_only and is_building(obj):
        cells += [("view", view_pixels(folder, obj, v)) for v in range(zc.BUILDING_VIEWS)]
    cells += [("icon", {(x + e["x"], y + e["y"]): rgb for (x, y), rgb in sg.load_image(folder, e).items()})
              for e in icon_entries(obj)]
    return cells


def compose(rows):
    """One RGBA canvas: a row per object, each cell on its ground."""
    def cell_size(kind):
        return VIEW_BOX if kind == "view" else (ICON_BOX, ICON_BOX)

    widths = [sum(cell_size(k)[0] + GAP for k, _ in row) + GAP for row in rows]
    heights = [max((cell_size(k)[1] for k, _ in row), default=0) + GAP for row in rows]
    w, h = max(widths), sum(heights) + GAP
    canvas = [[(40, 40, 40)] * w for _ in range(h)]
    page = aig.page_colour()
    y0 = GAP
    for row, rh in zip(rows, heights):
        x0 = GAP
        for kind, px in row:
            cw, ch = cell_size(kind)
            ground = GRASS if kind == "view" else page
            for y in range(ch):
                for x in range(cw):
                    canvas[y0 + y][x0 + x] = ground
            if kind == "view":
                # the anchor (the centre tile's top corner) is two tiles above the footprint's bottom vertex
                ax, ay = cw // 2, ch - 2 * zc.TILE_UNITS - 4
            else:
                ax, ay = 2, 2
            for (x, y), rgb in px.items():
                cx, cy = x0 + ax + x, y0 + ay + y
                if x0 <= cx < x0 + cw and y0 <= cy < y0 + ch:
                    canvas[cy][cx] = rgb
            x0 += cw + GAP
        y0 += rh
    return w, h, canvas


def scaled_rows(w, h, canvas, scale):
    rows = []
    for y in range(h):
        line = bytearray()
        for x in range(w):
            line += bytes((*canvas[y][x], 255)) * scale
        rows += [bytes(line)] * scale
    return w * scale, h * scale, rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ids", nargs="+")
    ap.add_argument("--out", required=True)
    ap.add_argument("--scale", type=int, default=1)
    ap.add_argument("--objects", default=sg.OBJECTS)
    ap.add_argument("--icons-only", action="store_true")
    args = ap.parse_args()
    w, h, canvas = compose([row_for(i, args.objects, args.icons_only) for i in args.ids])
    sw, sh, rows = scaled_rows(w, h, canvas, args.scale)
    zc.write_png(args.out, sw, sh, rows)
    print(f"sheet: {args.out} ({sw}x{sh})")


if __name__ == "__main__":
    main()
