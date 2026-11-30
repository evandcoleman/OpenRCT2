"""The Wild Asia Monorail in replica v1 (M30 S4, D-3786, D-3787). The route is tables.MONORAIL (its sources are there).

Two steps, either side of the height solve:
1. `reserve(park)`, before the paths' spurs and the pens grow: checks the route's tiles against what is laid, keeps new paths,
   shops, houses and moats off them, levels the station and its entrance and exit, and keeps pens from growing under the low
   track near the station (APPROACH route tiles each side, where the track climbs out of the station and back down into it).
   Elsewhere the track passes over the pens it meets.
2. `plan(park, grid, slopes)`, on the settled terrain: chooses the slopes with track.solve_z and re-checks the whole loop with
   track.check. Both fail loudly (track.NoSolution); nothing is clamped.
"""
import json
import os
from functools import lru_cache
from typing import Dict, List, NamedTuple, Optional, Sequence, Tuple

from . import terrain, track
from .tables import DIR_NAME, MONORAIL, SIZE

Tile = Tuple[int, int]

STATION_LEN = 6  # begin, 4 middle, end: five mono1 cars (plan, settled questions)
APPROACH = 14  # route tiles each side of the station kept off pen growth: the climb out of and the descent into the station
OBJECTS = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "data", "zoo", "objects"))


class Ride(NamedTuple):
    pieces: Tuple[str, ...]
    start: track.Cursor
    entrance: Tile
    exit: Tile


def route_tiles(corners: Sequence[Tile]) -> List[Tile]:
    """The closed loop through `corners` (each leg straight along x or y), from corners[0]."""
    tiles = []
    for a, b in zip(corners, list(corners[1:]) + [corners[0]]):
        if a[0] != b[0] and a[1] != b[1]:
            raise ValueError(f"the monorail leg {a} -> {b} is not straight")
        dx, dy = (b[0] > a[0]) - (b[0] < a[0]), (b[1] > a[1]) - (b[1] < a[1])
        t = a
        while t != b:
            tiles.append(t)
            t = (t[0] + dx, t[1] + dy)
    return tiles


def _start(route: Sequence[Tile], z: int) -> track.Cursor:
    step = (route[1][0] - route[0][0], route[1][1] - route[0][1])
    return track.Cursor(route[0], track.DELTA.index(step), z)


def flat_layout(spec=MONORAIL) -> Tuple[List[str], track.Layout, List[int]]:
    """The route's flat pieces laid out (at z 0), and the route position each placement starts at."""
    route = route_tiles(spec["route"])
    pieces = track.pieces_for(route, STATION_LEN)
    layout = track.trace(pieces, _start(route, 0))
    positions, at = [], 0
    for placement in layout.placements:
        positions.append(at)
        at += 3 if placement.name.endswith("QuarterTurn3Tiles") else 1
    if at != len(route):
        raise ValueError(f"the pieces cover {at} route tiles, the route has {len(route)}")
    return pieces, layout, positions


def station_tiles(layout: track.Layout) -> List[Tile]:
    return [t for p in layout.placements if p.name in track.STATIONS for t in p.footprint]


def door_front(door: Tile, station: Sequence[Tile]) -> Optional[Tile]:
    """The tile a guest walks in from: across the door from the one station tile beside it (None when that is not one)."""
    beside = [s for s in station if abs(s[0] - door[0]) + abs(s[1] - door[1]) == 1]
    if len(beside) != 1:
        return None
    return (2 * door[0] - beside[0][0], 2 * door[1] - beside[0][1])


def footprint(layout: track.Layout) -> List[Tile]:
    return [t for p in layout.placements for t in p.footprint]


def approach_tiles(layout: track.Layout, positions: Sequence[int], route_len: int) -> set:
    """The station and the footprint of every piece within APPROACH route tiles of it, both ways round the loop."""
    near = set()
    for placement, at in zip(layout.placements, positions):
        if at < STATION_LEN + APPROACH or at >= route_len - APPROACH:
            near.update(placement.footprint)
    return near


def _fixtures(park) -> Dict[Tile, str]:
    from .park import fixture_tiles, rect_tiles  # noqa: WPS433 (park imports this module)
    out = {}
    for pen in park.pens:
        for t in fixture_tiles(pen["seed"], pen["habitat"]):
            out[t] = f"a fixture of {pen['id']}"
        if pen["pool"]:
            for t in rect_tiles(pen["pool"]):
                out[t] = f"the pool of {pen['id']}"
    return out


