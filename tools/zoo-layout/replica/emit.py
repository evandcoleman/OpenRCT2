"""The layout JSON and the todo file for bronx-v1 (M29 S8b, schema v1 with the M29 additions)."""
from . import monorail, palette, vegetation, water
from .tables import AVIARY, DIR_NAME, EAST, GATE, HOUSES, MOAT_DEPTH, NET, NET_DOOR, NORTH, SOUTH, STAFF, STAND_INS, \
    STARTING_GUESTS, WEST, display_species, GATES, REVERSE, SIZE

NAME = "bronx-v1"
CREDITS = ("Outlines, water, footways, landuse and the monorail line: map data (c) OpenStreetMap contributors, ODbL "
           "(https://www.openstreetmap.org/copyright), fetched 2026-11-28 (the railway layer 2026-11-29); see "
           "docs/zoo/replica/REFERENCE.md section Sources. "
           "Elevation, gates and acreages: the Bronx Zoo's published map and pages, as transcribed in REFERENCE.md.")


def unown_rect(tiles):
    """The ownership rect [x0, y0, x1, y1] that covers `tiles`."""
    xs, ys = [t[0] for t in tiles], [t[1] for t in tiles]
    return [min(xs), min(ys), max(xs), max(ys)]


def layout_json(park, heights, low, high, scatter):
    bodies = []
    for b in park.bodies:
        if b.tiles:
            bodies.append({"level": b.level, "polygons": [[list(v) for v in r] for r in water.polygon_rings(b.tiles)],
                           "shore": True})
    pens = []
    for pen in park.pens:
        inside, direction = park.gates[pen["id"]]
        entry = {
            "rects": [list(r) for r in pen["rects"]],
            "barrier": pen["barrier"],
            "gate": {"tile": list(inside), "edge": DIR_NAME[direction], "object": GATE},
            "habitat": dict(zip(("troughs", "enrichment", "foliage", "ponds"), pen["habitat"])),
            "animals": [{"species": pen["species"], "count": pen["count"]}] if pen["species"] else [],
        }
        if pen["surface"]:
            entry["surface"] = pen["surface"]
        if pen["pool"]:
            glass = {WEST: EAST, EAST: WEST, SOUTH: NORTH, NORTH: SOUTH}[direction]
            entry["pool"] = {"rects": [list(pen["pool"])], "depth": 2, "glass": DIR_NAME[glass]}
        if pen["id"] not in park.no_scatter:
            entry["scatter"] = vegetation.pen_scatter(pen, park.free_tiles(pen))
        pens.append(entry)
    if park.aviary:
        pens.append({
            "rects": [list(park.aviary["rect"])],
            "barrier": NET,
            "door": {"object": NET_DOOR},
            "habitat": {"foliage": park.aviary["foliage"]},
            "animals": [{"species": AVIARY[1], "count": AVIARY[2]}],
        })
    houses, moats = [], []
    for h in park.houses:
        spec = HOUSES[h["piece"]["id"]]
        displays = []
        for entry in spec[2]:
            display = {"kind": entry[0]}
            if display_species(entry):
                display["species"] = [{"id": sid, "count": count} for sid, count in display_species(entry)]
            displays.append(display)
        houses.append({"object": spec[0], "name": spec[1], "tile": list(h["nw"]), "facing": DIR_NAME[h["facing"]],
                       "displays": displays})
    for m in park.moats:
        entry = {"kind": m["kind"], "rects": [list(m["rect"])], "depth": MOAT_DEPTH}
        if m["kind"] == "water":
            entry["level"] = heights[m["tile"]]
        moats.append(entry)
    stock = [(AVIARY[1], AVIARY[2])] if park.aviary else []
    stock += [(p["species"], p["count"]) for p in park.pens if p["species"]]
    shown = [pair for h in park.houses for entry in HOUSES[h["piece"]["id"]][2] for pair in display_species(entry)]
    # Animals in a house display are not animals for the goal (D-3416, D-3750): only the pens' count towards "animalsBy".
    animals = sum(c for _, c in stock)
    species = len({sid for sid, _ in stock + shown})
    queue = park.queue_tiles
    paths = [{"from": list(a), "to": list(b), **({"queue": True} if a in queue else {})} for a, b in park.runs]
    paths += [{"from": list(d.start), "to": list(d.end), "bridge": {"height": d.height}} for d in park.decks]
    return {
        "schemaVersion": 1,
        "seed": [1592590337, 1592590338],
        "map": {"width": SIZE, "height": SIZE},
        "terrain": {"baseHeight": 14, "heightmap": {"png": f"{NAME}-height.png", "origin": [1, 1], "low": low, "high": high}},
        "water": bodies,
        "ownership": {"ownAll": True, "unown": [unown_rect(g.approach) for g in GATES]},
        "entrances": [{"tile": list(g.tile), "facing": DIR_NAME[g.facing]} for g in GATES],
        "paths": paths,
        # a guest walks in the opposite way to its spawn's facing: in along the approach and through the gate
        "peepSpawns": [{"tile": list(g.approach[0]), "facing": DIR_NAME[REVERSE[g.facing]]} for g in GATES],
        "scenario": {
            "name": "Bronx Zoo, replica v1",
            "details": (f"The Bronx Zoo on its real ground: {len(pens)} pens and {len(houses)} exhibit houses along the zoo's own "
                        f"footways, the river crossed by bridges, {species} species housed and the empty pens waiting for their "
                        f"animals. House {animals + 20} animals by the end of year 3."),
            "category": "challenging",
            "objective": {"kind": "animalsBy", "year": 3, "target": animals + 20},
        },
        "unloadSpecies": [],
        "objects": [],
        "sceneryGroups": ["rct2.scenery_group.scgpathx", "zoo.scenery_group.plants", "zoo.scenery_group.fences",
                          "rct2.scenery_group.scgwater", *palette.SCENERY_GROUPS],
        "pens": pens,
        "houses": houses,
        "moats": moats,
        "scatter": scatter,
        "footprints": park.footprints,
        "shops": [{"object": s["object"], "tile": list(s["tile"]), "facing": DIR_NAME[s["facing"]]} for s in park.shops],
        "rides": [monorail.ride_entry(park, park.ride)] if park.ride else [],
        "staff": STAFF,
        "finances": {"cash": 600000.00, "loan": 0.00, "maxLoan": 0.00},
        "entranceFee": 6.00,
        "startingGuests": STARTING_GUESTS,
        "open": True,
        "credits": CREDITS,
    }


