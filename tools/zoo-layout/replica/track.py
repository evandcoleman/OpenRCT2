"""M30 S3: the monorail track planner. Pure and stdlib-only; heights are in land-height units (1 unit = 8 z).

Turns a closed orthogonal tile loop into `rct2.ride.mono1` pieces (`pieces_for`), chooses the slopes that keep the track
clear of pens and paths (`solve_z`), and re-checks any piece list against the ground (`check`).

Where the piece data comes from (src/openrct2, read at S3; `monorail_pieces.json` is a transcription, and S4's gtest
`ZooLayoutRides.PythonPieceTableMatchesTrackData` compares it to the engine):
  - Sequence tiles, exit offsets and rotation: ride/TrackData.cpp. kTEDLeftQuarterTurn3Tiles :7182 {rotEnd 3, exit -32,-32},
    kTEDRightQuarterTurn3Tiles :7198 {1, -32,+32}, their sequences :795-859; the 5-tile turns kTEDLeft/RightQuarterTurn5Tiles
    :6874/:6891 with sequences :181-310; flat/slope TEDs :6705-6870 (zBegin/zEnd in z: up25 0->16, flatToUp25 and up25ToFlat
    0->8, down pieces 16->0 and 8->0); stations ride/ted/TED.Station.h :46-77 (one tile, no offset).
  - Stepping: zoo/harness/ScriptedParkBuilderRides.cpp trackRun :144-167: piece base = cursor z - zBegin, next cursor = cursor
    + rotate(exit offset) + one step in the new direction, z = base + zEnd, rotation += rotationEnd - rotationBegin. The
    fixture loop it lays is zoo/harness/RideThroughExhibit.h MonorailLoopPieces :28-50.
  - Supports: the monorail paints its own (paint/track/transport/Monorail.cpp), not the generic `metalSupports` flags in
    TrackData.cpp. Flat :433 and every slope :507/:550/:593 (down pieces call the up painters :605-627) paint where
    TrackPaintUtilShouldPaintSupports (ride/TrackPaint.cpp:172) says so: tile x and y of equal parity. A station :461-468
    paints side-by-side supports on every tile (parity only when the station object has no platforms; treated as always).
    The 3-tile turn paints a support on sequences 0 and 3 only (:849-852) and the 5-tile turn on 0 and 6 only (:639-642);
    the left turns map their sequences onto the right ones (TrackPaint.cpp:1233, :1397), which keeps both ends.
  - Limits (the plan's settled questions): TrackClearance.cpp:19-23 + TrackClearance.h:25 (pen headroom 16 z), Footpath.h:37
    (path clearance 4 units).
  - The ceiling, TrackPlaceAction.cpp:288-300 and 438-459: per sequence, clearanceZ = floor8(sequence clearanceZ + the ride's
    clearance 32) + base, and (clearanceZ - the surface element's base z) / 16 (integer) must be <= MaxHeight 8
    (ride/rtd/transport/Monorail.h `Heights`). The surface base is the tile's LOWEST corner, or the riverbed under water.
    The sequence clearanceZ is 0 for flats, stations and turns, 8 for the transition pieces and 16 for up25/down25
    (TrackData.cpp:59-172), so base <= bed + 13 - c units, c = 0, 1, 2.
"""
import json
import os
from typing import Callable, Dict, List, NamedTuple, Optional, Sequence, Tuple

Tile = Tuple[int, int]

TILE_WORLD = 32
Z_PER_UNIT = 8
DELTA = ((-1, 0), (0, 1), (1, 0), (0, -1))  # CoordsDirectionDelta: direction 2 is +x, 3 is -y
STANDING_UNITS = 4  # the tallest species (giraffe, zebra) stands 32 z
PEN_HEADROOM_UNITS = 2  # kRideHeadroom 16 z
PATH_CLEARANCE_UNITS = 4  # kPathClearance
RIDE_CLEARANCE_Z = 32  # Monorail.h Heights.ClearanceHeight (mono1 sets no override)
MAX_HEIGHT_TINY_Z = 8  # Monorail.h Heights.MaxHeight, in 16 z
Z_PER_TINY_Z = 16  # kCoordsZPerTinyZ
MIN_STATION_LEN = 3
MAX_REASONS = 6  # distinct reasons a NoSolution message lists

