"""Scenario recipes for the fictional zoos (M31 S4; spec D-3796, D-3809).

One recipe is one JSON file, data/zoo/recipes/<id>.json:

    {"recipeVersion": 1, "id": "cobble-green", "name": "Cobble Green", "blurb": "...", "tier": "beginner",
     "size": 64, "style": "meadow", "seed": 1, "level": "empty",
     "money": {"cash": 20000.0, "loan": 10000.0, "maxLoan": 30000.0},
     "species": ["zoo.animal.capybara", ...],
     "research": [{"animals": ["zoo.animal.aye_aye"]}, {"rides": ["rct2.ride.burgb"]}],
     "objective": {"kind": "animalsBy", "year": 3, "target": 40}}

Unknown keys are errors at every level. The objective follows the layout loader's own rules (LayoutParse.cpp ParseObjective).
Species and zoo.* research ids must be objects in data/zoo/objects; rct2.* rides come from the player's RCT2 data, so only
their prefix is checked. `load` reports every problem at once, each with its JSON path.
"""
import json
import math
import os
import re
from dataclasses import dataclass
from typing import Optional, Tuple

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
OBJECTS = os.path.join(ROOT, "data", "zoo", "objects")

VERSION = 1
TIERS = ("beginner", "challenging", "expert")
SIZES = (64, 96, 128)
STYLES = ("meadow", "valley-river", "forest", "coast", "island", "quarry", "highland", "delta")
LEVELS = ("empty", "rundown", "working")
OBJECTIVE_KINDS = ("animalsBy", "speciesCount", "avgWelfareBy", "birthsBy")
EXHIBIT_KINDS = ("pen", "water", "aviary", "tank")
MAX_YEAR = 25  # kMaxObjectiveYear
MAX_TARGET = 500
MAX_SPECIES_TARGET = 32
MAX_SEED = 2 ** 31 - 1
MAX_NAME, MAX_BLURB = 64, 1024
# money as the loader reads it (LayoutJson.cpp ReadMoney): 0 to kMaxPounds, in steps of kMoneyResolution
MAX_POUNDS = 1e9
MONEY_RESOLUTION = 0.1
ROUNDING_SLACK = 1e-6
SLUG = re.compile(r"^[a-z0-9]+(-[a-z0-9]+)*$")
KEYS = ("recipeVersion", "id", "name", "blurb", "tier", "size", "style", "seed", "level", "money", "species", "research",
        "objective")
MONEY_KEYS = ("cash", "loan", "maxLoan")
OBJECTIVE_KEYS = ("kind", "year", "target", "welfare", "housed", "requiredKind")
STEP_KINDS = ("animals", "rides")


class RecipeError(ValueError):
    """A recipe that does not load: every problem, one per line, each starting with its JSON path."""

    def __init__(self, problems):
        super().__init__("\n".join(problems))
        self.problems = tuple(problems)


@dataclass(frozen=True)
class Money:
    cash: float
    loan: float
    maxLoan: float


@dataclass(frozen=True)
class ResearchStep:
    kind: str  # "animals" or "rides"
    ids: Tuple[str, ...]


@dataclass(frozen=True)
class Objective:
    kind: str
    year: int
    target: int
    welfare: Optional[int] = None  # avgWelfareBy only
    housed: Optional[int] = None  # birthsBy only
    requiredKind: Optional[str] = None  # speciesCount and birthsBy only


@dataclass(frozen=True)
class Recipe:
    id: str
    name: str
    blurb: str
    tier: str
    size: int
    style: str
    seed: int
    level: str
    money: Money
    species: Tuple[str, ...]
    research: Tuple[ResearchStep, ...]
    objective: Objective

    def to_json(self):
        """The recipe as its JSON document (load(to_json()) gives the same recipe)."""
        objective = {"kind": self.objective.kind, "year": self.objective.year, "target": self.objective.target}
        objective.update({k: getattr(self.objective, k) for k in ("welfare", "housed", "requiredKind")
                          if getattr(self.objective, k) is not None})
        return {
            "recipeVersion": VERSION, "id": self.id, "name": self.name, "blurb": self.blurb, "tier": self.tier,
            "size": self.size, "style": self.style, "seed": self.seed, "level": self.level,
            "money": {"cash": self.money.cash, "loan": self.money.loan, "maxLoan": self.money.maxLoan},
            "species": list(self.species),
            "research": [{step.kind: list(step.ids)} for step in self.research],
            "objective": objective,
        }


def species_catalog(objects_dir=OBJECTS):
    """The zoo.animal.* object ids in `objects_dir`, sorted."""
    return tuple(sorted(name for name in os.listdir(objects_dir)
                        if name.startswith("zoo.animal.") and os.path.isfile(os.path.join(objects_dir, name, "object.json"))))


