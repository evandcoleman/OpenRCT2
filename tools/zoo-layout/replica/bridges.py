"""Straight bridge decks over the replica's water (M29 D-3776).

The engine's deck is one straight run at an absolute height, with a landing path past each end. Its checks decide the
geometry used here, for a body at level L (all heights land units):
  - the deck is at L+4: water must be a step under it (<= deck-2) and every deck tile's highest corner too;
  - the shore rings cap ring k of land at L+2(k-1), so the only ground that can stand at L+4 is ring 3; the landing is a
    flat path tile on ring 3, and the deck tiles before it (rings 1 and 2 beside the water) sit at L, so their raised
    corners (L+2) clear the deck. A deck is therefore the wet tiles plus two bank tiles each side (more where a slanting river keeps water within two
    tiles of the landing);
  - nothing else may share a deck tile (a deck needs 4 units over a path on its tile, and pens, houses, footprints and
    shops are refused), so the old route over the gap is removed from the network.
OSM wet gaps on the footways can bend. `plan_crossing` replaces each with the straight run, across the nearest wet interval,
that keeps those rules; the landings are then joined to the network on their own bank.
"""
from dataclasses import dataclass

from . import water
from .terrain import is_interior

BANK = 2  # land tiles under the deck on each side of the water
LANDING_RING = 3
HEADROOM = 4  # deck height above the water level
MAX_EXTRA_BANK = 3
SEARCH = 6  # lines this far either side of the OSM crossing are tried


@dataclass(frozen=True)
class Deck:
    name: str
    start: tuple  # first deck tile (the layout path's `from`)
    end: tuple  # last deck tile (`to`)
    height: int
    landings: tuple  # the path tile before `start`, the path tile after `end`
    wet: tuple  # the wet tiles under the deck
    level: int
    is_hand: bool = False

    @property
    def tiles(self):
        return line(self.start, self.end)


def line(a, b):
    if a[1] == b[1]:
        step = 1 if b[0] >= a[0] else -1
        return [(x, a[1]) for x in range(a[0], b[0] + step, step)]
    step = 1 if b[1] >= a[1] else -1
    return [(a[0], y) for y in range(a[1], b[1] + step, step)]


def _at(axis, c, i):
    return (i, c) if axis == "x" else (c, i)


def _along(axis, t):
    return t[0] if axis == "x" else t[1]


def _interval(axis, c, hint, wet):
    """The wet run on the line (axis, c) nearest the position `hint`: (first, last) along the axis, or None."""
    along = sorted(_along(axis, t) for t in wet if (t[1] if axis == "x" else t[0]) == c)
    runs, cur = [], []
    for i in along:
        if cur and i != cur[-1] + 1:
            runs.append(cur)
            cur = []
        cur.append(i)
    if cur:
        runs.append(cur)
    if not runs:
        return None
    best = min(runs, key=lambda r: (0 if r[0] <= hint <= r[-1] else min(abs(hint - r[0]), abs(hint - r[-1])), r[0]))
    return best[0], best[-1]


def plan_crossing(name, body, hint, wet_all, blocked, near_wet, is_hand=False):
    """The straight deck over `body` closest to the tile `hint`, or None. `blocked`: tiles no deck or landing may use;
    `near_wet`: tiles within Chebyshev 2 of any water (a landing must be on ring 3 or beyond)."""
    best = None
    for axis in ("x", "y"):
        hint_c = hint[1] if axis == "x" else hint[0]
        hint_i = hint[0] if axis == "x" else hint[1]
        for c in range(hint_c - SEARCH, hint_c + SEARCH + 1):
            span = _interval(axis, c, hint_i, body.tiles)
            if span is None or min(abs(hint_i - span[0]), abs(hint_i - span[1])) > SEARCH:
                continue
            first, last = span[0] - BANK, span[1] + BANK
            # A river that runs at a slant has water within two tiles of the landing on the rows beside it: the deck then
            # takes more bank (still at the level L) until the landing stands on ring 3.
            for _ in range(MAX_EXTRA_BANK):
                if _at(axis, c, first - 1) in near_wet:
                    first -= 1
                if _at(axis, c, last + 1) in near_wet:
                    last += 1
            deck = [_at(axis, c, i) for i in range(first, last + 1)]
            landings = (_at(axis, c, first - 1), _at(axis, c, last + 1))
            wet_under = tuple(_at(axis, c, i) for i in range(span[0], span[1] + 1))
            others = [t for t in deck if t in wet_all and t not in wet_under]
            if others or any(t in blocked or not is_interior(t) for t in deck):
                continue
            if any(t in blocked or t in near_wet or not is_interior(t) for t in landings):
                continue
            score = (len(wet_under), abs(c - hint_c), axis)
            if best is None or score < best[0]:
                best = (score, axis, c, first, last, landings, wet_under)
    if best is None:
        return None
    _, axis, c, first, last, landings, wet_under = best
    return Deck(name, _at(axis, c, first), _at(axis, c, last), body.level + HEADROOM, landings, wet_under, body.level, is_hand)


def near_water(wet, radius=2):
    """Tiles within Chebyshev `radius` of `wet` (the ring-1..radius land), the wet tiles included."""
    return {(t[0] + dx, t[1] + dy) for t in wet for dy in range(-radius, radius + 1) for dx in range(-radius, radius + 1)}


def body_of(bs, tile):
    return next((b for b in bs if tile in b.tiles), None)