STATIONS = frozenset({"beginStation", "middleStation", "endStation"})
SLOPES = frozenset({"flatToUp25", "up25", "up25ToFlat", "flatToDown25", "down25", "down25ToFlat"})
_NEXT_SLOPE = {
    "flat": (("flat", "flat"), ("flatToUp25", "up"), ("flatToDown25", "down")),
    "up": (("up25", "up"), ("up25ToFlat", "flat")),
    "down": (("down25", "down"), ("down25ToFlat", "flat")),
}
_TABLE_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "monorail_pieces.json")


class Piece(NamedTuple):
    begin_z: int  # units the piece starts above its base
    end_z: int  # units the piece ends above its base
    rotation: int  # quarter turns added to the heading
    exit: Tile  # the last sequence's tile, relative to the piece's, before rotation
    sequences: Tuple[Tuple[int, int, str, int], ...]  # (dx, dy, support: none | parity | always, clearance z)


class Cursor(NamedTuple):
    tile: Tile
    direction: int
    z: int


class Placement(NamedTuple):
    index: int
    name: str
    tile: Tile
    direction: int
    base: int
    z_in: int
    z_out: int
    footprint: Tuple[Tile, ...]
    supports: Tuple[Tile, ...]
    clearance_z: Tuple[int, ...]  # per footprint tile: the sequence's clearanceZ, in z


class Layout(NamedTuple):
    placements: Tuple[Placement, ...]
    start: Cursor
    end: Cursor  # where the next piece would begin


class GroundTile(NamedTuple):
    surface: int  # the highest corner, or the water surface on a wet tile
    bed: int  # the lowest corner, or the riverbed on a wet tile: what the engine measures the ceiling from (S4: supply it)
    wet: bool = False
    path: Optional[int] = None  # the path's height, when a guest path crosses the tile
    pen: bool = False
    barrier: int = 0  # the barrier's top above `surface`, on a pen tile
    level: bool = True  # all four corners at one height


Ground = Callable[[Tile], GroundTile]


class NoSolution(ValueError):
    """No height plan keeps the track clear; the message names the first piece that cannot be placed."""


def _units(value: int, per_unit: int, what: str) -> int:
    if value % per_unit:
        raise ValueError(f"{what} {value} is not a multiple of {per_unit}")
    return value // per_unit


def load_table(path: str = _TABLE_PATH) -> Dict[str, Piece]:
    with open(path) as handle:
        document = json.load(handle)
    table = {}
    for name, raw in document["pieces"].items():
        sequences = tuple(
            (_units(s["x"], TILE_WORLD, name), _units(s["y"], TILE_WORLD, name), s["support"], s["clearanceZ"])
            for s in raw["sequences"])
        table[name] = Piece(
            begin_z=_units(raw["zBegin"], Z_PER_UNIT, name), end_z=_units(raw["zEnd"], Z_PER_UNIT, name),
            rotation=(raw["rotationEnd"] - raw["rotationBegin"]) & 3,
            exit=(_units(raw["x"], TILE_WORLD, name), _units(raw["y"], TILE_WORLD, name)), sequences=sequences)
    return table


PIECES = load_table()


def rotate(offset: Tile, direction: int) -> Tile:
    x, y = offset
    return ((x, y), (y, -x), (-x, -y), (-y, x))[direction & 3]


def _add(a: Tile, b: Tile) -> Tile:
    return (a[0] + b[0], a[1] + b[1])


def has_support(tile: Tile) -> bool:
    """TrackPaintUtilShouldPaintSupports: x and y of equal parity."""
    return (tile[0] & 1) == (tile[1] & 1)


def _lay(index: int, name: str, cursor: Cursor, table: Dict[str, Piece]) -> Tuple[Placement, Cursor]:
    if name not in table:
        raise ValueError(f"pieces[{index}]: unknown piece {name!r}, expected one of {sorted(table)}")
    piece = table[name]
    base = cursor.z - piece.begin_z
    footprint = tuple(_add(cursor.tile, rotate((dx, dy), cursor.direction)) for dx, dy, _, _ in piece.sequences)
    supports = tuple(
        tile for tile, (_, _, kind, _) in zip(footprint, piece.sequences)
        if kind == "always" or (kind == "parity" and has_support(tile)))
    z_out = base + piece.end_z
    exit_tile = _add(cursor.tile, rotate(piece.exit, cursor.direction))
    heading = (cursor.direction + piece.rotation) & 3
    following = Cursor(_add(exit_tile, DELTA[heading]), heading, z_out)
    return Placement(index, name, cursor.tile, cursor.direction, base, cursor.z, z_out, footprint, supports,
                     tuple(sequence[3] for sequence in piece.sequences)), following