def object_ids(objects_dir=OBJECTS):
    return frozenset(name for name in os.listdir(objects_dir) if os.path.isfile(os.path.join(objects_dir, name, "object.json")))


def _choices(values):
    return "expected one of: " + ", ".join(str(v) for v in values)


class _Reader:
    """Reads one JSON object, recording problems instead of raising. Every key it is not asked for is an unknown key."""

    def __init__(self, data, path, problems):
        self.path, self.problems = path, problems
        self.data = data if isinstance(data, dict) else {}
        if not isinstance(data, dict):
            self.fail(path, "expected an object")

    def fail(self, path, message):
        self.problems.append(f"{path}: {message}")

    def at(self, key):
        return f"{self.path}.{key}"

    def get(self, key, required=True):
        if key not in self.data:
            if required:
                self.fail(self.at(key), "required")
            return None
        return self.data[key]

    def nested(self, key, read):
        """read(value) for a required key that holds an object or list, or None (and a problem) when it is missing."""
        return read(self.data[key]) if key in self.data else self.get(key)

    def finish(self, known):
        for key in self.data:
            if key not in known:
                self.fail(self.at(key), f"unknown key ({_choices(known)})")

    def choice(self, key, values, required=True):
        value = self.get(key, required)
        if value is None:
            return None
        if isinstance(value, bool) or value not in values:
            self.fail(self.at(key), f"{_choices(values)}; got {json.dumps(value)}")
            return None
        return value

    def integer(self, key, low, high, required=True):
        value = self.get(key, required)
        if value is None:
            return None
        if isinstance(value, bool) or not isinstance(value, int) or not low <= value <= high:
            self.fail(self.at(key), f"expected an integer from {low} to {high}; got {json.dumps(value)}")
            return None
        return value

    def text(self, key, longest):
        value = self.get(key)
        if value is None:
            return None
        if not isinstance(value, str) or not value.strip() or len(value) > longest:
            self.fail(self.at(key), f"expected a non-empty string of at most {longest} characters")
            return None
        return value

    def money(self, key):
        value = self.get(key)
        if value is None:
            return None
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) \
                or not 0 <= value <= MAX_POUNDS:
            self.fail(self.at(key), f"expected an amount from 0 to {MAX_POUNDS:.0f}; got {json.dumps(value)}")
            return None
        tenths = value / MONEY_RESOLUTION
        if abs(tenths - round(tenths)) > ROUNDING_SLACK:
            self.fail(self.at(key), f"money is counted in steps of 0.10; got {json.dumps(value)}")
            return None
        return float(value)


def _id_list(value, path, problems, known, prefixes=()):
    """A tuple of distinct object ids, each in `known` or starting with one of `prefixes`."""
    if not isinstance(value, list) or not value:
        problems.append(f"{path}: expected a non-empty list of object ids")
        return ()
    out = []
    for i, sid in enumerate(value):
        where = f"{path}[{i}]"
        if not isinstance(sid, str):
            problems.append(f"{where}: expected an object id")
        elif sid in out:
            problems.append(f"{where}: {sid} is listed twice")
        elif sid not in known and not sid.startswith(prefixes):
            problems.append(f"{where}: {sid} is not an object in data/zoo/objects")
        else:
            out.append(sid)
    return tuple(out)


def _money(data, problems):
    reader = _Reader(data, "$.money", problems)
    cash, loan, cap = reader.money("cash"), reader.money("loan"), reader.money("maxLoan")
    reader.finish(MONEY_KEYS)
    if loan is not None and cap is not None and loan > cap:
        reader.fail("$.money.loan", f"the loan {loan} is above maxLoan {cap}")
    return None if None in (cash, loan, cap) else Money(cash, loan, cap)


def _research(data, problems, objects):
    if not isinstance(data, list):
        problems.append("$.research: expected a list of steps")
        return ()
    steps = []
    animals = frozenset(i for i in objects if i.startswith("zoo.animal."))
    rides = frozenset(i for i in objects if i.startswith("zoo.ride."))
    for i, item in enumerate(data):
        path = f"$.research[{i}]"
        kinds = [k for k in STEP_KINDS if isinstance(item, dict) and k in item]
        if not isinstance(item, dict) or len(kinds) != 1:
            problems.append(f"{path}: a step needs exactly one of \"animals\" and \"rides\"")
            continue
        reader = _Reader(item, path, problems)
        kind = kinds[0]
        ids = _id_list(reader.get(kind), reader.at(kind), problems, animals if kind == "animals" else rides,
                       () if kind == "animals" else ("rct2.ride.",))
        reader.finish(STEP_KINDS)
        steps.append(ResearchStep(kind, ids))
    return tuple(steps)


