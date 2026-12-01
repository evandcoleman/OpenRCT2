"""Where a fictional zoo's pieces go (M31 S5, D-3804, D-3808). `place(recipe, site)` returns (levelled site, Plan).

1. The entrance on the north edge (every style keeps dry ground there), facing south: a level 3x6 block, rows 1-6; its
   last row keeps level ground beside the spine for the stalls an empty or rundown zoo puts by the gate.
2. The main network (fictional/network.py): a circuit through the land, bridges where water parts it, cross paths and
   the spine from the gate, graded as it is routed (fictional/grade.py); each path tile's ground is fixed as it is laid,
   so nothing after can tilt it.
3. Pads along the network (fictional/pads.py): pens, exhibit-house slots and expansion plots, each levelled flush against
   a flat path tile at its height. Pens scale with the map and the level (D-3804); plots with the buildable land
   (D-3808: one per PLOT_LAND tiles, so tight land like an island gets fewer).
4. Each house gets its queue line and exit (access.place_house); a house that cannot is left as a plot.
5. Stalls (rct2.ride.* only) beside the network: by the entrance in empty and rundown zoos, spread out in working ones.
"""
import math
from dataclasses import dataclass, field
from typing import List, Tuple

from replica import access
from replica.bridges import near_water
from replica.tables import DIR_STEP, SOUTH, Gate
from replica.validate import runs_of

from . import network
from . import pads as padlib
from . import recipe as reciplib
from . import site as sitelib
from . import species as fs
from .ground import Ground

GATE_X_MARGIN = 4
PENS = {"empty": {64: 0, 96: 0, 128: 0}, "rundown": {64: 4, 96: 6, 128: 8}, "working": {64: 6, 96: 10, 128: 14}}
# the fewest prebuilt pens a level may have: a draw that places fewer is re-drawn (layout.laid_out)
PEN_FLOOR = {"empty": {64: 0, 96: 0, 128: 0}, "rundown": {64: 3, 96: 5, 128: 6}, "working": {64: 5, 96: 8, 128: 11}}
HOUSES = {64: 1, 96: 2, 128: 3}
PLOT_EXTRA = 1  # plots beyond the size^2 / 350 the generic player needs
BANDS = {"rundown": (0.60, 0.75), "working": (1.0, 1.5)}  # pen tiles over the animals' space
MIN_PEN_SIDE = {"rundown": 3, "working": 4}
MIN_PEN_AREA = {"rundown": 12, "working": 24}
MAX_PEN_SIDE = 16
MAX_COUNT = 8
MAX_WATER_COUNT = 16  # otters and penguins live in colonies: a pool-sized pen in the band takes a dozen of them
STALLS = {"empty": {64: 0, 96: 0, 128: 0}, "rundown": {64: 2, 96: 2, 128: 2}, "working": {64: 5, 96: 8, 128: 11}}
STALL_OBJECTS = {"empty": ("rct2.ride.burgb", "rct2.ride.drnks"), "rundown": ("rct2.ride.burgb", "rct2.ride.drnks"),
                 "working": ("rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1", "rct2.ride.infok")}
N4 = sitelib.N4


class LayoutProblem(ValueError):
    pass


@dataclass
class Plan:
    entrance: Gate
    paths: set = field(default_factory=set)  # walking path tiles (bridge decks apart)
    queue: set = field(default_factory=set)
    decks: list = field(default_factory=list)
    pens: List[dict] = field(default_factory=list)
    houses: List[dict] = field(default_factory=list)
    shops: List[dict] = field(default_factory=list)
    free_plots: List[Tuple[int, int, int, int]] = field(default_factory=list)
    anchors: dict = field(default_factory=dict)  # tile -> what stands there


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


COVERAGE = 0.6  # the share of the buildable land that must lie within size // 8 tiles of the walking network
PLOT_LAND = 350  # land tiles per expansion plot
PLOT_SHARE = 0.9  # a draw may fall this far short of the target (hills squeeze the network); fewer is re-drawn
SHORE_RING = 2  # tiles this near water cannot hold a pad at path height