def trace(pieces: Sequence[str], start: Cursor, table: Optional[Dict[str, Piece]] = None) -> Layout:
    """Lay `pieces` the way ScriptedParkBuilder::trackRun does, from `start` (the first piece's tile, heading and z)."""
    table = PIECES if table is None else table
    placements, cursor = [], start
    for index, name in enumerate(pieces):
        placement, cursor = _lay(index, name, cursor, table)
        placements.append(placement)
    return Layout(tuple(placements), start, cursor)


def _step(a: Tile, b: Tile) -> int:
    delta = (b[0] - a[0], b[1] - a[1])
    if delta not in DELTA:
        raise ValueError(f"route tiles {a} and {b} are not side by side")
    return DELTA.index(delta)


def pieces_for(route: Sequence[Tile], station_len: int = 6) -> List[str]:
    """Flat monorail pieces for a closed orthogonal tile loop. `route[0]` starts the station, which heads toward `route[1]`
    and is straight for `station_len` tiles; every other corner becomes a 3-tile quarter turn over its entry tile, the
    corner and the tile after it (plus the inside tile of the 2x2), so corners are at least 3 tiles apart."""
    n = len(route)
    if station_len < MIN_STATION_LEN:
        raise ValueError(f"a station needs at least {MIN_STATION_LEN} tiles")
    if n < station_len + 3 or len(set(route)) != n:
        raise ValueError("the route must be a loop of distinct tiles longer than its station")
    dirs = [_step(route[i], route[(i + 1) % n]) for i in range(n)]
    if dirs[-1] != dirs[0] or any(dirs[i] != dirs[0] for i in range(station_len)):
        raise ValueError("the station tiles, and the tile before the station, must be straight")
    pieces = ["beginStation"] + ["middleStation"] * (station_len - 2) + ["endStation"]
    k = station_len
    while k < n:
        if dirs[k] != dirs[k - 1]:
            raise ValueError(f"route[{k}] {route[k]} is a corner too close to the previous one (need 3 tiles between)")
        if k + 1 < n and dirs[k + 1] != dirs[k]:
            if k + 2 >= n or dirs[k + 2] != dirs[k + 1]:
                raise ValueError(f"the corner at route[{k + 1}] {route[k + 1]} is too close to the next corner or the station")
            turn = (dirs[k + 1] - dirs[k]) & 3
            if turn == 2:
                raise ValueError(f"route[{k + 1}] {route[k + 1]} reverses direction")
            pieces.append("rightQuarterTurn3Tiles" if turn == 1 else "leftQuarterTurn3Tiles")
            k += 3
        else:
            pieces.append("flat")
            k += 1
    return pieces


def _kind(name: str) -> str:
    return "station" if name in STATIONS else "slope" if name in SLOPES else "curve" if name != "flat" else "flat"


def max_base_over_bed(clearance_z: int) -> int:
    """The highest base, in units over the bed, the engine accepts for a sequence with this clearanceZ (in z)."""
    most_z = MAX_HEIGHT_TINY_Z * Z_PER_TINY_Z + Z_PER_TINY_Z - 1  # ride_height / 16 <= 8, integer division
    return (most_z - RIDE_CLEARANCE_Z - clearance_z) // Z_PER_UNIT


def _lower_bound(tile: GroundTile) -> Tuple[int, str]:
    bound, why = tile.surface, "ground"
    if tile.path is not None and tile.path + PATH_CLEARANCE_UNITS > bound:
        bound, why = tile.path + PATH_CLEARANCE_UNITS, "path clearance"
    if tile.pen:
        headroom = tile.surface + max(tile.barrier, STANDING_UNITS) + PEN_HEADROOM_UNITS
        if headroom > bound:
            bound, why = headroom, "pen headroom"
    return bound, why


