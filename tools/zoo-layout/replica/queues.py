"""Queue lines for the exhibit houses (D-3794).

An RCT2 ride without a queue holds one waiting guest; a guest turned away sets queueFull and hides the ride. The original
parks give every ride a queue line, so every replica house opens onto one: a straight-ish run of queue path that starts on
the tile in front of the entrance door and ends beside the walking network. Guests walk past a queue, not through it, so a
queue is a dead end: it touches walking path only at its join (and beside the exit, whose front stands next to the entrance's).
"""
from .tables import N4

MIN_LEN, MAX_LEN = 3, 8  # tiles of queue; 4 to 8 where space allows, never fewer than 3
SHORT_PENALTY = 4.0  # a 3-tile queue only when nothing longer fits
TURN = 2.5


def _step(t, d):
    return (t[0] + d[0], t[1] + d[1])


MAX_TURNS = 2  # a queue that needs a connector (below) stays nearly straight, which also keeps the search small


def plan(start, is_free, walking, foreign, touch_ok, connect=None):
    """The cheapest queue from `start` (the tile in front of the entrance): a list of tiles, first at `start`, or None.

    is_free(t): ground a queue tile may take. walking: the network the queue joins. foreign: every path tile (network or
    planned) a queue must not brush against; touch_ok: the tiles of it that the first queue tiles may touch (the exit front
    and the tile past it). The end tile touches exactly one walking tile, the join; every other tile touches none of them.
    With `connect(queue)` (a plain path from the end of a full-length queue to the network, or None) a queue that finds no
    join within MAX_LEN tiles ends in that path instead. Returns (queue, connector tiles) or None.
    """
    best = []
    far = []  # full-length queues that touch nothing: candidates for a connector

    def brushes(t, previous):
        return [m for m in (_step(t, d) for d in N4) if m in foreign and m != previous and m not in touch_ok]

    def walk(route, direction, cost, turns=0):
        t, n = route[-1], len(route)
        touching = brushes(t, route[-2] if n > 1 else None)
        if n >= MIN_LEN and len(touching) == 1 and touching[0] in walking:
            best.append((cost + (SHORT_PENALTY if n <= MIN_LEN else 0.0), route))
            return  # a queue ends at its first join
        if touching:
            return
        if n >= MAX_LEN:
            far.append((cost, route))
            return
        for nd, step in enumerate(N4):
            m = _step(t, step)
            turned = direction not in (-1, nd)
            if m not in route and is_free(m) and turns + turned <= MAX_TURNS:
                walk(route + (m,), nd, cost + 1.0 + (TURN if turned else 0.0), turns + turned)

    walk((start,), -1, 0.0)
    if best:
        return list(min(best)[1]), []
    if connect is not None:
        for cost, route in sorted(far):
            connector = connect(route)
            if connector is not None:
                return list(route), connector
    return None