def door_fronts(spec=MONORAIL):
    """The path tiles the station's entrance and exit open onto."""
    _, layout, _ = flat_layout(spec)
    station = station_tiles(layout)
    return {front for door in (spec["entrance"], spec["exit"]) if (front := door_front(door, station)) is not None}


def reserve(park, spec=MONORAIL) -> None:
    """Claims the route on the laid-out park (see the module docstring). Appends to park.failures what is in the way."""
    _, layout, positions = flat_layout(spec)
    station = station_tiles(layout)
    tiles = footprint(layout)
    doors = [spec["entrance"], spec["exit"]]
    pen_of = {t: p["id"] for p in park.pens for t in p["tiles"]}
    fixtures = _fixtures(park)
    problems = []
    for t in tiles + doors:
        owner = park.anchor_of.get(t)
        if not (1 <= t[0] <= SIZE - 2 and 1 <= t[1] <= SIZE - 2):
            problems.append(f"monorail: {t} is off the usable map")
        elif t in park.wet:
            problems.append(f"monorail: {t} is in the water (the route keeps to the west bank)")
        elif t in park.paths:
            problems.append(f"monorail: {t} is on a path")
        elif owner is not None and owner != pen_of.get(t):
            problems.append(f"monorail: {t} is on {owner}")
        elif t in fixtures:
            problems.append(f"monorail: {t} is on {fixtures[t]}")
    for which, door in zip(("entrance", "exit"), doors):
        front = door_front(door, station)
        if door in tiles:
            problems.append(f"monorail: the {which} {door} is on the track")
        elif front is None:
            problems.append(f"monorail: the {which} {door} is not beside one station tile")
        elif front not in park.paths:
            problems.append(f"monorail: the {which} {door} opens onto {front}, which is not a path")
    for t in station + doors:
        if t in pen_of:
            problems.append(f"monorail: the station tile {t} is in pen {pen_of[t]}")
    if problems:
        park.failures.extend(dict.fromkeys(problems))
        return
    for t in tiles + doors:
        park.anchor_of.setdefault(t, "monorail")
    for t in station + doors:
        park.flat_of[t] = "monorail-station"
    park.ride_tiles = frozenset(tiles + doors)
    park.ride_clear = frozenset(approach_tiles(layout, positions, len(route_tiles(spec["route"]))) | set(doors))


@lru_cache(maxsize=None)
def barrier_units(barrier: str) -> int:
    """A wall object's height in land units (its top over the wall's base; data/zoo/objects/<id>/object.json)."""
    with open(os.path.join(OBJECTS, barrier, "object.json")) as fh:
        return int(json.load(fh)["properties"]["height"])


def ground_of(park, grid, slopes) -> track.Ground:
    """What the track planner sees on a tile of the settled terrain: water (level over the dug bed), the highest and lowest
    corner, a path's height (a deck's height on a bridge), and a pen with its fence."""
    level_of = {t: b.level for b in park.bodies for t in b.tiles}
    deck_height = {t: d.height for d in park.decks for t in d.tiles}
    barrier_of = {t: p["barrier"] for p in park.pens for t in p["tiles"]}

    def ground(tile: Tile) -> track.GroundTile:
        x, y = tile
        if tile in level_of:
            return track.GroundTile(surface=level_of[tile], bed=grid[y][x], wet=True, path=deck_height.get(tile))
        corners = terrain.corner_heights(grid, slopes, tile).values()
        path = deck_height.get(tile, max(corners) if tile in park.paths else None)
        barrier = barrier_of.get(tile)
        return track.GroundTile(surface=max(corners), bed=min(corners), path=path, pen=barrier is not None,
                                barrier=barrier_units(barrier) if barrier else 0, level=not slopes[tile])

    return ground


def plan(park, grid, slopes, spec=MONORAIL) -> Ride:
    """The monorail's pieces on the settled terrain. Raises track.NoSolution with the first piece that cannot stand."""
    route = route_tiles(spec["route"])
    flat, _, _ = flat_layout(spec)
    x, y = route[0]
    start = _start(route, grid[y][x])
    ground = ground_of(park, grid, slopes)
    pieces = track.solve_z(flat, start, ground)
    problems = track.check(pieces, start, ground, SIZE)
    if problems:
        raise track.NoSolution("; ".join(problems[:track.MAX_REASONS]))
    return Ride(tuple(pieces), start, tuple(spec["entrance"]), tuple(spec["exit"]))