def _objective(data, problems):
    reader = _Reader(data, "$.objective", problems)
    kind = reader.choice("kind", OBJECTIVE_KINDS)
    year = reader.integer("year", 1, MAX_YEAR)
    target = reader.integer("target", 1, MAX_TARGET)
    welfare = reader.integer("welfare", 0, 255, required=False)
    housed = reader.integer("housed", 0, 255, required=False)
    required_kind = reader.choice("requiredKind", EXHIBIT_KINDS, required=False)
    reader.finish(OBJECTIVE_KEYS)
    if kind is None:
        return None
    if welfare is not None and kind != "avgWelfareBy":
        reader.fail(reader.at("welfare"), "\"welfare\" belongs to avgWelfareBy objectives")
    if housed is not None and kind != "birthsBy":
        reader.fail(reader.at("housed"), "\"housed\" belongs to birthsBy objectives")
    if required_kind is not None and kind not in ("speciesCount", "birthsBy"):
        reader.fail(reader.at("requiredKind"), "\"requiredKind\" belongs to speciesCount and birthsBy objectives")
    if kind == "speciesCount" and target is not None and target > MAX_SPECIES_TARGET:
        reader.fail(reader.at("target"), f"a species objective takes 1 to {MAX_SPECIES_TARGET} species")
    if None in (year, target):
        return None
    return Objective(kind, year, target, welfare, housed, required_kind)


def parse(data, objects=None, stem=None, winnable=False):
    """The Recipe in the JSON document `data`, or RecipeError with every problem. `objects` is the set of object ids that
    exist (default: data/zoo/objects); `stem`, when given, is the file name the id must match. `winnable` also refuses a
    speciesCount target the generic player cannot reach (check_winnable): the pack's recipes are loaded with it, the test
    fixtures (which probe the generator, not the player) without."""
    objects = object_ids() if objects is None else objects
    problems = []
    reader = _Reader(data, "$", problems)
    reader.choice("recipeVersion", (VERSION,))
    ident = reader.get("id")
    if ident is not None and (not isinstance(ident, str) or not SLUG.match(ident)):
        reader.fail("$.id", "expected a slug of lower-case letters, digits and single hyphens")
        ident = None
    if ident is not None and stem is not None and ident != stem:
        reader.fail("$.id", f"{ident} does not match the file name {stem}.json")
    fields = {
        "name": reader.text("name", MAX_NAME),
        "blurb": reader.text("blurb", MAX_BLURB),
        "tier": reader.choice("tier", TIERS),
        "size": reader.choice("size", SIZES),
        "style": reader.choice("style", STYLES),
        "seed": reader.integer("seed", 0, MAX_SEED),
        "level": reader.choice("level", LEVELS),
    }
    animals = frozenset(i for i in objects if i.startswith("zoo.animal."))
    money = reader.nested("money", lambda v: _money(v, problems))
    species = reader.nested("species", lambda v: _id_list(v, "$.species", problems, animals))
    research = reader.nested("research", lambda v: _research(v, problems, objects))
    objective = reader.nested("objective", lambda v: _objective(v, problems))
    reader.finish(KEYS)
    if problems:
        raise RecipeError(problems)
    loaded = Recipe(id=ident, money=money, species=species, research=research, objective=objective, **fields)
    if winnable:
        check_winnable(loaded)
    return loaded


def check_winnable(recipe):
    """RecipeError when a speciesCount objective is out of the generic player's reach (D-3825). The engine wins it when the
    distinct species housed reach the target and at least one of them is of the requiredKind (ZooObjectives.cpp), so: the
    target (at $.objective.target) may not pass every species the player can house (pen, water and aviary species of species
    plus research, the species the level prebuilds houses for, the aquarium species it can stock into the prebuilt tanks), and
    a requiredKind (at $.objective.requiredKind) needs one such species of that kind. A human can still build houses."""
    if recipe.objective.kind != "speciesCount":
        return
    from . import placement  # placement reads recipes, so it is imported here
    housable = placement.player_housable(recipe)
    problems = []
    if recipe.objective.target > len(housable):
        problems.append(f"$.objective.target: {recipe.objective.target} species, but the generic player can house only "
                        f"{len(housable)} species of this recipe's")
    kind = recipe.objective.requiredKind
    if kind is not None and not any(placement.exhibit_kind(s) == kind for s in housable):
        problems.append(f"$.objective.requiredKind: the generic player can house no species of this recipe's in a {kind}")
    if problems:
        raise RecipeError(problems)


def load(path, objects=None, winnable=False):
    """The Recipe in the file at `path` (its id must match the file name), or RecipeError."""
    stem = os.path.splitext(os.path.basename(path))[0]
    try:
        with open(path) as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        raise RecipeError([f"{os.path.basename(path)}: not a readable JSON file ({e})"]) from e
    return parse(data, objects, stem, winnable)
