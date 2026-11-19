"""M20 step 3: the packaged image table of a stall (python3 -I -m unittest discover -s tools/zoo-art -p 'test_stall_package.py').

The paint code, not the renderer, decides the order (RideObject.cpp, Shop.cpp, Facility.cpp):
  0..2  preview slots, one per ride_type[]; the new-ride window draws slot 0 at its list cell's corner, so each is
        the 112 x 112 preview, raw, at offset (0, 0) (NewRide.cpp kScrollItemSize 116 less the 2 px border);
  shop      3 + d         the stall facing direction d;
  facility  3 + ((d+2)&3)  the building facing d, so slots 3..6 hold directions 2, 3, 0, 1;
            7 and 8        the door overlays: base + 4 for direction 2, base + 5 for direction 1.
A stub render directory stands in for Blender: each render is a small block whose colour names its view, so the test
can tell from the packaged pixels which view sits in which slot.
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
import zoo_palette as zp  # noqa: E402

RENDER = 64
PREVIEW = 112


def palette_colours(count):
    """`count` distinct colours the quantiser keeps exactly (palette entries far apart in RGB)."""
    picks, seen = [], set()
    for _, rgb in zp.allowed_entries():
        key = tuple(c // 48 for c in rgb)
        if key in seen:
            continue
        seen.add(key)
        picks.append(tuple(rgb))
        if len(picks) == count:
            return picks
    raise AssertionError("palette too small")


def block(path, colour, size=RENDER, box=(24, 20, 40, 44)):
    x0, y0, x1, y1 = box
    rows = []
    for y in range(size):
        row = bytearray(size * 4)
        for x in range(x0, x1):
            if y0 <= y < y1:
                row[x * 4:x * 4 + 4] = bytes((*colour, 255))
        rows.append(row)
    zc.write_png(path, size, size, rows)


def stub_render(out, facility):
    """A manifest and PNGs as render_sprites.py writes them for a stall; returns {view name: colour}."""
    views = [("stall", d) for d in range(4)] + ([("door", 2), ("door", 1)] if facility else []) + [("preview", 1)]
    colours = dict(zip(views, palette_colours(len(views))))
    images = []
    for (anim, d), colour in colours.items():
        name = f"{anim}_f00_d{d}.png"
        block(os.path.join(out, name), colour)
        images.append({"file": name, "anim": anim, "frame": 0, "dir": d, "anchorWorld": [-16, -16, 0],
                       "marker": 0, "geometry": {"bboxRel": [0, 0, 0, 0], "zMin": 0, "contactsWorld": []},
                       **({"preview": True} if anim == "preview" else {})})
    manifest = {"asset": "stub_stall", "kind": "stall", "facility": facility, "renderSize": [RENDER, RENDER],
                "anchorPx": [RENDER // 2, RENDER // 2], "footprintTiles": [1, 1], "images": images, "markers": []}
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh)
    return colours


def package(facility):
    """Package a stub stall; returns (object.json, the stub's colours, the output dir)."""
    tmp = tempfile.mkdtemp(prefix="zoo-stall-")
    render, out = os.path.join(tmp, "render"), os.path.join(tmp, "out")
    os.makedirs(render)
    colours = stub_render(render, facility)
    template = os.path.join(tmp, "stub.object.json")
    with open(template, "w") as fh:
        json.dump({"id": "zoo.ride.stub", "objectType": "ride", "properties": {"type": "toilets"}, "images": []}, fh)
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "package_parkobj.py"), render, "--object", template,
                    "--out", out], check=True, capture_output=True)
    with open(os.path.join(out, "object.json")) as fh:
        return json.load(fh), colours, out


def view_of(out, entry, colours):
    """Which stub view an image was packaged from, by its only colour."""
    w, h, rows = zc.read_png(os.path.join(out, entry["path"]))
    found = {tuple(row[x * 4:x * 4 + 3]) for row in rows for x in range(w) if row[x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}
    matches = [view for view, colour in colours.items() if found == {colour}]
    return matches[0] if len(matches) == 1 else None


class StallPackageOrder(unittest.TestCase):
    def check_previews(self, obj, out, colours):
        for slot in range(3):
            entry = obj["images"][slot]
            self.assertEqual(view_of(out, entry, colours), ("preview", 1), f"slot {slot}")
            self.assertEqual((entry["x"], entry["y"], entry.get("format")), (0, 0, "raw"), f"slot {slot}")
            w, h, _ = zc.read_png(os.path.join(out, entry["path"]))
            self.assertEqual((w, h), (PREVIEW, PREVIEW), f"slot {slot}")

    def test_shop_is_three_previews_then_directions_zero_to_three(self):
        obj, colours, out = package(facility=False)
        self.assertEqual(len(obj["images"]), 7)
        self.check_previews(obj, out, colours)
        self.assertEqual([view_of(out, e, colours) for e in obj["images"][3:]], [("stall", d) for d in range(4)])

    def test_facility_is_previews_then_directions_two_three_zero_one_then_the_doors(self):
        obj, colours, out = package(facility=True)
        self.assertEqual(len(obj["images"]), 9)
        self.check_previews(obj, out, colours)
        self.assertEqual([view_of(out, e, colours) for e in obj["images"][3:]],
                         [("stall", 2), ("stall", 3), ("stall", 0), ("stall", 1), ("door", 2), ("door", 1)])

    def test_preview_is_centred_in_its_cell(self):
        obj, colours, out = package(facility=False)
        w, h, rows = zc.read_png(os.path.join(out, obj["images"][0]["path"]))
        x0, y0, x1, y1 = zc.opaque_bbox(w, h, rows)
        self.assertLessEqual(abs((x0 + x1 + 1) - PREVIEW), 1)
        self.assertLessEqual(abs((y0 + y1 + 1) - PREVIEW), 1)


if __name__ == "__main__":
    unittest.main()