def gate_todo_lines():
    """The todo file's gates section (D-3790)."""
    lines = ["## Park entrances (D-3790)", ""]
    for g in GATES:
        lines.append(f"- {g.name}: entrance at {g.tile} facing {DIR_NAME[g.facing]} (H, the OSM gate node, REFERENCE section 3); "
                     f"guests spawn at {g.approach[0]} on an unowned two-tile approach and walk in.")
    lines += ["- The approaches are a stand-in for the street outside: the park owns the whole map, so a spawn stands two "
              "tiles outside its gate, not on the map edge. No other path runs on or beside an approach, so the OSM footway "
              "that ran south past the Asia Gate is cut there and the paths south of it join the network further west.",
              "- The other gates (Southern Boulevard, Bronx River) are not built. Gate placement still measures walks from the "
              f"{GATES[0].name}.", ""]
    return lines


def todo_text(park, stats):
    lines = ["# Replica v1: what is still guessed or not built", "",
             "Written by `tools/zoo-layout/make_replica.py`. Zone numbers are REFERENCE.md section 4. Replaces the v0 list: M29 "
             "moved the paths, water and outlines onto OSM and added bridges, trees and footprints.", "",
             "## Outlines (all guessed, marked L in REFERENCE)", "",
             "OSM maps no exhibit outlines at the Bronx Zoo (0 `zoo=enclosure` ways). Each outlined zone is its REFERENCE guess box "
             "scaled to the published acreage (40.5 tiles an acre; Bison Range ~800 tiles). Tiles are what the pens hold now.", ""]
    for z in stats["zones"]:
        lines.append(f"- Z{z['id']} {z['name']}: {z['tiles']} pen tiles for a target of {z['target']} "
                     f"({z['share']:.0%}), {z['pens']} pens ({', '.join(z['pen_ids'])})" + (f"; gave up {z['lost']} tiles to a smaller zone" if z["lost"] else ""))
    lines += ["", "### How overlapping boxes were resolved", "",
              "Zone boxes overlap (African Plains and Congo, Wild Asia with Tiger Mountain, Himalayan Highlands and Bison Range). The "
              "smaller zone keeps a contested tile (zones are taken by ascending target tiles, ties by zone number); the larger "
              "zone gives it up and grows outward over free ground nearest its centre until it is back at its target. Pens never "
              "touch (one tile apart), stay clear of paths by a tile, and stay two tiles off the water.", "",
              "Wild Asia and Bison Range land east of about x=84 (up to the zoo box edge at x=96) because of this regrowth to their "
              "acreage, not because the guess boxes reach there: their boxes end near the Bronx River, and the rest of each zone's "
              "target was grown over free ground. That east part is a guess with no source.", "",
              "### Pens that were split or added", ""]
    for p in park.pens:
        if p["id"] in {q["id"] for q in park.leftover}:
            lines.append(f"- `{p['id']}` (Z{p['zone']}): empty fenced pen, {len(p['tiles'])} tiles: {p['note']}")
    for note in park.notes:
        lines.append(f"- {note}")
    lines += ["", "## Fenced and empty (every species missing, or its exhibit type not built)", ""]
    for pen in park.pens:
        if not pen["species"] and pen["id"] not in {q["id"] for q in park.leftover}:
            lines.append(f"- Z{pen['zone']} `{pen['id']}`: {pen['note']}")
    placed = park.house_ids | ({AVIARY[0]} if park.aviary else set())
    lines += ["", "## Exhibit houses placed (M26: a 3x3 house on the flat footprint, its doors on the cheapest side to reach)", ""]
    for h in park.houses:
        piece = h["piece"]
        shown = []
        for entry in HOUSES[piece["id"]][2]:
            pairs = display_species(entry)
            if not pairs:
                shown.append(f"{entry[0]} (empty)")
            else:
                shown.append(f"{entry[0]}: " + " + ".join(
                    f"{count} {sid.split('.')[-1]}" + ("†" if sid in STAND_INS else "") for sid, count in pairs))
        lines.append(f"- Z{piece['zone']} `{piece['id']}` at {h['nw']} facing {DIR_NAME[h['facing']]}, "
                     f"{HOUSES[piece['id']][0].split('.')[-1]}, named \"{HOUSES[piece['id']][1]}\": {'; '.join(shown)}")
    lines += ["", "## Queue lines (D-3794)", "",
              "An RCT2 ride without a queue holds one waiting guest, and a guest turned away hides the ride, so a house on a bare path "
              "got under one visitor a day. Every house opens onto a queue line, as every RCT2 park builds one: a 3 to 8 tile queue "
              "from the entrance front to the walking network. It is a dead end (it touches walking path only at its join and beside "
              "the exit front), so wandering guests keep to the walking paths. The exit joins the network by its own path.", ""]
    for h in park.houses:
        lines.append(f"- `{h['piece']['id']}`: {len(h['queue'])} queue tiles from {h['queue'][0]} to {h['queue'][-1]}, joining at {h['join']}")
    if park.aviary:
        lines.append(f"- Z3 `{AVIARY[0]}`: walk-through net pen, {AVIARY[2]} {AVIARY[1].split('.')[-1]}, a path through its centre")
    lines += ["", "## Footprints (M29: large scenery on the reserved flat pads, limestone and brick pieces)", "",
              f"{len(park.footprints)} reserved footprints are filled with palette pieces and walled; a reserved box that the water "
              "margin cut (Jungle World) keeps the largest clear rect.", ""]
    lines += ["## Moats (M26)", ""]
    for m in park.moats:
        lines.append(f"- `{m['pen']}`: {m['kind']} moat on its guest side, with a path along it")
    left = {k: v for k, v in park.unplaced.items()}
    if left:
        lines += ["", "## Placed as plain footprints (no room)", ""] + [f"- `{k}`: {v}" for k, v in sorted(left.items())]
    lines += ["", "## Reserved, flat and path-connected, with no building", ""]
    for piece in park.reserved:
        if piece["id"] not in placed:
            lines.append(f"- Z{piece['zone']} `{piece['id']}` {piece['rect']}: {piece['what']}")
    lines += ["", "## Bridges (M29)", ""]
    for d in park.decks:
        kind = "hand-placed (not in OSM)" if d.is_hand else "OSM footway crossing, straightened"
        lines.append(f"- {d.name}: deck {d.start} to {d.end}, height {d.height}, over {len(d.wet)} wet tiles at level {d.level}; {kind}")
    lines += ["", "OSM has one footway over the Bronx River (the Bronx River Gate approach). The Wild Asia approach deck is hand placed: "
              "REFERENCE section 6 puts the Wild Asia road on the river's east side, OSM draws no crossing, and the far bank "
              "carries a short loop so the deck lands on a path. The northern ponds are water (M29b), so the footway that crossed the upper one is a short deck.", "",
              "The OSM river is 1 to 2 tiles wide, so where it runs along the tile diagonal it rasterises to a one-tile staircase that "
              "reads as a chain of puddles. Each diagonal step is widened to a 2x2 block (water.widen_diagonals), any corner-only "
              "join left is closed on the lower ground, and lone wet tiles are dropped. Added water keeps clear of the pens, "
              "reserved footprints, other water bodies (the shore rings need the room) and, for the widening, the OSM footways.", ""]
    lines += gate_todo_lines()
    lines += monorail.todo_lines(park)
    cut = getattr(park, "foliage_cut", [])
    if cut:
        lines += ["## Pens on slopes: habitat foliage cut to the flat ground free for it (the pen's own scatter covers the slopes)", ""]
        lines += [f"- `{pid}`: {want} planned, {room} placed" for pid, want, room in cut]
        lines.append("")
    lines += ["## Species still missing from the houses", "",
              "- Z3 Aquatic Bird House: the Magellanic penguin (no object; the Humboldt penguin† is not in this house)",
              "- Z10 World of Birds: the parrots (no object; the macaw† is not in this house)",
              "- Z15 World of Reptiles: the Cuban crocodile (no object; the Nile crocodile† is not in this house)",
              "- Z9 Amazing Amphibians: the Aldabra tortoise (giant_tortoise† is not in this house)",
              "- Z24 Congo Gorilla Forest: the hall holds one gorilla; the outdoor yard holds the rest",
              "- Z21 World of Darkness: the naked mole-rat is in the Mouse House (six displays a house); the nocturnal case would take it too", ""]
    lines += ["## Not modelled", "",
              "- Z6 Monkey House, Z25 Carter Giraffe Building: houses kept as footprints (closed or indoor winter quarters only).",
              "- Z11 Tiger Valley Pavilion (50, 59): no room between the Northern Ponds and the Tiger Mountain pen.",
              "- Z31 Mitsubishi Riverwalk: it runs on the far bank of the Bronx River, outside the fence.",
              "- Rides other than the Wild Asia Monorail (the Bug Carousel, REFERENCE row 13). Moats are on four pens only. Small OSM ponds (flamingos, sea lions, Fountain Circle) "
              "are not water bodies: their pens keep their own pools.", ""]
    return "\n".join(lines)
