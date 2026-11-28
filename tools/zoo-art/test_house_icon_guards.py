"""M26 house icon guards (python3 -I -m unittest discover -s tools/zoo-art -p 'test_house_icon_guards.py').

Measured on the committed PNGs as the Displays page draws them (house_icon_guards.py), with the aquarium icons'
thresholds (D-3442):
  placed        every kind icon follows its themes' building images in theme order (test_house_guards checks the
                order), and every species icon is the last image of its object, `display.icon` pointing at it when the
                species has a display block (D-3733);
  cell          each icon fits its window cell (20 x 20 species, 24 x 24 kinds) and fills most of it;
  distinctness  the kinds' identity ramps are the designed ones and HUE_GAP_MIN apart, their silhouettes overlapping
                by at most IOU_MAX; the species are several greys, blacks and browns (lemur, penguin, gorilla), so
                they carry no hue rule and their shape alone tells them apart, held to SPECIES_IOU_MAX (M26 and the
                M27 and M28 display-only species, display_icon_parts.py, compared together);
  contract      the M27 and M28 icons go to exactly the species ids their specs name, as image 0;
  readability   the icon's edge stands out from the page by CONTRAST_MIN of luma, with at least MIN_COLOURS colours.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "models"))
import house_icon_guards as hig  # noqa: E402
import display_icon_parts as dip  # noqa: E402
import stall_guards as sg  # noqa: E402
import test_aquarium_icon_guards as taig  # noqa: E402

HUE_GAP_MIN = taig.HUE_GAP_MIN
IOU_MAX = taig.IOU_MAX
CONTRAST_MIN = taig.CONTRAST_MIN
MIN_COLOURS = taig.MIN_COLOURS
FILL_MIN = taig.FILL_MIN
# The species' shape rule, tighter than IOU_MAX because nothing else holds them apart. Calibrated on the first
# committed icons (2026-11-28): the most alike pair, the upright penguin and macaw, overlap 0.67; the same icon twice
# overlaps 1.0.
SPECIES_IOU_MAX = 0.75


class Placed(unittest.TestCase):
    def test_every_kind_icon_is_in_each_theme_that_shows_it(self):
        for icon in hig.ALL_ICONS:
            if icon.group != "kind":
                continue
            for target in icon.targets:
                with self.subTest(icon=icon.name, target=target):
                    self.assertIsNotNone(hig.entry(icon.name, target)[1])

    def test_every_species_icon_is_its_last_image_and_its_display_icon(self):
        self.assertEqual(hig.display_misses(), [])


# The M27 species ids (spec docs/zoo/specs/2026-11-28-m27-display-species-reptiles-birds.md, S2 brief): the objects
# S1 creates as zoo.animal.<id>.
M27_SPECIES = ("green_anaconda", "king_cobra", "blue_iguana", "fly_river_turtle", "eastern_hellbender",
               "poison_dart_frog", "komodo_dragon", "andean_cock_of_the_rock", "nicobar_pigeon", "lettered_aracari",
               "white_throated_bee_eater", "maleo", "inca_tern", "tufted_puffin", "roseate_spoonbill", "scarlet_ibis")
# The M28 species ids, pinned from ROSTER (spec docs/zoo/specs/2026-11-28-m28-display-species-batch2.md, "Pinned species
# and ids"): S1 creates them as zoo.animal.<id>; their icons are staged until then.
M28_SPECIES = ("red_ruffed_lemur", "coquerels_sifaka", "fosa", "radiated_tortoise", "panther_chameleon",
               "white_cheeked_gibbon", "ebony_langur", "malayan_tapir", "indian_gharial", "matschies_tree_kangaroo",
               "rodrigues_fruit_bat", "naked_mole_rat", "giant_cloud_rat", "chinchilla", "giant_elephant_shrew",
               "aye_aye", "slow_loris", "common_vampire_bat", "egyptian_fruit_bat", "sand_cat", "two_toed_sloth")


class Contract(unittest.TestCase):
    def test_the_display_only_icons_go_to_the_spec_species_as_image_0(self):
        species = M27_SPECIES + M28_SPECIES
        self.assertEqual(sorted(i.targets for i in dip.ICONS), sorted((f"zoo.animal.{s}",) for s in species))
        self.assertEqual({i.slot for i in dip.ICONS}, {"image0"})
        self.assertEqual(sorted(dip.DISPLAY_SPECIES), sorted(species))


class Cell(unittest.TestCase):
    def test_each_icon_fits_and_fills_its_cell(self):
        for icon in hig.ALL_ICONS:
            for target in icon.targets:
                with self.subTest(icon=icon.name, target=target):
                    px = hig.pixels(icon.name, target)
                    self.assertTrue(px, f"{icon.name}: no pixels in {target}")
                    x0, y0, x1, y1 = hig.extent(px)
                    w, h = icon.cell
                    self.assertTrue(x0 >= 0 and y0 >= 0 and x1 <= w and y1 <= h,
                                    f"{icon.name}: covers {(x0, y0, x1, y1)}, the cell is {w} x {h}")
                    self.assertGreaterEqual(max(x1 - x0, y1 - y0), FILL_MIN * max(w, h), f"{icon.name}: too small")


class Distinctness(unittest.TestCase):
    def test_the_kinds_are_in_their_identity_ramps_and_apart(self):
        for icon in hig.ALL_ICONS:
            if icon.group == "kind":
                with self.subTest(icon=icon.name):
                    self.assertEqual(sg.identity_ramp(hig.first_pixels(icon)), icon.ramps[0])
        for a, b, gap in hig.group_pairs("kind", hig.hue_gap):
            with self.subTest(pair=(a, b)):
                self.assertGreaterEqual(gap, HUE_GAP_MIN, f"{a} and {b} are {gap:.1f} degrees apart")

    def test_silhouettes_are_distinct(self):
        for group, limit in (("kind", IOU_MAX), ("species", SPECIES_IOU_MAX)):
            for a, b, iou in hig.group_pairs(group, hig.silhouette_iou):
                with self.subTest(pair=(a, b)):
                    self.assertLessEqual(iou, limit, f"{a} and {b} overlap {iou:.2f}")


class Readability(unittest.TestCase):
    def test_each_icon_stands_out_from_the_page(self):
        for icon in hig.ALL_ICONS:
            with self.subTest(icon=icon.name):
                px = hig.first_pixels(icon)
                self.assertGreaterEqual(hig.page_contrast(px), CONTRAST_MIN)
                self.assertGreaterEqual(hig.colour_count(px), MIN_COLOURS)


class GuardsFailOnWhatTheyStop(unittest.TestCase):
    """Synthetic objects and icons: each guard rejects what it exists to stop."""

    def test_a_display_icon_that_is_not_last_or_not_pointed_at_is_caught(self):
        import json
        import tempfile
        icon = next(i for i in hig.ALL_ICONS if i.group == "species")
        with tempfile.TemporaryDirectory() as root:
            folder = os.path.join(root, icon.targets[0])
            os.makedirs(folder)

            def write(images, display=None):
                obj = {"id": icon.targets[0], "images": images, "properties": {} if display is None else
                       {"display": display}}
                with open(os.path.join(folder, "object.json"), "w") as fh:
                    json.dump(obj, fh)

            others = [i for i in hig.ALL_ICONS if i.group == "species" and i is not icon]
            for other in others:
                os.makedirs(os.path.join(root, other.targets[0]))
                with open(os.path.join(root, other.targets[0], "object.json"), "w") as fh:
                    json.dump({"images": [{"path": hig.icon_path(other.name)}]}, fh)
            mine = {"path": hig.icon_path(icon.name)}
            write([mine, {"path": "images/zoom.png"}])
            self.assertEqual(hig.display_misses(root), [(icon.name, "not the last image")])
            write([{"path": "images/walk.png"}, mine], {"icon": 0})
            self.assertEqual([m[0] for m in hig.display_misses(root)], [icon.name])
            write([{"path": "images/walk.png"}, mine], {"icon": 1})
            self.assertEqual(hig.display_misses(root), [])

    def test_one_species_shape_twice_is_caught(self):
        px = {(x, y): (91, 115, 115) for x in range(4, 16) for y in range(2, 18)}
        self.assertGreater(hig.silhouette_iou(px, dict(px)), SPECIES_IOU_MAX)


if __name__ == "__main__":
    unittest.main()