def placement_problems(placement: Placement, ground: Ground) -> List[str]:
    """Why `placement` can't stand on `ground`: water, paths, headroom, ceiling, supports."""
    kind, problems = _kind(placement.name), []
    for tile, clearance_z in zip(placement.footprint, placement.clearance_z):
        g = ground(tile)
        if kind != "flat" and (g.wet or g.path is not None):
            problems.append(f"{kind} over {'wet ground' if g.wet else 'a path'} at {tile}")
        if kind == "station" and not g.level:
            problems.append(f"station on ground that is not level at {tile}")
        low, why = _lower_bound(g)
        high = g.bed + max_base_over_bed(clearance_z)
        if placement.base < low:
            problems.append(f"base {placement.base} under the {why} minimum {low} at {tile}")
        if placement.base > high:
            problems.append(f"base {placement.base} over the ceiling {high} at {tile}")
    if kind == "flat":
        for tile in placement.supports:
            g = ground(tile)
            if g.wet or g.path is not None:
                problems.append(f"support on {'wet ground' if g.wet else 'a path'} at {tile}")
    return problems


def check(pieces: Sequence[str], start: Cursor, ground: Ground, size: Optional[int] = None,
          table: Optional[Dict[str, Piece]] = None) -> List[str]:
    """Every problem with `pieces` laid from `start` over `ground`, each naming `pieces[i]`; empty when it stands."""
    layout = trace(pieces, start, table)
    problems = []
    if layout.end != start:
        problems.append(f"the loop does not close: it ends at {layout.end}, expected {start}")
    owner: Dict[Tile, Placement] = {}
    for placement in layout.placements:
        where = f"pieces[{placement.index}] {placement.name} at {placement.tile}"
        for tile in placement.footprint:
            if size is not None and not (0 <= tile[0] < size and 0 <= tile[1] < size):
                problems.append(f"{where}: {tile} is outside the map")
            if tile in owner:
                problems.append(f"{where}: {tile} overlaps pieces[{owner[tile].index}] {owner[tile].name}")
            owner.setdefault(tile, placement)
        problems.extend(f"{where}: {p}" for p in placement_problems(placement, ground))
    return problems


def _options(name: str, grade: str):
    return _NEXT_SLOPE[grade] if name == "flat" else ((name, "flat"),) if grade == "flat" else ()


def solve_z(pieces: Sequence[str], start: Cursor, ground: Ground, table: Optional[Dict[str, Piece]] = None) -> List[str]:
    """Replace flat pieces with slope runs so every piece stands clear of `ground` and the loop returns to `start.z`.
    Fewest slope pieces wins, then the lowest track (climb late, descend early). Raises NoSolution, never clamps."""
    table = PIECES if table is None else table
    if SLOPES & set(pieces):
        raise ValueError("solve_z plans flat pieces; it chooses the slopes")
    route = trace(pieces, start, table).placements
    # layers[i]: (z, grade) -> (cost, previous key, piece name) for the track laid before pieces[i]
    layers = [{(start.z, "flat"): ((0, 0), None, None)}]
    for placement in route:
        layer, reasons = {}, []
        for key in sorted(layers[-1]):
            z, grade = key
            cost = layers[-1][key][0]
            for name, to_grade in _options(placement.name, grade):
                laid, _ = _lay(placement.index, name, Cursor(placement.tile, placement.direction, z), table)
                problems = placement_problems(laid, ground)
                if problems:
                    reasons.extend(f"{name} from z {z}: {p}" for p in problems)
                    continue
                total = (cost[0] + (name != placement.name), cost[1] + laid.base)
                new_key = (laid.z_out, to_grade)
                if new_key not in layer or total < layer[new_key][0]:
                    layer[new_key] = (total, key, name)
        if not layer:
            detail = "; ".join(list(dict.fromkeys(reasons))[:MAX_REASONS]) or "no slope fits here"
            raise NoSolution(f"pieces[{placement.index}] {placement.name} at {placement.tile} cannot be placed: {detail}")
        layers.append(layer)
    final = (start.z, "flat")
    if final not in layers[-1]:
        raise NoSolution(f"the track cannot return to z {start.z} on the flat after pieces[{len(route) - 1}]")
    names, key = [], final
    for layer in reversed(layers[1:]):
        _, key_before, name = layer[key]
        names.append(name)
        key = key_before
    return names[::-1]
