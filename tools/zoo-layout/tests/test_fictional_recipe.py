"""M31 S4: scenario recipes (fictional/recipe.py, spec D-3796 plus recipeVersion D-3809): a valid recipe round-trips and
every bad field is rejected with its JSON path. Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import copy
import dataclasses
import json
import os
import sys
import tempfile
import unittest
import unittest.mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

from fictional import recipe, species as fs  # noqa: E402

VALID = {
    "recipeVersion": 1,
    "id": "test-meadow",
    "name": "Test Meadow",
    "blurb": "A gentle meadow for testing.",
    "tier": "beginner",
    "size": 64,
    "style": "meadow",
    "seed": 12345,
    "level": "empty",
    "money": {"cash": 20000.0, "loan": 10000.0, "maxLoan": 30000.0},
    "species": ["zoo.animal.capybara", "zoo.animal.chinchilla"],
    "research": [{"animals": ["zoo.animal.aye_aye"]}, {"rides": ["rct2.ride.burgb"]}],
    "objective": {"kind": "animalsBy", "year": 3, "target": 40},
}


class RecipeTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def write(self, data, name=None):
        path = os.path.join(self.dir.name, f"{name or data.get('id', 'x')}.json")
        with open(path, "w") as f:
            f.write(data if isinstance(data, str) else json.dumps(data))
        return path

    def rejects(self, change, *fragments):
        """Loading VALID with `change` applied fails, and the message holds every fragment."""
        data = copy.deepcopy(VALID)
        change(data)
        with self.assertRaises(recipe.RecipeError) as caught:
            recipe.load(self.write(data, VALID["id"]))
        for fragment in fragments:
            self.assertIn(fragment, str(caught.exception))
        return str(caught.exception)


class RoundTrip(RecipeTest):
    def test_a_valid_recipe_loads_and_writes_back_the_same_json(self):
        loaded = recipe.load(self.write(VALID))
        self.assertEqual(loaded.to_json(), VALID)
        self.assertEqual(recipe.load(self.write(loaded.to_json())), loaded)

    def test_the_fields_are_typed(self):
        loaded = recipe.load(self.write(VALID))
        self.assertEqual((loaded.id, loaded.tier, loaded.size, loaded.style, loaded.level), ("test-meadow", "beginner", 64,
                                                                                             "meadow", "empty"))
        self.assertEqual(loaded.money.loan, 10000.0)
        self.assertEqual(loaded.species, ("zoo.animal.capybara", "zoo.animal.chinchilla"))
        self.assertEqual(loaded.research[0].kind, "animals")
        self.assertEqual(loaded.objective.target, 40)

    def test_a_recipe_is_frozen(self):
        loaded = recipe.load(self.write(VALID))
        with self.assertRaises(dataclasses.FrozenInstanceError):
            loaded.seed = 1

    def test_optional_objective_fields_round_trip(self):
        data = copy.deepcopy(VALID)
        data["objective"] = {"kind": "birthsBy", "year": 5, "target": 6, "housed": 10, "requiredKind": "aviary"}
        self.assertEqual(recipe.load(self.write(data)).to_json(), data)

    def test_the_species_catalog_is_the_animals_in_data_zoo_objects(self):
        catalog = recipe.species_catalog()
        self.assertIn("zoo.animal.capybara", catalog)
        self.assertTrue(all(sid.startswith("zoo.animal.") for sid in catalog))
        self.assertGreater(len(catalog), 20)


class Rejections(RecipeTest):
    def test_the_version_must_be_1(self):
        self.rejects(lambda d: d.update(recipeVersion=2), "$.recipeVersion", "expected one of: 1")

    def test_unknown_keys_are_errors(self):
        self.rejects(lambda d: d.update(colour="green"), "$.colour", "unknown key")
        self.rejects(lambda d: d["money"].update(bonus=1), "$.money.bonus", "unknown key")

    def test_missing_keys_are_errors(self):
        self.rejects(lambda d: d.pop("name"), "$.name", "required")

    def test_the_tier_size_style_and_level_are_choices(self):
        self.rejects(lambda d: d.update(tier="easy"), "$.tier", "expected one of: beginner, challenging, expert")
        self.rejects(lambda d: d.update(size=100), "$.size", "expected one of: 64, 96, 128")
        self.rejects(lambda d: d.update(style="swamp"), "$.style",
                     "expected one of: meadow, valley-river, forest, coast, island, quarry, highland, delta")
        self.rejects(lambda d: d.update(level="ruined"), "$.level", "expected one of: empty, rundown, working")

    def test_the_id_is_a_slug_that_names_the_file(self):
        self.rejects(lambda d: d.update(id="Test Meadow"), "$.id")
        data = copy.deepcopy(VALID)
        with self.assertRaises(recipe.RecipeError) as caught:
            recipe.load(self.write(data, "other-name"))
        self.assertIn("$.id", str(caught.exception))

    def test_the_seed_is_a_non_negative_integer(self):
        self.rejects(lambda d: d.update(seed=-1), "$.seed")
        self.rejects(lambda d: d.update(seed=1.5), "$.seed")
        self.rejects(lambda d: d.update(seed=True), "$.seed")

    def test_the_loan_may_not_pass_the_loan_cap(self):
        self.rejects(lambda d: d["money"].update(loan=40000.0), "$.money.loan", "maxLoan")
        self.rejects(lambda d: d["money"].update(cash=-5), "$.money.cash")

    def test_money_follows_the_loader_rules(self):
        self.rejects(lambda d: d["money"].update(cash=1e9 + 0.1), "$.money.cash", "1000000000")
        self.rejects(lambda d: d["money"].update(maxLoan=2e9), "$.money.maxLoan")
        self.rejects(lambda d: d["money"].update(cash=100.05), "$.money.cash", "steps of 0.10")
        self.rejects(lambda d: d["money"].update(loan=0.01), "$.money.loan", "steps of 0.10")

    def test_money_in_steps_of_ten_pence_up_to_the_cap_loads(self):
        data = copy.deepcopy(VALID)
        data["money"] = {"cash": 1e9, "loan": 0.3, "maxLoan": 1234.5}
        self.assertEqual(recipe.load(self.write(data)).money, recipe.Money(1e9, 0.3, 1234.5))

    def test_species_must_exist_in_data_zoo_objects(self):
        self.rejects(lambda d: d["species"].append("zoo.animal.dodo"), "$.species[2]", "zoo.animal.dodo")
        self.rejects(lambda d: d.update(species=[]), "$.species")
        self.rejects(lambda d: d["species"].append("zoo.animal.capybara"), "$.species[2]", "twice")

    def test_research_steps_name_existing_animals_or_rides(self):
        self.rejects(lambda d: d["research"][0]["animals"].append("zoo.animal.unicorn"), "$.research[0].animals[1]")
        self.rejects(lambda d: d["research"].append({"animals": ["zoo.animal.capybara"], "rides": []}), "$.research[2]",
                     "exactly one of")
        self.rejects(lambda d: d["research"].append({"rides": ["zoo.ride.nope"]}), "$.research[2].rides[0]")

    def test_the_objective_follows_the_layout_rules(self):
        self.rejects(lambda d: d["objective"].update(kind="guestsBy"), "$.objective.kind",
                     "expected one of: animalsBy, speciesCount, avgWelfareBy, birthsBy")
        self.rejects(lambda d: d["objective"].update(year=26), "$.objective.year")
        self.rejects(lambda d: d.update(objective={"kind": "speciesCount", "year": 3, "target": 40}), "$.objective.target")
        self.rejects(lambda d: d["objective"].update(welfare=200), "$.objective.welfare", "avgWelfareBy")
        self.rejects(lambda d: d["objective"].update(housed=5), "$.objective.housed", "birthsBy")
        self.rejects(lambda d: d["objective"].update(requiredKind="pen"), "$.objective.requiredKind")
        self.rejects(lambda d: d.update(objective={"kind": "speciesCount", "year": 3, "target": 4, "requiredKind": "cage"}),
                     "$.objective.requiredKind", "expected one of: pen, water, aviary, tank")

    def test_every_error_is_reported_at_once(self):
        message = self.rejects(lambda d: d.update(tier="easy", size=100))
        self.assertIn("$.tier", message)
        self.assertIn("$.size", message)

    def test_a_file_that_is_not_json_is_an_error(self):
        with self.assertRaises(recipe.RecipeError) as caught:
            recipe.load(self.write("{not json", "test-meadow"))
        self.assertIn("test-meadow.json", str(caught.exception))


if __name__ == "__main__":
    unittest.main()


class Winnable(RecipeTest):
    """D-3825: a speciesCount target above the species the generic player can house is refused at $.objective.target. It
    counts the pen, water and aviary species in species plus research, the display species a working zoo prebuilds houses
    for, and the tank species the prebuilt aquarium has a tank kind for. A human can still build houses; the cap only
    keeps the pack winnable by the player."""

    def species_count(self, target, level="empty", size=64, species=None, research=None, required=None):
        data = copy.deepcopy(VALID)
        data.update(level=level, size=size, species=species or data["species"],
                    research=research or [{"animals": ["zoo.animal.aye_aye"]}])
        data["objective"] = {"kind": "speciesCount", "year": 3, "target": target}
        if required:
            data["objective"]["requiredKind"] = required
        return data

    def refused(self, data, path="$.objective.target"):
        with self.assertRaises(recipe.RecipeError) as caught:
            recipe.parse(data, winnable=True)
        self.assertIn(path, str(caught.exception))
        return str(caught.exception)

    def test_a_target_above_the_pen_species_is_refused_and_one_at_it_loads(self):
        """Capybara is the only pen species (chinchilla and aye-aye live in houses an empty zoo does not build)."""
        message = self.refused(self.species_count(2))
        self.assertIn("1 species", message)
        self.assertEqual(recipe.parse(self.species_count(1), winnable=True).objective.target, 1)

    def test_research_pen_species_count(self):
        data = self.species_count(2, research=[{"animals": ["zoo.animal.zebra"]}])
        self.assertEqual(recipe.parse(data, winnable=True).objective.target, 2)

    def test_a_working_zoos_prebuilt_house_species_count(self):
        data = self.species_count(2, level="working")
        self.assertEqual(recipe.parse(data, winnable=True).objective.target, 2)
        self.refused(self.species_count(3, level="working"))

    FISH = ["zoo.animal.capybara", "zoo.animal.clownfish", "zoo.animal.blacktip_reef_shark"]

    def test_a_tank_objective_caps_the_target_at_every_housable_species_and_needs_one_tank_species(self):
        """The engine wins at target species housed in all, with at least one in the required kind (ZooObjectives.cpp)."""
        data = self.species_count(3, level="working", species=self.FISH, required="tank")
        self.assertEqual(recipe.parse(data, winnable=True).objective.target, 3)
        self.refused(self.species_count(4, level="working", species=self.FISH, required="tank"))

    def test_a_kind_objective_with_no_housable_species_of_that_kind_is_refused(self):
        data = self.species_count(2, level="working", species=["zoo.animal.capybara", "zoo.animal.zebra"], required="tank")
        self.refused(data, "$.objective.requiredKind")

    def test_a_species_the_prebuilt_tank_cannot_stock_is_not_housable(self):
        """D-3825 counts what the displays can stock (AquariumRules CanStock): a clownfish group too big for the reef tank is
        not one."""
        real = fs.properties

        def cramped(object_id):
            props = real(object_id)
            return dict(props, aquarium=dict(props["aquarium"], size=13)) if object_id == "zoo.animal.clownfish" else props

        data = self.species_count(2, level="working", species=["zoo.animal.capybara", "zoo.animal.clownfish"], required="tank")
        with unittest.mock.patch.object(fs, "properties", cramped):
            self.refused(data, "$.objective.requiredKind")

    def test_the_cap_is_not_enforced_unless_asked_for(self):
        self.assertEqual(recipe.parse(self.species_count(9)).objective.target, 9)
