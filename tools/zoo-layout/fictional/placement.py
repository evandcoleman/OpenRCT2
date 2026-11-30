"""Where a fictional zoo's pieces go (M31 S5, D-3804, D-3808). `place(recipe, site)` returns (levelled site, Plan).

Ground first, then paths. Every piece that needs level ground gets a pad, levelled as the park's builders would have:
1. the entrance, on the north edge (every terrain style keeps dry ground there), facing south: a 3x5 block, rows 1-5;
2. the loop: a rect (LOOP_SIDES) plus a tile round it, as near the entrance as cheap ground allows. Its ring is the loop
   path; its inside is kept empty for the player (D-3808: a flat, owned plot beside the path);
3. each pen (rundown and working) and its apron, the pen sized to its level's band of the animals' space (D-3804);
4. a working zoo's exhibit house slot, beside the loop and at its height, when the recipe has display-only species.
All the pads are levelled together (site.levelled eases the ground between them to one-step slopes). Then the spine is
routed from the entrance to the loop, each pen's gate gets a spur to the network (a spur ends at its gate, so no dead
end), the house gets its queue line and exit (access.place_house), and the stalls (rct2.ride.* only) stand beside the
network nearest the entrance.
"""
from dataclasses import dataclass, field
from typing import List, Tuple

from replica import access
from replica.park import fixture_tiles
from replica.tables import DIR_STEP, SOUTH, Gate
from replica.validate import runs_of

from . import site as sitelib
from . import species as fs
from . import terrain as ft

LOOP_SIDES = (14, 12, 10, 8)  # the loop's rect, largest that fits first; its inside (side - 2) is the player's plot
GATE_X_MARGIN = 4
PAD_TRIES = 40  # levelling attempts per pad, cheapest candidates first
DIST_WEIGHT = 3  # earth moved per tile of distance from the pad's anchor (the entrance, or the loop)
BANDS = {"rundown": (0.60, 0.75), "working": (1.0, 1.5)}  # pen tiles over the animals' space
PENS = {"rundown": 2, "working": 3}
MIN_PEN_SIDE = {"rundown": 3, "working": 4}
MIN_PEN_AREA = {"rundown": 12, "working": 24}  # a pen of two small animals still reads as an exhibit
MAX_PEN_SIDE = 16
MAX_COUNT = 8
HOUSE_SLOT = 5  # a 3x3 house and its door tiles; the queue line runs on the apron round the slot
HOUSE_APRON = 2
STALLS = {"empty": (), "rundown": ("rct2.ride.burgb", "rct2.ride.drnks"),
          "working": ("rct2.ride.burgb", "rct2.ride.drnks", "rct2.ride.tlt1")}
N4 = sitelib.N4


class LayoutProblem(ValueError):
    pass


@dataclass
class Plan:
    entrance: Gate
    paths: set = field(default_factory=set)  # walking path tiles
    queue: set = field(default_factory=set)
    pens: List[dict] = field(default_factory=list)
    houses: List[dict] = field(default_factory=list)
    shops: List[dict] = field(default_factory=list)
    free_plots: List[Tuple[int, int, int, int]] = field(default_factory=list)
    anchors: dict = field(default_factory=dict)  # tile -> what stands there; new paths keep off
    loop: Tuple[int, int, int, int] = None


def rect_tiles(r):
    return [(x, y) for y in range(r[1], r[3] + 1) for x in range(r[0], r[2] + 1)]


def grow(r, k):
    return (r[0] - k, r[1] - k, r[2] + k, r[3] + k)


def ring_of(r):
    x0, y0, x1, y1 = r
    return {t for t in rect_tiles(r) if t[0] in (x0, x1) or t[1] in (y0, y1)}


def centre(r):
    return ((r[0] + r[2]) / 2, (r[1] + r[3]) / 2)


