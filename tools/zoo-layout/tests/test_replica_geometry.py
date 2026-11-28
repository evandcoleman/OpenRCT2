"""S8a geometry tests (M29, D-3771/D-3772). Run: python3 -m unittest discover -s tools/zoo-layout/tests"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

from replica import osm, outlines, paths, regions  # noqa: E402

TSV = os.path.join(osm.SOURCES, "osm-exhibit-tiles.tsv")
ROUNDING = 0.1  # the TSV prints tile boxes to one decimal (some rows truncated, some rounded)


def neighbours(tile, tiles):
    x, y = tile
    return [n for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)) if n in tiles]


def is_corner(tile, tiles):
    ns = neighbours(tile, tiles)
    return len(ns) == 2 and ns[0][0] != ns[1][0] and ns[0][1] != ns[1][1]


def component_count(tiles):
    seen, count = set(), 0
    for start in sorted(tiles):
        if start in seen:
            continue
        count += 1
        stack = [start]
        while stack:
            t = stack.pop()
            if t not in seen:
                seen.add(t)
                stack.extend(neighbours(t, tiles))
    return count


def near_target(tile, reach=paths.TARGET_REACH):
    return any(max(abs(tile[0] - t[0]), abs(tile[1] - t[1])) <= reach for _, t in paths.TARGETS)


def dead_end_length(end, tiles):
    """Tiles from a dead end up to, not including, the first junction or other end."""
    length, prev, cur = 1, None, end
    while True:
        nxt = [n for n in neighbours(cur, tiles) if n != prev]
        if len(nxt) != 1 or len(neighbours(nxt[0], tiles)) > 2:
            return length
        prev, cur = cur, nxt[0]
        length += 1


class PathNetwork(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.net = paths.default_network()

    def test_no_staircase_runs(self):
        tiles = self.net.tiles
        corners = {t for t in tiles if is_corner(t, tiles)}
        stairs = [t for t in corners if all(n in corners for n in neighbours(t, tiles))]
        self.assertEqual(stairs, [])

    def test_network_is_one_component_reaching_every_target(self):
        self.assertEqual(component_count(self.net.tiles), 1)
        missing = [name for name, t in paths.TARGETS if t not in self.net.tiles]
        self.assertEqual(missing, [])

    def test_no_dead_end_shorter_than_four(self):
        tiles = self.net.tiles
        short = [e for e in sorted(t for t in tiles if len(neighbours(t, tiles)) == 1)
                 if not near_target(e) and dead_end_length(e, tiles) < 4]
        self.assertEqual(short, [])

    def test_dead_end_length_excludes_the_junction(self):
        # a 3-tile spur (0..2, 0) ending at the junction (3, 0); the junction is not part of the spur
        tiles = {(0, 0), (1, 0), (2, 0), (3, 0), (3, 1), (3, -1), (4, 0)}
        self.assertEqual(dead_end_length((0, 0), tiles), 3)

    def test_bridge_candidates_cross_the_bronx_river(self):
        river = osm.river_tiles()
        crossing = [b for b in self.net.bridges
                    if any(max(abs(w[0] - r[0]), abs(w[1] - r[1])) <= 1 for w in b.wet for r in river)]
        self.assertGreaterEqual(len(crossing), 1)
        for b in crossing:
            self.assertEqual(len(set(b.landings) & set(b.wet)), 0, "landings must be dry")
            self.assertGreater(b.deck, 0)

    def test_footway_filter_drops_streets_and_crossings(self):
        def way(**tags):
            return {"properties": tags, "geometry": {"type": "LineString", "coordinates": []}}
        keep = way(highway="footway")
        dropped = [way(highway="footway", footway="sidewalk"), way(highway="footway", footway="crossing"),
                   way(highway="steps"), way(highway="footway", access="no"), way(highway="footway", tunnel="building_passage"),
                   way(highway="footway", indoor="yes"), way(highway="service")]
        bridge = way(highway="footway", footway="sidewalk", bridge="yes")
        self.assertTrue(paths.keep_footway(keep))
        self.assertTrue(paths.keep_footway(bridge))  # the gate approach over the river is tagged as a sidewalk
        self.assertEqual([f for f in dropped if paths.keep_footway(f)], [])

    def test_dip_between_two_rims_becomes_a_bridge_candidate(self):
        run = [(x, 5) for x in range(0, 11)]
        ground = lambda t: 4 if 4 <= t[0] <= 6 else 10  # noqa: E731
        found = paths.bridge_candidates(run, wet=set(), ground=ground)
        self.assertEqual([b.gap for b in found], [((4, 5), (5, 5), (6, 5))])
        self.assertEqual(found[0].deck, 12)  # rim 10 + 2


class Outlines(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.zones = outlines.zone_regions()

    def test_every_pen_region_at_most_1024_tiles(self):
        for zone_id, regs in self.zones.items():
            for reg in regs:
                self.assertLessEqual(len(reg.tiles), regions.MAX_REGION_TILES, zone_id)
                for (x0, y0, x1, y1) in reg.rects:
                    self.assertLessEqual(x1 - x0 + 1, regions.MAX_SIDE)
                    self.assertLessEqual(y1 - y0 + 1, regions.MAX_SIDE)
                covered = {(x, y) for x0, y0, x1, y1 in reg.rects for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)}
                self.assertEqual(covered, set(reg.tiles), zone_id)

    def test_outline_area_within_15pct_of_source(self):
        for zone in outlines.ZONES:
            got = sum(len(r.tiles) for r in self.zones[zone.id])
            want = outlines.source_tiles(zone)
            self.assertLessEqual(abs(got - want) / want, 0.15, f"{zone.name}: {got} vs {want}")


class Projection(unittest.TestCase):
    def test_projection_matches_reference_points(self):
        rows = {}
        with open(TSV) as fh:
            next(fh)
            for line in fh:
                oid, _name, _kind, *box = line.rstrip("\n").split("\t")
                rows[oid] = [float(v) for v in box]
        landmarks = [("water", "way/742062933"), ("water", "way/742062942"), ("footways", "way/221286927")]
        for source, oid in landmarks:
            feature = next(f for f in osm.load_features(source) if f["id"] == oid)
            pts = [p for line in osm.lines(feature) for p in line] or \
                  [p for poly in osm.polygons(feature) for p in poly[0]]
            got = [min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)]
            for a, b in zip(got, rows[oid]):
                self.assertAlmostEqual(a, b, delta=ROUNDING, msg=oid)


if __name__ == "__main__":
    unittest.main()
