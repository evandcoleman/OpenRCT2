"""M22a step 5: the carousel's packaged image table (python3 -I -m unittest discover -s tools/zoo-art -p 'test_flatride_package.py').

The paint code decides the order (RideObject.cpp, paint/track/gentle/MerryGoRound.cpp):
  0..2     preview slots (the new-ride window draws slot 0, raw, at its list cell's corner);
  3..34    structure frame f = rotationOffset & 31;
  35..102  rider frame k: the rider pair at mount step k + 13, drawn over the structure frame.
A rider render is the whole scene with the pair seated; the packager keeps only the pixels that differ from the
structure render under it, so whatever of the structure hides a rider stays hidden. A stub render directory stands in
for Blender: each render is a block whose colour names it.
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
from test_stall_package import block, palette_colours  # noqa: E402

RENDER = 64
STRUCTURE_BOX = (20, 20, 44, 44)
RIDER_BOX = (30, 40, 36, 48)  # overlaps the structure's lower edge: rows 40..43 lie on it, 44..47 below it
POLE_X = 33                   # a structure pole in front of the riders: column 33 of rows 40..43 stays structure


class RiderFormula(unittest.TestCase):
    """zoo_common.carousel_rider_frame transcribes MerryGoRound.cpp PaintRiders, wraparound included."""

    def test_the_front_half_is_drawn_and_the_back_half_skipped(self):
        self.assertEqual(zc.carousel_rider_frame(13, 0), 0)
        self.assertEqual(zc.carousel_rider_frame(80, 0), 67)
        self.assertIsNone(zc.carousel_rider_frame(81, 0))
        self.assertIsNone(zc.carousel_rider_frame(12, 0), "an unsigned subtraction wraps past 67")
        self.assertIsNone(zc.carousel_rider_frame(0, 0))

    def test_offsets_add_modulo_a_revolution(self):
        self.assertEqual(zc.carousel_rider_frame(0, 16), 3)
        self.assertEqual(zc.carousel_rider_frame(60, 112), (172 % 128) - 13)
        self.assertIsNone(zc.carousel_rider_frame(127, 112))

    def test_each_rotation_draws_at_most_the_front_half_of_the_pairs(self):
        for r in range(zc.CAROUSEL_STEPS):
            drawn = [o for o in zc.CAROUSEL_RIDER_OFFSETS if zc.carousel_rider_frame(r, o) is not None]
            self.assertIn(len(drawn), (4, 5), f"rotation {r}")

    def test_step_48_faces_the_viewer_and_steps_turn_counter_clockwise(self):
        self.assertAlmostEqual(zc.carousel_step_angle(48), 45.0)
        self.assertAlmostEqual(zc.carousel_step_angle(80) - zc.carousel_step_angle(48), 90.0)

    def test_a_rider_frame_sits_on_a_mount_of_its_structure_frame(self):
        for k in range(zc.CAROUSEL_RIDER_FRAMES):
            f = zc.carousel_structure_frame_for_rider(k)
            step = zc.carousel_rider_step(k)
            self.assertEqual((step - f) % zc.CAROUSEL_MOUNT_SPACING, 0)
            self.assertEqual(zc.carousel_rider_frame(f, step - f), k)


def stub_render(out):
    """A manifest and PNGs as render_sprites.py writes them for a flat ride; returns {(anim, frame): colour}."""
    names = [("structure", f) for f in range(zc.CAROUSEL_ROTATION_FRAMES)] + [("preview", 0), ("rider", 0)]
    colours = dict(zip(names, palette_colours(len(names))))
    images = []
    for f in range(zc.CAROUSEL_ROTATION_FRAMES):
        name = f"structure_f{f:02d}_d0.png"
        block(os.path.join(out, name), colours[("structure", f)], RENDER, STRUCTURE_BOX)
        images.append({"file": name, "anim": "structure", "frame": f, "dir": 0})
    for k in range(zc.CAROUSEL_RIDER_FRAMES):
        base = f"structure_f{zc.carousel_structure_frame_for_rider(k):02d}_d0.png"
        name = f"riders_f{k:02d}_d0.png"
        w, h, rows = zc.read_png(os.path.join(out, base))
        x0, y0, x1, y1 = RIDER_BOX
        for y in range(y0, y1):
            for x in range(x0 + k % 4, x1 + k % 4):  # each rider frame shifted so the test can tell them apart
                if x == POLE_X and y < STRUCTURE_BOX[3]:
                    continue  # hidden behind the pole: the full render shows the structure there
                rows[y][x * 4:x * 4 + 4] = bytes((*colours[("rider", 0)], 255))
        zc.write_png(os.path.join(out, name), w, h, rows)
        images.append({"file": name, "anim": "riders", "frame": k, "dir": 0, "base": base})
    block(os.path.join(out, "preview_f00_d1.png"), colours[("preview", 0)], RENDER, (10, 10, 50, 50))
    images.append({"file": "preview_f00_d1.png", "anim": "preview", "frame": 0, "dir": 1, "preview": True})
    manifest = {"asset": "stub_ride", "kind": "flatride", "renderSize": [RENDER, RENDER],
                "anchorPx": [RENDER // 2, RENDER // 2], "footprintTiles": [3, 3], "images": images, "markers": []}
    with open(os.path.join(out, "manifest.json"), "w") as fh:
        json.dump(manifest, fh)
    return colours


class FlatridePackage(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.mkdtemp(prefix="zoo-flatride-")
        render, cls.out = os.path.join(tmp, "render"), os.path.join(tmp, "out")
        os.makedirs(render)
        cls.colours = stub_render(render)
        template = os.path.join(tmp, "stub.object.json")
        with open(template, "w") as fh:
            json.dump({"id": "zoo.ride.stub", "objectType": "ride", "properties": {"type": "merry_go_round"},
                       "images": []}, fh)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "package_parkobj.py"), render, "--object", template,
                        "--out", cls.out], check=True, capture_output=True)
        with open(os.path.join(cls.out, "object.json")) as fh:
            cls.obj = json.load(fh)

    def image(self, slot):
        entry = self.obj["images"][slot]
        w, h, rows = zc.read_png(os.path.join(self.out, entry["path"]))
        pixels = {(x + entry["x"], y + entry["y"]): tuple(rows[y][x * 4:x * 4 + 3])
                  for y in range(h) for x in range(w) if rows[y][x * 4 + 3] >= zc.ALPHA_OPAQUE_MIN}
        return entry, pixels

    def test_103_images_in_engine_order(self):
        self.assertEqual(len(self.obj["images"]), 3 + 32 + 68)
        for f in range(zc.CAROUSEL_ROTATION_FRAMES):
            _, pixels = self.image(3 + f)
            self.assertEqual(set(pixels.values()), {self.colours[("structure", f)]}, f"structure frame {f}")

    def test_previews_fill_the_three_slots_raw_at_the_cell_corner(self):
        for slot in range(3):
            entry = self.obj["images"][slot]
            self.assertEqual((entry["x"], entry["y"], entry.get("format")), (0, 0, "raw"))

    def test_a_rider_frame_keeps_only_what_differs_from_its_structure_frame(self):
        anchor = RENDER // 2
        for k in (0, 1, 33, 67):
            _, pixels = self.image(3 + 32 + k)
            self.assertEqual(set(pixels.values()), {self.colours[("rider", 0)]}, f"rider frame {k}")
            x0, y0, x1, y1 = RIDER_BOX
            expected = {(x - anchor, y - anchor) for y in range(y0, y1) for x in range(x0 + k % 4, x1 + k % 4)
                        if not (x == POLE_X and y < STRUCTURE_BOX[3])}
            self.assertEqual(set(pixels), expected, f"rider frame {k} at its render position, anchor-relative")


if __name__ == "__main__":
    unittest.main()