# -- pads --
class Pads:
    """The levelled ground: {tile: height} of every pad so far, the site levelled to them, and the tiles they take."""

    def __init__(self, site):
        self.base = site
        self.site = site
        self.fixed = {}
        self.taken = set()
        n = site.size
        self.dry = {t for t in site.slopes if 2 <= t[0] < n - 2 and 2 <= t[1] < n - 2 and t not in site.wet
                    and not any((t[0] + dx, t[1] + dy) in site.wet for dx, dy in sitelib.N8)}

    def try_level(self, tiles, height):
        fixed = {**self.fixed, **{t: height for t in tiles}}
        site = sitelib.levelled(self.base, fixed)
        if site is None or any(not site.flat(t) or site.height(t) != height for t in tiles):
            return False
        self.fixed, self.site = fixed, site
        self.taken |= set(tiles)
        return True

    def candidates(self, w, h, anchor, heights=()):
        """(key, pad rect, height) of every w x h pad on dry ground clear of the pads, cheapest first: earth moved to level
        it at its median height (or one of `heights`) plus DIST_WEIGHT a tile from `anchor`."""
        grid, n = self.site.grid, self.site.size
        out = []
        for y0 in range(2, n - 1 - h):
            for x0 in range(2, n - 1 - w):
                rect = (x0, y0, x0 + w - 1, y0 + h - 1)
                tiles = rect_tiles(rect)
                if any(t not in self.dry or t in self.taken for t in tiles):
                    continue
                hs = sorted(grid[t[1]][t[0]] for t in tiles)
                cx, cy = centre(rect)
                dist = abs(cx - anchor[0]) + abs(cy - anchor[1])
                for target in sorted({hs[len(hs) // 2], *heights}):
                    if ft.WATER_LEVEL <= target <= ft.BUILD_CEILING:
                        out.append((sum(abs(v - target) for v in hs) + DIST_WEIGHT * dist, rect, target))
        out.sort()
        return out

    def place(self, w, h, anchor, heights=(), only=None):
        """The first pad (rect, height) of candidates() that levels (at height `only` if given), taken; None when none of
        the cheapest PAD_TRIES does."""
        options = [c for c in self.candidates(w, h, anchor, heights) if only is None or c[2] == only]
        for _, rect, target in options[:PAD_TRIES]:
            if self.try_level(rect_tiles(rect), target):
                return rect, target
        return None


# -- 1. the entrance --
def entrance_block(ex):
    return [(x, y) for y in range(1, 6) for x in range(ex - 1, ex + 2)]


def place_entrance(pads):
    """The Gate for the cheapest levellable entrance block on the north edge (least earth moved, then nearest the middle).
    A block beside water (an island's causeway) may stand at the water level, the lowest a shore tile can be."""
    site, n = pads.site, pads.site.size
    options = []
    for ex in range(GATE_X_MARGIN, n - GATE_X_MARGIN):
        block = entrance_block(ex)
        if any(t in site.wet for t in block):
            continue
        shore = any((t[0] + dx, t[1] + dy) in site.wet for t in block for dx, dy in sitelib.N8)
        for height in sorted({site.height((ex, 4))} | ({ft.WATER_LEVEL} if shore else set())):
            cost = sum(abs(site.height(t) - height) for t in block)
            options.append((cost, abs(ex - n // 2), ex, height))
    for _, _, ex, height in sorted(options):
        if pads.try_level(entrance_block(ex), height):
            pads.taken |= {(x, y) for x in range(ex - 2, ex + 3) for y in range(0, 7)}
            return Gate("Main Gate", (ex, 3), SOUTH)
    raise LayoutProblem("no level ground on the north edge for the entrance")


# -- 2-4. the other pads --
def pen_shape(sid, level):
    """(count, width, height) of a pen for `sid` at `level`: the fewest animals (at least two) that a pen of at least
    MIN_PEN_AREA inside the level's band can hold, and the smallest, squarest such pen (width >= height)."""
    lo, hi = BANDS[level]
    side, least = MIN_PEN_SIDE[level], MIN_PEN_AREA[level]
    for count in range(2, MAX_COUNT + 1):
        need = fs.space(sid) * count
        shapes = sorted((w * h, w - h, w, h) for w in range(side, MAX_PEN_SIDE + 1)
                        for h in range(side, w + 1) if w * h >= least and lo <= w * h / need <= hi)
        if shapes:
            _, _, w, h = shapes[0]
            return count, w, h
    raise LayoutProblem(f"no pen shape for {sid} at the {level} level")


def pen_species(recipe):
    return [s for s in recipe.species if fs.lives_in_pen(s)]


def house_spec(recipe):
    return fs.house_displays([s for s in recipe.species if fs.is_display_only(s)])


def place_pads(recipe, pads, front):
    """(loop rect, [(sid, count, pen rect)], house slot or None) with every pad levelled."""
    loop = None
    for side in LOOP_SIDES:
        found = pads.place(side + 2, side + 2, front)
        if found:
            loop, loop_height = grow(found[0], -1), found[1]
            break
    if loop is None:
        raise LayoutProblem("no ground for the loop that can be levelled")
    pens = []
    if recipe.level != "empty":
        for sid in pen_species(recipe)[:PENS[recipe.level]]:
            count, w, h = pen_shape(sid, recipe.level)
            found = pads.place(w + 2, h + 2, centre(loop), (loop_height,)) or \
                pads.place(h + 2, w + 2, centre(loop), (loop_height,))
            if found is None:
                raise LayoutProblem(f"no ground for a {w}x{h} pen of {sid}")
            pens.append((sid, count, grow(found[0], -1)))
    slot = None
    if recipe.level == "working" and house_spec(recipe):
        side = HOUSE_SLOT + 2 * HOUSE_APRON
        found = pads.place(side, side, centre(loop), (loop_height,), only=loop_height)
        if found is None:
            raise LayoutProblem("no ground for the exhibit house beside the loop")
        slot = grow(found[0], -HOUSE_APRON)
    return loop, pens, slot


# -- paths --
def lay_loop(site, plan, loop, blocked):
    ring = ring_of(loop)
    inside = set(rect_tiles(loop)) - ring
    for t in inside:
        plan.anchors[t] = "plot"
    spine = sitelib.route(site, [plan.entrance.front], ring, blocked | set(plan.anchors), ring)
    if spine is None:
        raise LayoutProblem("no route from the entrance to the loop")
    plan.loop = loop
    plan.paths |= ring | set(spine)
    plan.free_plots.append(grow(loop, -1))


def habitat(sid, area):
    """(troughs, enrichment, foliage, ponds): a water exhibit's pool stands in for the ponds."""
    return (1, 1, max(1, area // 8), 2 if fs.needs_pond(sid) and not fs.water_exhibit(sid) else 0)


def pool_for(rect, direction, sid, hab):
    """The pool of a water exhibit: rows (or columns) a tile in from the gate's edge, behind the glass, deep enough that
    the land share comes nearest the animal's band; None when no depth clears the fixtures and holds its deep tiles."""
    x0, y0, x1, y1 = rect
    deep, (lo, hi) = fs.water_needs(sid)
    area = (x1 - x0 + 1) * (y1 - y0 + 1)
    fixtures = set(fixture_tiles(rect, hab))
    dx, dy = DIR_STEP[direction]
    ix0, iy0, ix1, iy1 = x0 + 1, y0 + 1, x1 - 1, y1 - 1
    best = None
    for d in range(1, (iy1 - iy0 if dy else ix1 - ix0) + 2):
        pool = ((ix0, iy1 - d + 1, ix1, iy1) if dy > 0 else (ix0, iy0, ix1, iy0 + d - 1) if dy < 0
                else (ix1 - d + 1, iy0, ix1, iy1) if dx > 0 else (ix0, iy0, ix0 + d - 1, iy1))
        tiles = rect_tiles(pool)
        if fixtures & set(tiles) or len(tiles) < deep:
            continue
        land = 100 * (area - len(tiles)) / area
        key = (max(lo - land, land - hi, 0), len(tiles))
        if best is None or key < best[0]:
            best = (key, pool)
    return best[1] if best else None


def gate_options(rect, hab):
    """(gate tile, outward direction, front tile) along each side of a pen rect, middle first, never a corner or fixture."""
    x0, y0, x1, y1 = rect
    fixtures = set(fixture_tiles(rect, hab))
    corners = {(x0, y0), (x1, y0), (x0, y1), (x1, y1)}
    out = []
    for direction, (dx, dy) in sorted(DIR_STEP.items()):
        if dx:
            x = x1 if dx > 0 else x0
            line = sorted(((x, y) for y in range(y0, y1 + 1)), key=lambda t: (abs(t[1] - (y0 + y1) / 2), t))
        else:
            y = y1 if dy > 0 else y0
            line = sorted(((x, y) for x in range(x0, x1 + 1)), key=lambda t: (abs(t[0] - (x0 + x1) / 2), t))
        out += [(g, direction, (g[0] + dx, g[1] + dy)) for g in line if g not in fixtures and g not in corners]
    return out


def lay_pen(site, plan, index, sid, count, rect, blocked):
    """The pen and the shortest spur from one of its gates to the network."""
    hab = habitat(sid, (rect[2] - rect[0] + 1) * (rect[3] - rect[1] + 1))
    tiles = rect_tiles(rect)
    pen_id = f"pen-{index}"
    for t in tiles:
        plan.anchors[t] = pen_id
    avoid = blocked | set(plan.anchors) | plan.queue
    best = None
    for gate, direction, front in gate_options(rect, hab):
        if front in avoid or not sitelib.edge_ok(site, front, gate):
            continue
        pool = pool_for(rect, direction, sid, hab) if fs.water_exhibit(sid) else None
        if fs.water_exhibit(sid) and pool is None:
            continue
        spur = [front] if front in plan.paths else sitelib.route(site, [front], plan.paths, avoid, plan.paths)
        if spur is not None and (best is None or len(spur) < len(best[0])):
            best = (spur, gate, direction, pool)
    if best is None:
        raise LayoutProblem(f"no gate of the {sid} pen can be joined to the network")
    spur, gate, direction, pool = best
    plan.paths |= set(spur)
    plan.pens.append({"id": pen_id, "rects": [rect], "barrier": fs.fence_for(sid), "species": sid, "count": count,
                      "surface": fs.surface(sid), "habitat": hab, "pool": pool, "gate": (gate, direction), "tiles": tiles})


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


def lay_house(site, plan, recipe, slot, blocked):
    house_id, theme, displays = house_spec(recipe)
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

    field = distance_field(plan.paths, n)
    ground = access.Ground(paths=set(plan.paths), is_free=is_free, walkable=site.flat, field=lambda: field)
    house = access.place_house(ground, "house", slot, free_tile, set(blocked))
    if house is None:
        raise LayoutProblem("no queue line and exit for the exhibit house")
    for t in slot_tiles:
        del plan.anchors[t]
    nx, ny = house.nw
    for t in rect_tiles((nx, ny, nx + 2, ny + 2)) + list(house.doors):
        plan.anchors[t] = "house"
    plan.paths |= set(house.exit_route) | set(house.connector) | {house.fronts[1]}
    plan.queue |= set(house.queue)
    plan.houses.append({"spec": (house_id, theme.replace("_", " ").title() + " House", [tuple(d) for d in displays]),
                        "nw": house.nw, "facing": house.facing})


def lay_stalls(site, plan, level, blocked):
    """Each stall on flat free ground beside a flat path tile at its height, nearest the entrance, a tile apart."""
    fx, fy = plan.entrance.front
    n = site.size
    used = set()
    for obj in STALLS[level]:
        avoid = blocked | set(plan.anchors) | plan.paths | plan.queue | used | access.ring(used | {(fx, fy)}, 1)
        best = None
        for t in sorted(site.slopes):
            if t in avoid or not site.flat(t) or not (2 <= t[0] < n - 2 and 2 <= t[1] < n - 2):
                continue
            for direction, (dx, dy) in sorted(DIR_STEP.items()):
                p = (t[0] + dx, t[1] + dy)
                if p in plan.paths and site.kind(p) == "flat" and site.height(p) == site.height(t):
                    key = (abs(t[0] - fx) + abs(t[1] - fy), t, direction)
                    best = key if best is None or key < best else best
        if best is None:
            raise LayoutProblem(f"no flat tile beside the path for {obj}")
        _, t, direction = best
        used.add(t)
        plan.anchors[t] = f"shop:{obj}"
        plan.shops.append({"object": obj, "tile": t, "facing": direction})


def place(recipe, site):
    """(levelled site, Plan) for a recipe's level on its terrain. Raises LayoutProblem when a piece finds no room."""
    pads = Pads(site)
    gate = place_entrance(pads)
    loop, pens, slot = place_pads(recipe, pads, gate.front)
    site = pads.site
    plan = Plan(entrance=gate)
    ex = gate.tile[0]
    blocked = {(x, y) for x in range(ex - 2, ex + 3) for y in range(0, 4)}  # the gate, its approach and a tile round them
    plan.paths.add(gate.front)
    pen_ground = {t for _, _, r in pens for t in rect_tiles(r)}
    slot_ground = set(rect_tiles(slot)) if slot else set()
    lay_loop(site, plan, loop, blocked | pen_ground | slot_ground)
    for index, (sid, count, rect) in enumerate(pens):
        lay_pen(site, plan, index, sid, count, rect, blocked | pen_ground | slot_ground)
    if slot:
        lay_house(site, plan, recipe, slot, blocked)
    lay_stalls(site, plan, recipe.level, blocked)
    plan.paths |= set(gate.approach)  # the unowned path outside the gate that guests spawn on
    return site, plan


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
