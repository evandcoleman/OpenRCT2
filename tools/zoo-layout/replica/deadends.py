"""Dead ends in the emitted path network (bronx-polish).

A walking path that stops for no reason is a dead end a guest wanders into and back out of. A path tile with a single
neighbour is fine only where something stands at its end: a park entrance's approach, the front of a pen gate, a house door
or a kiosk, the monorail's station doors, a building's side, or the first tile of a queue line (queues are dead ends by design, D-3794: it is the front of a house door). Every
other single-neighbour tile is a stub that leads nowhere. Reads the layout dict `emit.layout_json` returns, nothing else.
"""
from .tables import N4

OPPOSITE = {"north": "south", "south": "north", "east": "west", "west": "east"}
FACING = {"north": (0, -1), "south": (0, 1), "east": (1, 0), "west": (-1, 0)}


def _line(entry):
    (x0, y0), (x1, y1) = entry["from"], entry["to"]
    return {(x, y) for y in range(min(y0, y1), max(y0, y1) + 1) for x in range(min(x0, x1), max(x0, x1) + 1)}


def _ahead(tile, facing):
    dx, dy = FACING[facing]
    return (tile[0] + dx, tile[1] + dy)


def path_tiles(layout):
    return set().union(*(_line(p) for p in layout["paths"]))


def neighbours(tile, tiles):
    return [m for m in ((tile[0] + dx, tile[1] + dy) for dx, dy in N4) if m in tiles]


def allowed_ends(layout, door_fronts):
    """The tiles where a path may end: `door_fronts(house)` gives the two path tiles in front of a house's doors."""
    ends = {tuple(s["tile"]) for s in layout["peepSpawns"]}
    for e in layout["entrances"]:  # the tile outside the gate (where guests spawn) and the one inside
        ends |= {_ahead(tuple(e["tile"]), e["facing"]), _ahead(tuple(e["tile"]), OPPOSITE[e["facing"]])}
    ends |= {_ahead(tuple(s["tile"]), s["facing"]) for s in layout["shops"]}
    ends |= {_ahead(tuple(p["gate"]["tile"]), p["gate"]["edge"]) for p in layout["pens"] if p.get("gate")}
    for house in layout["houses"]:
        ends |= set(door_fronts(house))
    for x0, y0, x1, y1 in (f["rect"] for f in layout["footprints"]):  # a building's side: the spur a reserved piece hangs on
        ends |= {t for x in range(x0 - 1, x1 + 2) for y in range(y0 - 1, y1 + 2) for t in [(x, y)]
                 if (x0 <= x <= x1) != (y0 <= y <= y1)}
    for ride in layout["rides"]:  # the monorail's doors and the path tile each opens onto
        for door in (tuple(ride["entrance"]), tuple(ride["exit"])):
            ends |= {door, *((door[0] + dx, door[1] + dy) for dx, dy in N4)}
    return ends


def dead_ends(layout, door_fronts):
    """Single-neighbour path tiles (and isolated ones) with nothing at their end, sorted."""
    tiles = path_tiles(layout)
    ok = allowed_ends(layout, door_fronts)
    return sorted(t for t in tiles if len(neighbours(t, tiles)) <= 1 and t not in ok)


def orphan_landings(layout):
    """The landings of bridge decks that have no walk beside them: a deck's two end tiles along its axis must be path tiles that
    touch a path tile other than the deck itself (a bridge to nowhere otherwise)."""
    tiles = path_tiles(layout)
    orphans = []
    for entry in layout["paths"]:
        if "bridge" not in entry:
            continue
        deck = _line(entry)
        (x0, y0), (x1, y1) = entry["from"], entry["to"]
        step = (1, 0) if y0 == y1 else (0, 1)
        for landing in ((min(x0, x1) - step[0], min(y0, y1) - step[1]), (max(x0, x1) + step[0], max(y0, y1) + step[1])):
            if landing not in tiles or not [m for m in neighbours(landing, tiles) if m not in deck]:
                orphans.append(landing)
    return sorted(orphans)