def problems(park, grid, slopes) -> List[str]:
    """What is wrong with the planned ride on this terrain: the track (track.check) and the doors' level path at station z."""
    ride = park.ride
    out = [f"monorail: {p}" for p in track.check(ride.pieces, ride.start, ground_of(park, grid, slopes), SIZE)]
    station = station_tiles(track.trace(ride.pieces, ride.start))
    for which, door in (("entrance", ride.entrance), ("exit", ride.exit)):
        front = door_front(door, station)
        for t in (door, front):
            if t is None or slopes[t] or grid[t[1]][t[0]] != ride.start.z:
                out.append(f"monorail: the {which} at {door} is not on level ground at the station's height {ride.start.z}")
                break
        if front not in park.paths:
            out.append(f"monorail: the {which} at {door} does not open onto a path")
    return out


def ride_entry(park, ride: Ride, spec=MONORAIL) -> dict:
    """The layout's `rides[]` entry (D-3784)."""
    return {
        "object": spec["object"],
        "name": spec["name"],
        "track": {"start": list(ride.start.tile), "z": ride.start.z, "direction": DIR_NAME[ride.start.direction],
                  "pieces": list(ride.pieces)},
        "entrance": list(ride.entrance),
        "exit": list(ride.exit),
        "price": spec["price"],
        "open": True,
    }


def summary(park) -> dict:
    """Facts about the planned ride for the todo file."""
    ride = park.ride
    layout = track.trace(ride.pieces, ride.start)
    tiles = footprint(layout)
    pen_of = {t: p["id"] for p in park.pens for t in p["tiles"]}
    over = sorted({pen_of[t] for t in tiles if t in pen_of})
    return {"tiles": len(set(tiles)), "pieces": len(ride.pieces), "station": station_tiles(layout), "over": over,
            "highest": max(p.base for p in layout.placements), "slopes": sum(1 for p in ride.pieces if p in track.SLOPES)}


def todo_lines(park) -> List[str]:
    """The todo file's monorail section: what the ride is built from and what is guessed."""
    if park.ride is None:
        return []
    facts = summary(park)
    station = facts["station"]
    return ["## Wild Asia Monorail (M30)", "",
            f"- One {MONORAIL['object']} loop, open all year at no charge: {len(route_tiles(MONORAIL['route']))} route tiles, "
            f"{facts['pieces']} pieces ({facts['slopes']} slope pieces), {facts['tiles']} tiles under the track, highest base "
            f"z {facts['highest']}. It passes over {', '.join(f'`{p}`' for p in facts['over'])}.",
            f"- Station: six tiles {station[0]} to {station[-1]} at z {park.ride.start.z}, by Asia Plaza on the Asia Gate path; "
            f"entrance {park.ride.entrance}, exit {park.ride.exit}, both opening west onto that path.",
            "- Route (L, REFERENCE section 6): OSM maps the line (ways 129147026 and 129147029, osm-railway.geojson). The east leg "
            "along x 62 follows it (H); the station is placed from the zoo map (M); the turns, the x 59 return leg and the "
            "connector at y 110 are a guess (L). The track planner lays straight runs and three-tile quarter turns only, so the "
            "real line's curves are squared off.",
            "- The Bronx River: the real line crosses it twice on bridges (OSM 129147027, 129147028). The replica river is three "
            "to six tiles wide through Wild Asia, with no one-tile span to bridge, so the loop keeps to the west bank.",
            "- Seasonality (D-3788): the real monorail runs May to October only; the replica's runs all year.",
            f"- Pens do not grow onto the station or its approaches ({APPROACH} route tiles each side, where the track is low); "
            "elsewhere the track runs over the pens with the 16-unit headroom, and no foliage or scatter stands under it.", "",
            "### Follow-ups (seen in the sim, D-3791; not fixed)", "",
            "- Guests never choose the monorail as a destination: `guestHeadingToRideId` stays 0 for it (traced to day 15, "
            "seed 1). The first riders get on because they walk past its entrance.",
            "- The park opens with 300 guests on its paths (D-3792, `startingGuests`, placed by the layout seed). New guests still "
            "arrive at only about 4 to 5 a day across both gates: the game's per-tick ceiling, whatever the rating. The start "
            "is the replica's crowd, not growth.", ""]
