#!/usr/bin/env python3
"""One-off fetch of Bronx Zoo OSM sources (M29 D-3770/D-3781).

Writes docs/zoo/replica/sources/osm-{footways,water,landuse,exhibits,railway}.geojson.
Data (c) OpenStreetMap contributors, ODbL 1.0 (https://www.openstreetmap.org/copyright).
Sequential Overpass queries, >=10 s apart, no retries: on HTTP 429 or a
timeout the script stops with a nonzero exit. The generator then runs offline.

    python3 -I tools/zoo-layout/fetch_osm.py [query ...]   # default: every query; e.g. `railway` (M30, D-3786)
"""
import datetime
import hashlib
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ENDPOINT = "https://overpass-api.de/api/interpreter"
USER_AGENT = "zoo-layout/1.0 (bots@blackpaw.studio)"
BBOX = "40.8422,-73.8830,40.8566,-73.8640"  # S,W,N,E
ZOO_WAY = 38839347  # tourism=zoo outline
QUERY_GAP_S = 10
TIMEOUT_S = 90
OUT_DIR = Path(__file__).resolve().parents[2] / "docs/zoo/replica/sources"

HEADER = f'[out:json][timeout:60][bbox:{BBOX}];'
QUERIES = {
    "footways": 'way[highway~"^(footway|path|pedestrian|steps)$"];',
    "water": '(nwr[natural=water];way[waterway~"^(river|stream)$"];nwr[water];);',
    "landuse": (
        '(nwr[natural~"^(wood|scrub|grassland)$"];'
        'nwr[landuse~"^(forest|grass|meadow)$"];'
        'nwr[leisure~"^(garden|park)$"];nwr[place=square];nwr["area:highway"];);'
    ),
    "exhibits": (
        f"way({ZOO_WAY});map_to_area->.zoo;"
        '(nwr[zoo=enclosure];way[barrier~"^(fence|wall)$"](area.zoo););'
    ),
    # M30 (D-3786): the Wild Asia Monorail, if OSM maps it
    "railway": 'way[railway~"^(monorail|light_rail|narrow_gauge|miniature)$"];',
}


def build_query(body: str) -> str:
    return f"{HEADER}{body}out geom;"


def coords(geometry):
    return [[p["lon"], p["lat"]] for p in geometry]


def stitch(segments):
    """Join open/closed point lists into closed rings by matching endpoints."""
    pending = [list(s) for s in segments if len(s) > 1]
    rings = []
    while pending:
        ring = pending.pop()
        while ring[0] != ring[-1]:
            for i, seg in enumerate(pending):
                if seg[0] == ring[-1]:
                    ring += seg[1:]
                elif seg[-1] == ring[-1]:
                    ring += seg[::-1][1:]
                elif seg[-1] == ring[0]:
                    ring = seg[:-1] + ring
                elif seg[0] == ring[0]:
                    ring = seg[::-1][:-1] + ring
                else:
                    continue
                pending.pop(i)
                break
            else:
                break
        if ring[0] == ring[-1] and len(ring) >= 4:
            rings.append(ring)
    return rings


def way_geometry(el):
    pts = coords(el["geometry"])
    tags = el.get("tags", {})
    closed = len(pts) >= 4 and pts[0] == pts[-1]
    linear = ("highway" in tags and tags.get("area") != "yes") or "barrier" in tags or "waterway" in tags
    if closed and not linear:
        return {"type": "Polygon", "coordinates": [pts]}
    return {"type": "LineString", "coordinates": pts}


def relation_geometry(el):
    members = [m for m in el.get("members", []) if m.get("type") == "way" and "geometry" in m]
    outers = stitch(coords(m["geometry"]) for m in members if m.get("role") != "inner")
    inners = stitch(coords(m["geometry"]) for m in members if m.get("role") == "inner")
    if not outers:
        return None
    polys = [[o] for o in outers]
    for inner in inners:  # assign hole to the first outer containing its first vertex
        for poly in polys:
            if point_in_ring(inner[0], poly[0]):
                poly.append(inner)
                break
    return {"type": "MultiPolygon", "coordinates": polys}


def point_in_ring(pt, ring):
    x, y = pt
    inside = False
    for (x1, y1), (x2, y2) in zip(ring, ring[1:]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            inside = not inside
    return inside


def to_feature(el):
    kind = el["type"]
    if kind == "node":
        geom = {"type": "Point", "coordinates": [el["lon"], el["lat"]]}
    elif kind == "way" and "geometry" in el:
        geom = way_geometry(el)
    elif kind == "relation":
        geom = relation_geometry(el)
    else:
        geom = None
    if geom is None:
        return None
    return {
        "type": "Feature",
        "id": f"{kind}/{el['id']}",
        "properties": dict(sorted(el.get("tags", {}).items())),
        "geometry": geom,
    }


def to_geojson(elements, query, fetched):
    feats = [f for f in map(to_feature, elements) if f]
    feats.sort(key=lambda f: (f["id"].split("/")[0], int(f["id"].split("/")[1])))
    return {
        "type": "FeatureCollection",
        "fetched": fetched,
        "query_sha256": hashlib.sha256(query.encode()).hexdigest(),
        "license": "ODbL 1.0, (c) OpenStreetMap contributors, https://www.openstreetmap.org/copyright",
        "features": feats,
    }


def fetch(query):
    req = urllib.request.Request(
        ENDPOINT,
        data=urllib.parse.urlencode({"data": query}).encode(),
        headers={"User-Agent": USER_AGENT},
    )
    with urllib.request.urlopen(req, timeout=TIMEOUT_S) as resp:
        body = resp.read()
    try:
        return json.loads(body)["elements"]
    except (ValueError, KeyError, TypeError) as err:
        raise ValueError(f"Overpass sent a 200 that is not Overpass JSON ({err}); starts: {body[:120]!r}") from err


def selected(names):
    """The queries named on the command line, in table order; all of them when none is named."""
    unknown = sorted(set(names) - set(QUERIES))
    if unknown:
        sys.exit(f"unknown query {', '.join(unknown)}; expected one of {', '.join(QUERIES)}")
    return [(name, body) for name, body in QUERIES.items() if not names or name in names]


def main():
    fetched = datetime.date.today().isoformat()
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for i, (name, body) in enumerate(selected(sys.argv[1:])):
        if i:
            time.sleep(QUERY_GAP_S)
        query = build_query(body)
        try:
            elements = fetch(query)
        except (urllib.error.URLError, TimeoutError, ValueError) as err:  # incl. HTTP 429 and non-JSON 200; no retry
            sys.exit(f"{name}: stopping, no retry: {err}")
        gj = to_geojson(elements, query, fetched)
        path = OUT_DIR / f"osm-{name}.geojson"
        path.write_text(json.dumps(gj, sort_keys=True, indent=1) + "\n")
        print(f"{name}: {len(gj['features'])} features -> {path}")


if __name__ == "__main__":
    main()
