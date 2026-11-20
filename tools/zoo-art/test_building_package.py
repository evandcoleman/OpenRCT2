"""M24c step 19: the aquarium house's packaged image table (python3 -I -m unittest discover -s tools/zoo-art -p 'test_building_package.py').

The paint code decides the order (RideObject.cpp, paint/track/zoo/Aquarium.cpp, D-3420):
  0..2     preview slots (the new-ride window draws slot 0, raw, at its list cell's corner);
  3..38    view v's slice of tile p at 3 + 9v + p (p is the screen position kTrackMap3x3 gives a sequence);
then the tank icons the aquarium_icons asset merges after them (D-3443).
Every slice is anchored on the centre tile's top corner, like the whole render it is cut from, and the packager refuses
slices that drawn back to front do not give back the whole render to within 1 px. A stub render directory stands in
for Blender: each slice is a block on its tile, coloured by its tile, as tall as its view's number says.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common as zc  # noqa: E402
from test_stall_package import block, palette_colours  # noqa: E402

RENDER = 224
ANCHOR = RENDER // 2


def prism(tile, view):
    """A stub slice: the tile's diamond raised into a block 10 + 4 * view px tall, anchor-relative pixels."""
    x0, x1, bottom = zc.building_tile_column(tile)
    cx, top = (x0 + x1) // 2, bottom - zc.TILE_UNITS
    tall = 10 + 4 * view
    out = set()
    for x in range(x0, x1):
        half = zc.TILE_UNITS // 2 - abs(x - cx) // 2  # the diamond's half-height at this column
        mid = top + zc.TILE_UNITS // 2
        for y in range(mid - half - tall, mid + half):
            out.add((x, y))
    return out


def write(path, pixels):
    """A RENDER x RENDER RGBA PNG of {anchor-relative (x, y): rgb}."""
    rows = [bytearray(RENDER * 4) for _ in range(RENDER)]
    for (x, y), rgb in pixels.items():
        rows[y + ANCHOR][(x + ANCHOR) * 4:(x + ANCHOR) * 4 + 4] = bytes((*rgb, 255))
    zc.write_png(path, RENDER, RENDER, rows)


def stub_render(out, shift=None):
    """A manifest and PNGs as render_sprites.py writes them for a building; `shift` = (view, tile, dx) moves one slice
    off its place. Returns {tile: colour}."""
    colours = dict(enumerate(palette_colours(zc.BUILDING_TILES + 1)))
    images = []
    for view in range(zc.BUILDING_VIEWS):
        whole = {}
        for tile in zc.building_draw_order():
            slice_pixels = {p: colours[tile] for p in prism(tile, view)}
            whole.update(slice_pixels)
            if shift is not None and shift[:2] == (view, tile):
                slice_pixels = {(x + shift[2], y): c for (x, y), c in slice_pixels.items()}
            name = f"slice_v{view}_t{tile}.png"
            write(os.path.join(out, name), slice_pixels)
            images.append({"file": name, "anim": "slice", "frame": 0, "dir": view, "tile": tile})
        write(os.path.join(out, f"whole_v{view}.png"), whole)
        images.append({"file": f"whole_v{view}.png", "anim": "whole", "frame": 0, "dir": view})
    block(os.path.join(out, "preview.png"), colours[zc.BUILDING_TILES], RENDER, (60, 60, 160, 150))
    images.append({"file": "preview.png", "anim": "preview", "frame": 0, "dir": 0, "preview": True})
    manifest = {"asset": "stub_building", "kind": "building", "renderSize": [RENDER, RENDER],
                "anchorPx": [ANCHOR, ANCHOR], "footprintTiles": [3, 3], "images": images, "markers": []}
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh)
    return colours


def package(shift=None):
    tmp = tempfile.mkdtemp(prefix="zoo-building-")
    render, out = os.path.join(tmp, "render"), os.path.join(tmp, "out")
    os.makedirs(render)
    colours = stub_render(render, shift)
    template = os.path.join(tmp, "stub.object.json")
    with open(template, "w") as fh:
        json.dump({"id": "zoo.ride.stub", "objectType": "ride", "properties": {"type": "aquarium"}, "images": []}, fh)
    done = subprocess.run([sys.executable, "-I", os.path.join(HERE, "package_parkobj.py"), render, "--object", template,
                           "--out", out], capture_output=True, text=True)
    return done, out, colours


class BuildingSlots(unittest.TestCase):
    def test_slots_are_previews_then_view_major_tiles(self):
        slots = zc.building_slots()
        self.assertEqual(len(slots), 3 + 4 * 9)
        self.assertEqual(slots[zc.building_slot(2, 7)], ("slice", 2, 7))
        self.assertEqual(zc.building_slot(0, 0), 3)

    def test_the_draw_order_puts_the_top_tile_first_and_the_bottom_last(self):
        order = zc.building_draw_order()
        self.assertEqual((order[0], order[-1]), (1, 7))
        self.assertLess(order.index(0), order.index(5))

    def test_tile_columns_match_the_screen_positions(self):
        self.assertEqual(zc.building_tile_column(1), (-32, 32, 0))   # the top tile
        self.assertEqual(zc.building_tile_column(7), (-32, 32, 64))  # the bottom tile
        self.assertEqual(zc.building_tile_column(3), (32, 96, 32))   # the right tile


class BuildingPackage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        done, cls.out, cls.colours = package()
        if done.returncode != 0:
            raise AssertionError(done.stderr)
        with open(os.path.join(cls.out, "object.json")) as fh:
            cls.obj = json.load(fh)

    def image(self, slot):
        entry = self.obj["images"][slot]
        w, h, rows = zc.read_png(os.path.join(self.out, entry["path"]))
        return {(x + entry["x"], y + entry["y"]): tuple(rows[y][x * 4:x * 4 + 3])
                for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}

    def test_39_images_in_engine_order(self):
        self.assertEqual(len(self.obj["images"]), 3 + 36)

    def test_previews_fill_the_three_slots_raw_at_the_cell_corner(self):
        for slot in range(3):
            entry = self.obj["images"][slot]
            self.assertEqual((entry["x"], entry["y"], entry.get("format")), (0, 0, "raw"))

    def test_each_slice_is_its_tile_and_view_anchored_on_the_centre_tile(self):
        for view in range(zc.BUILDING_VIEWS):
            for tile in range(zc.BUILDING_TILES):
                with self.subTest(view=view, tile=tile):
                    pixels = self.image(zc.building_slot(view, tile))
                    self.assertEqual(set(pixels.values()), {self.colours[tile]})
                    self.assertEqual(set(pixels), prism(tile, view))


class UnionGuard(unittest.TestCase):
    def test_a_slice_off_its_place_is_refused(self):
        done, _, _ = package(shift=(1, 1, 6))  # the top tile: nothing in front hides its top
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("view 1", done.stderr + done.stdout)

    def test_a_one_pixel_seam_is_tolerated(self):
        done, _, _ = package(shift=(2, 8, 1))
        self.assertEqual(done.returncode, 0, done.stderr)


if __name__ == "__main__":
    unittest.main()
