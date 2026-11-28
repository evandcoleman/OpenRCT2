"""Splitting a tile set into regions of at most 1024 tiles and covering each with rects (M29 D-3772).

A region is what one pen can enclose. A rect is (x0, y0, x1, y1) inclusive and at most 32 tiles per side.
"""
MAX_REGION_TILES = 1024
MAX_SIDE = 32


def bounds(tiles):
    xs = [t[0] for t in tiles]
    ys = [t[1] for t in tiles]
    return (min(xs), min(ys), max(xs), max(ys))


def _cut_scores(tiles, axis, candidates):
    """(imbalance, cut) for each cut coordinate that leaves both sides non-empty. A cut c puts coord < c on the low side."""
    coords = sorted(t[axis] for t in tiles)
    half = len(coords) / 2
    scored = []
    for c in sorted(set(candidates) | {coords[len(coords) // 2]}):
        low = sum(1 for v in coords if v < c)
        if 0 < low < len(coords):
            scored.append((abs(low - half), axis, c))
    return scored


def split(tiles, barrier_cuts=((), ()), limit=MAX_REGION_TILES):
    """Split into parts of at most `limit` tiles. Each cut is the barrier coordinate (x cuts, y cuts) that leaves the
    most equal halves, or the median when no barrier lies inside the set. Deterministic."""
    tiles = frozenset(tiles)
    if len(tiles) <= limit:
        return [tiles]
    x0, y0, x1, y1 = bounds(tiles)
    inside = lambda cs, lo, hi: [c for c in cs if lo < c <= hi]  # noqa: E731
    scored = _cut_scores(tiles, 0, inside(barrier_cuts[0], x0, x1)) + _cut_scores(tiles, 1, inside(barrier_cuts[1], y0, y1))
    _, axis, cut = min(scored)
    low = frozenset(t for t in tiles if t[axis] < cut)
    return split(low, barrier_cuts, limit) + split(tiles - low, barrier_cuts, limit)


def _largest_rect(tiles, bbox, max_side):
    x0, y0, x1, y1 = bbox
    heights = {x: 0 for x in range(x0, x1 + 1)}
    best = (0, None)
    for y in range(y0, y1 + 1):
        for x in heights:
            heights[x] = min(heights[x] + 1, max_side) if (x, y) in tiles else 0
        for xs in range(x0, x1 + 1):
            h = max_side + 1
            for xe in range(xs, min(xs + max_side, x1 + 1)):
                h = min(h, heights[xe])
                if h == 0:
                    break
                area = h * (xe - xs + 1)
                if area > best[0]:
                    best = (area, (xs, y - h + 1, xe, y))
    return best[1]


def cover_rects(tiles, max_side=MAX_SIDE):
    """Exact cover of `tiles` by disjoint rects, greedily taking the largest remaining rect each time."""
    left = set(tiles)
    rects = []
    while left:
        rect = _largest_rect(left, bounds(left), max_side)
        rects.append(rect)
        left -= {(x, y) for x in range(rect[0], rect[2] + 1) for y in range(rect[1], rect[3] + 1)}
    return tuple(rects)