def plot_land(site):
    """Land a plot could take: dry, two in from the edge, under the build ceiling and clear of the shore rings."""
    return network.land_of(site) - near_water(site.wet, SHORE_RING)


def plots_needed(site):
    """Expansion plots scale with the buildable land, not the map: tight land (an island) gets fewer."""
    return -(-len(plot_land(site)) // PLOT_LAND)


# -- 1. the entrance --
ENTRANCE_DEPTH = 6  # the block's last row
def place_entrance(ground):
    """The Gate for the cheapest levellable entrance block on the north edge (least earth moved, then nearest the middle).
    A block beside water (an island's causeway) may stand at the water level, the lowest a shore tile can be."""
    site = ground.site()
    n = site.size
    options = []
    for ex in range(GATE_X_MARGIN, n - GATE_X_MARGIN):
        rect = (ex - 1, 1, ex + 1, ENTRANCE_DEPTH)
        block = rect_tiles(rect)
        if any(t in site.wet for t in block):
            continue
        for height in sorted({site.height((ex, 4)), network.ft.WATER_LEVEL}):
            if ground.fits(block, height):
                cost = sum(abs(site.height(t) - height) for t in block)
                options.append((cost, abs(ex - n // 2), ex, height, rect))
    if not options:
        raise LayoutProblem("no level ground on the north edge for the entrance")
    _, _, ex, height, rect = min(options)
    ground.add_rect(rect, height)
    return Gate("Main Gate", (ex, 3), SOUTH)


def edges_of(site, tiles):
    return {(a, b) for a in tiles for b in ((a[0] + 1, a[1]), (a[0], a[1] + 1)) if b in tiles and sitelib.edge_ok(site, a, b)}


# -- 3. pieces --
def pen_shape(sid, level):
    """(count, width, depth) of a pen for `sid` at `level`, or None when no pen in the band holds the animal (rundown
    penguins: a pool-sized pen cramped enough would take two dozen): the fewest animals (at least two) that a pen of at least
    MIN_PEN_AREA inside the level's band can hold, and the smallest, squarest such pen (width >= depth). A water
    exhibit's pen must also hold its pool whichever way it turns, on every gate edge but the fixtures' side."""
    lo, hi = BANDS[level]
    side, least = MIN_PEN_SIDE[level], MIN_PEN_AREA[level]
    for count in range(2, (MAX_WATER_COUNT if fs.water_exhibit(sid) else MAX_COUNT) + 1):
        need = fs.space(sid) * count
        shapes = sorted((w * h, w - h, w, h) for w in range(side, MAX_PEN_SIDE + 1)
                        for h in range(side, w + 1) if w * h >= least and lo <= w * h / need <= hi
                        and pool_fits(sid, w, h))
        if shapes:
            _, _, w, h = shapes[0]
            return count, w, h
    return None


POOL_EDGES = 3  # gate edges a water exhibit's pool must fit behind: all but the side the habitat fixtures stand on


def pool_fits(sid, w, h):
    """Whether a w x h pen holds `sid`'s pool behind POOL_EDGES of its gate edges, either way round (always, for a land
    animal)."""
    if not fs.water_exhibit(sid):
        return True
    return all(sum(padlib.pool_for(rect, direction, sid, padlib.habitat(sid, rect)) is not None for direction in range(4))
               >= POOL_EDGES for rect in ((0, 0, w - 1, h - 1), (0, 0, h - 1, w - 1)))


def pen_species(recipe):
    """{species: (count, width, depth)} for the recipe's species some pen at its level holds (none at the empty level)."""
    if recipe.level not in BANDS:
        return {}
    shapes = {s: pen_shape(s, recipe.level) for s in recipe.species if fs.lives_in_pen(s)}
    return {s: shape for s, shape in shapes.items() if shape}


def house_specs(recipe):
    """The exhibit houses a working zoo prebuilds, within HOUSES for its size: the aquarium for the recipe's tank animals
    first (D-3824), then the houses showing the most of its display-only species. Empty above the working level."""
    if recipe.level != "working":
        return []
    aquarium = fs.aquarium_option(recipe.species)
    options = fs.house_options([s for s in recipe.species if fs.is_display_only(s)])
    return ([aquarium] if aquarium else []) + options[:HOUSES[recipe.size] - bool(aquarium)]


def displayed_species(recipe):
    """The species the recipe's prebuilt houses show."""
    return {sid for _, _, displays in house_specs(recipe) for _, sid, _ in displays}


def researched_animals(recipe):
    return [i for step in recipe.research if step.kind == "animals" for i in step.ids]


def tank_species_housed(recipe):
    """The aquarium species the prebuilt aquarium holds or the generic player can stock into its tanks (research never makes
    an aquarium available, so no aquarium means none)."""
    aquarium = next((spec for spec in house_specs(recipe) if spec[0] == fs.AQUARIUM), None)
    if aquarium is None:
        return set()
    return fs.tank_species_housed(aquarium[2], [s for s in list(recipe.species) + researched_animals(recipe) if fs.is_aquarium(s)])


def unhoused_tank_species(recipe):
    """[(JSON path, species)] of the recipe's aquarium species no prebuilt tank can hold: nothing researches an aquarium, so a
    tank animal at a level with no aquarium (or whose kind has no tank in it, or whose group no tank can stock) would be
    bought and never housed. Species entries first, then research entries."""
    housed = tank_species_housed(recipe)
    out = [(f"$.species[{i}]", s) for i, s in enumerate(recipe.species) if fs.is_aquarium(s) and s not in housed]
    for j, step in enumerate(recipe.research):
        if step.kind == "animals":
            out += [(f"$.research[{j}].animals[{k}]", s) for k, s in enumerate(step.ids)
                    if fs.is_aquarium(s) and s not in housed and s not in recipe.species]
    return out


def exhibit_kind(sid):
    """The kind of exhibit the objective counts an animal in (ZooObjectives.cpp): tank (an aquarium tank or any other house
    display: they share the aquarium's record), water (pool), aviary (a flyer that needs a net) or pen."""
    if fs.is_aquarium(sid) or fs.is_display_only(sid):
        return "tank"
    if fs.water_exhibit(sid):
        return "water"
    return "pen" if fs.lives_in_pen(sid) else "aviary"


def player_housable(recipe):
    """The distinct species the generic player can house for the recipe (D-3825), as a set: the pen, water and aviary species
    of species plus research (it builds those), the species the prebuilt houses show, and the aquarium species it can stock
    into the prebuilt tanks (it never builds a house or an aquarium)."""
    pool = list(dict.fromkeys(list(recipe.species) + researched_animals(recipe)))
    return ({s for s in pool if not fs.is_aquarium(s) and not fs.is_display_only(s)} | displayed_species(recipe)
            | tank_species_housed(recipe))


def check_recipe(recipe):
    """RecipeError at $.species when the recipe's level prebuilds pens and none of its species can fill one (penguins alone
    at rundown: no rundown pen holds them; display-only species: they live in houses), or at the JSON path of every aquarium
    species no prebuilt tank holds (D-3824: said, not dropped)."""
    if recipe.level in BANDS and not pen_species(recipe):
        raise reciplib.RecipeError([f"$.species: a {recipe.level} zoo prebuilds pens, but no pen at that level holds any of "
                                    f"{', '.join(recipe.species)}"])
    lost = unhoused_tank_species(recipe)
    if lost:
        raise reciplib.RecipeError([f"{path}: {sid} lives in an aquarium tank, and a {recipe.level} {recipe.size}x{recipe.size} "
                                    f"zoo prebuilds no tank that can hold it (research never makes an aquarium available)"
                                    for path, sid in lost])


def items_for(recipe, site):
    """The pens (the recipe's pen species in turn), houses (one per theme the display species fill) and plots to place."""
    size, level = recipe.size, recipe.level
    shapes = pen_species(recipe)  # a species no pen at this level holds is not prebuilt here
    species = list(shapes)
    pens = []
    for i in range(PENS[level][size] if species else 0):
        sid = species[i % len(species)]
        count, w, h = shapes[sid]
        pens.append(padlib.Item("pen", sid, count, tuple(sorted({(w, h), (h, w)}))))
    houses = [padlib.Item("house", dims=((padlib.HOUSE_PAD, padlib.HOUSE_PAD),), spec=o) for o in house_specs(recipe)]
    plots = [padlib.Item("plot", dims=padlib.PLOT_SIDES) for _ in range(plots_needed(site) + PLOT_EXTRA)]
    return padlib.interleave(pens, houses, plots)


def lay_pen(plan, index, pad):
    sid = pad.item.sid
    pen_id = f"pen-{index}"
    for t in pad.tiles:
        plan.anchors[t] = pen_id
    plan.pens.append({"id": pen_id, "rects": [pad.rect], "barrier": fs.fence_for(sid), "species": sid,
                      "count": pad.item.count, "surface": fs.surface(sid), "habitat": pad.habitat, "pool": pad.pool,
                      "gate": pad.gate, "tiles": pad.tiles})


def lay_plot(plan, rect):
    for t in rect_tiles(rect):
        plan.anchors[t] = "plot"
    plan.free_plots.append(rect)


# -- 4. houses --
def lay_house(site, plan, spec, slot, blocked):
    """The house in `slot` with its queue line and exit; False (nothing laid) when no door side can have both."""
    house_id, theme, displays = spec
    n = site.size
    slot_tiles = set(rect_tiles(slot))
    for t in slot_tiles:
        plan.anchors[t] = "house"

    def inside(t):
        return 2 <= t[0] < n - 2 and 2 <= t[1] < n - 2

    def is_free(t, avoid):
        return (site.flat(t) and inside(t) and t not in avoid and t not in blocked and t not in plan.anchors
                and t not in plan.queue and sitelib.joins_cleanly(site, t, plan.paths))

    def free_tile(t, owner=None):
        return site.flat(t) and inside(t) and t not in blocked and plan.anchors.get(t) == owner

    field_ = distance_field(plan.paths, n)
    ground = access.Ground(paths=set(plan.paths), is_free=is_free, walkable=site.flat, field=lambda: field_)
    house = access.place_house(ground, "house", slot, free_tile, set(blocked))
    for t in slot_tiles:
        del plan.anchors[t]
    if house is None:
        return False
    nx, ny = house.nw
    for t in rect_tiles((nx, ny, nx + 2, ny + 2)) + list(house.doors):
        plan.anchors[t] = "house"
    plan.paths |= set(house.exit_route) | set(house.connector) | {house.fronts[1]}
    plan.queue |= set(house.queue)
    for t in house.queue:
        plan.anchors[t] = "queue"
    plan.houses.append({"spec": (house_id, theme.replace("_", " ").title() + " House", [tuple(d) for d in displays]),
                        "nw": house.nw, "facing": house.facing})
    return True


def distance_field(sources, size):
    """{tile: 4-neighbour steps to the nearest of `sources`} over the whole map (the house routes' heuristic)."""
    dist = {t: 0 for t in sources}
    todo = sorted(sources)
    while todo:
        nxt = []
        for x, y in todo:
            for dx, dy in N4:
                m = (x + dx, y + dy)
                if 0 <= m[0] < size and 0 <= m[1] < size and m not in dist:
                    dist[m] = dist[(x, y)] + 1
                    nxt.append(m)
        todo = nxt
    return dist


# -- 5. stalls --
def stall_sites(site, plan, blocked):
    """(tile, facing) of every flat free tile beside a flat path tile at its height."""
    n = site.size
    fx, fy = plan.entrance.front
    out = []
    for t in sorted(site.slopes):
        if (t in blocked or t in plan.anchors or t in plan.paths or not site.flat(t) or max(abs(t[0] - fx), abs(t[1] - fy)) <= 1
                or not (2 <= t[0] < n - 2 and 2 <= t[1] < n - 2)):
            continue
        for direction, (dx, dy) in sorted(DIR_STEP.items()):
            p = (t[0] + dx, t[1] + dy)
            if p in plan.paths and site.kind(p) == "flat" and site.height(p) == site.height(t):
                out.append((t, direction))
                break
    return out


def lay_stalls(site, plan, recipe, blocked):
    """The first stall nearest the entrance; then, in a working zoo, each next one as far from the others as it can be (in
    empty and rundown zoos, the next nearest the entrance). Stalls keep a tile apart."""
    fx, fy = plan.entrance.front
    objects = STALL_OBJECTS[recipe.level]
    sites = stall_sites(site, plan, blocked)
    chosen = []
    for i in range(STALLS[recipe.level][recipe.size]):
        open_ = [(t, d) for t, d in sites if all(max(abs(t[0] - c[0]), abs(t[1] - c[1])) > 1 for c, _ in chosen)]
        if not open_:
            break
        if chosen and recipe.level == "working":
            pick = max(open_, key=lambda s: (min(abs(s[0][0] - c[0]) + abs(s[0][1] - c[1]) for c, _ in chosen),
                                             -s[0][1], -s[0][0]))
        else:
            pick = min(open_, key=lambda s: (abs(s[0][0] - fx) + abs(s[0][1] - fy), s))
        chosen.append(pick)
        t, direction = pick
        obj = objects[i % len(objects)]
        plan.anchors[t] = f"shop:{obj}"
        plan.shops.append({"object": obj, "tile": t, "facing": direction})


# -- the whole --
def place(recipe, site):
    """(levelled site, Plan) for a recipe's level on its terrain. Raises LayoutProblem when the network cannot be laid."""
    ground = Ground(site)
    gate = place_entrance(ground)
    ex = gate.tile[0]
    blocked = {(x, y) for x in range(ex - 2, ex + 3) for y in range(0, 4)}  # the gate, its approach and a tile round them
    zone = {(x, y) for x in range(ex - 3, ex + 4) for y in range(0, 7)}  # kept clear of pads and waypoints
    try:
        net, site = network.plan(ground, gate, blocked, zone - {gate.front})
    except ValueError as e:
        raise LayoutProblem(str(e)) from e
    edges = edges_of(site, net.paths)
    deck_tiles = {t for d in net.decks for t in d.tiles}
    beside_decks = {(x + dx, y + dy) for x, y in deck_tiles for dx, dy in sitelib.N8}
    planner = padlib.Planner(ground, site, net.paths, blocked | zone | deck_tiles | beside_decks)
    anchors = [t for t in net.order if site.kind(t) == "flat" and t not in zone]
    items = items_for(recipe, site)
    unplaced = planner.place(items, anchors, max(2, len(anchors) // (len(items) + 2)))
    pens = sum(item.kind == "pen" for item in items) - sum(item.kind == "pen" for item in unplaced)
    floor = PEN_FLOOR[recipe.level][recipe.size] if any(item.kind == "pen" for item in items) else 0
    if pens < floor:
        raise LayoutProblem(f"only {pens} of the {floor} pens a {recipe.level} zoo needs fit")
    plots = sum(item.kind == "plot" for item in items) - sum(item.kind == "plot" for item in unplaced)
    if plots < math.ceil(PLOT_SHARE * plots_needed(site)):
        raise LayoutProblem(f"only {plots} of the {plots_needed(site)} expansion plots fit")
    site = ground.site()
    plan = Plan(entrance=gate, paths=set(net.paths), decks=list(net.decks))
    verify(site, plan, edges, planner.pads)
    houses = []
    for pad in planner.pads:
        if pad.item.kind == "pen":
            lay_pen(plan, len(plan.pens), pad)
        elif pad.item.kind == "plot":
            lay_plot(plan, pad.rect)
        else:
            houses.append(pad)
    for pad in houses:
        if not lay_house(site, plan, pad.item.spec, padlib.grow(pad.rect, -padlib.HOUSE_APRON), blocked | deck_tiles):
            lay_plot(plan, pad.rect)
    lay_stalls(site, plan, recipe, blocked | deck_tiles)
    plan.paths |= set(gate.approach)  # the unowned path outside the gate that guests spawn on
    problems = check_paths(site, plan)
    if problems:
        raise LayoutProblem(f"paths off the slope rules: {problems[:4]}")
    covered = coverage(site, plan)
    if covered < COVERAGE:
        raise LayoutProblem(f"the network covers only {covered:.2f} of the land (under {COVERAGE})")
    return site, plan


def coverage(site, plan):
    """The share of the buildable land within size // 8 tiles (either axis) of the walking network guests reach from the
    entrance (paths and bridge decks)."""
    walking = plan.paths | {t for d in plan.decks for t in d.tiles}
    reached, todo = {plan.entrance.front}, [plan.entrance.front]
    for t in todo:
        for dx, dy in N4:
            m = (t[0] + dx, t[1] + dy)
            if m in walking and m not in reached:
                reached.add(m)
                todo.append(m)
    reach = site.size // 8
    near = {(x + dx, y) for x, y in reached for dx in range(-reach, reach + 1)}
    near = {(x, y + dy) for x, y in near for dy in range(-reach, reach + 1)}
    land = network.land_of(site)
    return len(land & near) / len(land)


def verify(site, plan, edges, pads):
    """Raises LayoutProblem when levelling the pads broke a path joint, a bridge or a pad's flatness (it never should)."""
    broken = sorted(e for e in edges if not sitelib.edge_ok(site, *e))
    if broken:
        raise LayoutProblem(f"levelling broke path joints {broken[:4]}")
    for pad in pads:
        bad = [t for t in pad.tiles if not site.flat(t) or site.height(t) != pad.height]
        if bad:
            raise LayoutProblem(f"a {pad.item.kind} pad is not level at {bad[:4]}")
    for deck in plan.decks:
        for t in deck.tiles:
            if max(site.corners(t).values()) > deck.height - network.ft.STEP:
                raise LayoutProblem(f"the deck {deck.start}-{deck.end} has no clearance at {t}")
        for t in deck.landings:
            if not site.flat(t) or site.height(t) != deck.height:
                raise LayoutProblem(f"the deck {deck.start}-{deck.end} has no landing at {t}")


def check_paths(site, plan):
    """Path tiles that break the loader's slope rules, as (tile, why); empty when every run is valid."""
    problems = []
    for tiles in (plan.paths, plan.queue):
        for a, b in runs_of(set(tiles)):
            along_x = a[1] == b[1] and a[0] != b[0]
            for t in rect_tiles((a[0], a[1], b[0], b[1])):
                kind = site.kind(t)
                if kind not in ("flat", "alongX" if along_x else "alongY"):
                    problems.append((t, f"{kind} in the run {a}-{b}"))
    return problems


def staff_for(recipe, plan):
    if recipe.level == "empty":
        return {"zookeepers": 0, "vets": 0, "mechanics": 0}
    if recipe.level == "rundown":  # D-3800: enough hands that the neglected pens are fed before illness spreads
        return {"zookeepers": math.ceil(len(plan.pens) / 2), "vets": math.ceil(len(plan.pens) / 4), "mechanics": 0}
    return {"zookeepers": max(2, math.ceil(len(plan.pens) / 3)), "vets": 1, "mechanics": 0}
