#!/usr/bin/env python3
"""Merge and gate ZOO_SPRITE_AUDIT reports (M13 step 2, D-2303).

    python3 -I tools/zoo-art/sprite_audit.py [--widget-strict] [--allowlist FILE]
            [--out merged.json] [--viewport-out backlog.json] report.json [report.json ...]

Each report is the JSON v1 the game writes (src/openrct2/drawing/SpriteAudit.h). The merged report sums counts,
unions contexts and `drawn` ranges, and names each g1 index from src/openrct2/SpriteIds.h. `widget` misses are UI
sprites with no open replacement (M13's fix list); `viewport` misses are world art (M15's backlog); `load` misses
are ObjData images an object asked for.

--widget-strict exits 1 when a widget miss is not on the allowlist (a JSON list of g1 indices, default
docs/zoo/audit/widget-allowlist.json when it exists). Reports from RCT2 mode never miss anything.

--world-strict (M15, D-2506) exits 1 on any viewport or load miss a zoo walk reached that is not listed in
docs/zoo/audit/m15-out-of-scope.json, and on any open sprite whose sheet rect is fully transparent (a blank slot).
Load rows name no walk stage: they take the contexts of their report when every context in it is a zoo one, and
are otherwise UNATTRIBUTED (the m8 walk loads every object). --world-out writes the world rows, bucketed.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common  # noqa: E402

ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SPRITE_IDS = os.path.join(ROOT, "src", "openrct2", "SpriteIds.h")
DEFAULT_ALLOWLIST = os.path.join(ROOT, "docs", "zoo", "audit", "widget-allowlist.json")
DEFAULT_OUT_OF_SCOPE = os.path.join(ROOT, "docs", "zoo", "audit", "m15-out-of-scope.json")
DEFAULT_G1_OPEN = os.path.join(ROOT, "data", "zoo", "g1-open")
UNATTRIBUTED = "load-unattributed"
# Walk stages of the zoo game (D-2506). m8-everything-* and m8-title-toolbox walk upstream content on purpose.
ZOO_CONTEXT = re.compile(r"^(m2-|m9-|m1[0-9]-|gate-|frame-|crossing-|m8-zoo-|m8-title$)")
SUPPORTED_VERSION = 1
SYMBOL_LINE = re.compile(r"^\s*(SPR_[A-Z0-9_]+)\s*=\s*(\d+)\s*,")


def load_symbols(path=SPRITE_IDS):
    """index -> list of SPR_ names for that value (the first listed is the canonical one)."""
    names = {}
    with open(path, encoding="utf-8") as handle:
        for line in handle:
            match = SYMBOL_LINE.match(line)
            if match:
                names.setdefault(int(match.group(2)), []).append(match.group(1))
    return names


def symbol_for(index, symbols):
    """The SPR_ name of `index`, or the nearest lower base as SPR_X+n, or None."""
    if index in symbols:
        return symbols[index][0]
    below = [base for base in symbols if base < index and index - base < 64]
    if not below:
        return None
    base = max(below)
    return "%s+%d" % (symbols[base][0], index - base)


def merge_ranges(ranges):
    merged = []
    for start, end in sorted(ranges):
        if merged and start <= merged[-1][1] + 1:
            merged[-1][1] = max(merged[-1][1], end)
        else:
            merged.append([start, end])
    return merged


def is_zoo_context(name):
    return bool(ZOO_CONTEXT.match(name))


def report_load_contexts(report):
    """What a context-less load row of this report is attributed to: its walk, if the whole walk is the zoo game."""
    names = report.get("contexts", [])
    return list(names) if names and all(is_zoo_context(name) for name in names) else [UNATTRIBUTED]


def merge_reports(reports, symbols=None):
    """Sum several reports into one. Raises ValueError on an unsupported version or mixed modes."""
    modes = {report.get("mode") for report in reports}
    if len(modes) > 1:
        raise ValueError("reports mix modes: %s" % sorted(str(mode) for mode in modes))
    contexts = set()
    missing = {}
    drawn = []
    for report in reports:
        if report.get("version") != SUPPORTED_VERSION:
            raise ValueError("unsupported report version %r" % report.get("version"))
        contexts.update(report.get("contexts", []))
        drawn.extend(report.get("drawn", {}).get("g1", []))
        load_contexts = report_load_contexts(report)
        for entry in report.get("missing", []):
            key = (entry["kind"], entry["surface"], entry.get("file", ""), entry["index"])
            slot = missing.setdefault(key, {"count": 0, "contexts": set()})
            slot["count"] += entry["count"]
            slot["contexts"].update(entry.get("contexts") or (load_contexts if entry["surface"] == "load" else []))
    rows = []
    for (kind, surface, file, index), slot in sorted(missing.items()):
        row = {"kind": kind, "index": index, "surface": surface, "count": slot["count"],
               "contexts": sorted(slot["contexts"])}
        if file:
            row["file"] = file
        if kind == "g1" and symbols is not None:
            name = symbol_for(index, symbols)
            if name:
                row["symbol"] = name
        rows.append(row)
    return {"version": SUPPORTED_VERSION, "mode": modes.pop() if modes else None, "contexts": sorted(contexts),
            "missing": rows, "drawn": {"g1": merge_ranges(drawn)}}


def widget_misses(merged, allowlist=()):
    """The g1 widget misses that are not allowlisted."""
    allowed = set(allowlist)
    return [row for row in merged["missing"]
            if row["kind"] == "g1" and row["surface"] == "widget" and row["index"] not in allowed]


def validate_out_of_scope(entries):
    """Each entry names a g1 range [start, end] or an objdata file (optionally an index "range" in it), with a reason
    and the evidence for it."""
    for entry in entries:
        if not entry.get("reason") or not entry.get("evidence"):
            raise ValueError("out-of-scope entry needs a reason and evidence: %r" % (entry,))
        if ("g1" in entry) == ("objdata" in entry):
            raise ValueError("out-of-scope entry names exactly one of g1 or objdata: %r" % (entry,))
    return entries


def out_of_scope(row, entries):
    for entry in entries:
        if row["kind"] == "g1" and "g1" in entry and entry["g1"][0] <= row["index"] <= entry["g1"][1]:
            return True
        if row["kind"] == "objdata" and entry.get("objdata") == row.get("file"):
            first, last = entry.get("range", (0, float("inf")))
            if first <= row["index"] <= last:
                return True
    return False


def world_misses(merged, scope=()):
    """Viewport and load misses a zoo walk reached, less the out-of-scope list (D-2506, D-2507)."""
    return [row for row in merged["missing"]
            if row["surface"] in ("viewport", "load") and any(is_zoo_context(c) for c in row["contexts"])
            and not out_of_scope(row, scope)]


def blank_slots(g1_open_dir):
    """(kind, file, index) of every manifest slot whose sprite rect has no opaque pixel: covered on paper, blank on screen."""
    with open(os.path.join(g1_open_dir, "manifest.json"), encoding="utf-8") as handle:
        manifest = json.load(handle)
    sheets = {}

    def is_blank(name):
        record = manifest["sprites"].get(name)
        if record is None:
            return True
        if record["sheet"] not in sheets:
            sheets[record["sheet"]] = zoo_common.read_png(os.path.join(g1_open_dir, record["sheet"]))
        _, _, rows = sheets[record["sheet"]]
        x0, y0 = record["srcX"], record["srcY"]
        return not any(rows[y][x * 4 + 3] for y in range(y0, y0 + record["srcHeight"])
                       for x in range(x0, x0 + record["srcWidth"]))

    found = []
    for kind, file, ranges in [("g1", "", manifest.get("g1", []))] + [
            ("objdata", file, ranges) for file, ranges in sorted(manifest.get("objdata", {}).items())]:
        for block in ranges:
            for offset, name in enumerate(block["sprites"]):
                if name is not None and is_blank(name):
                    found.append((kind, file, block["start"] + offset))
    return found


# g1 ranges by the art that fills them (M15 step 2 baseline buckets). First match wins.
G1_BUCKETS = (
    ((1574, 1578), "ui.scrolling_text"), ((1579, 1914), "terrain.edge"), ((5593, 5593), "terrain.edge"),
    ((1915, 1971), "terrain.grass"), ((2663, 3042), "terrain.grass"), ((5579, 5579), "terrain.grass"),
    ((28959, 28964), "terrain.grass"), ((2086, 2142), "terrain.sand"), ((5580, 5580), "terrain.sand"),
    ((28983, 28988), "terrain.sand"), ((2485, 2541), "terrain.dirt"), ((5581, 5581), "terrain.dirt"),
    ((28977, 28982), "terrain.dirt"), ((1972, 2598), "terrain.other_surface"),
    ((5582, 5592), "terrain.other_surface"), ((28965, 29012), "terrain.other_surface"),
    ((28883, 28958), "terrain.edge_mask"), ((3043, 3099), "terrain.selection"), ((5048, 5057), "water"),
    ((22872, 22877), "fence.boundary"), ((22664, 22679), "upstream.station"), ((3124, 3704), "upstream.supports"),
    ((14000, 22133), "upstream.track"), ((22134, 22871), "upstream.ride_fx"), ((23215, 23999), "upstream.photo"),
    ((6409, 11228), "peeps.guest"), ((11261, 11440), "peeps.handyman"), ((11441, 11880), "peeps.mechanic"),
    ((11881, 11972), "peeps.security"), ((5000, 5600), "ui.icons"), ((24000, 29999), "upstream.other"),
)


def bucket_of(row):
    if row["kind"] == "objdata":
        return "objdata." + os.path.splitext(row.get("file", "?"))[0]
    return next((name for (lo, hi), name in G1_BUCKETS if lo <= row["index"] <= hi), "g1.other")


def bucket_counts(rows):
    counts = {}
    for row in rows:
        counts[bucket_of(row)] = counts.get(bucket_of(row), 0) + 1
    return dict(sorted(counts.items()))


def world_report(merged, rows, blanks):
    return {"version": SUPPORTED_VERSION, "mode": merged["mode"], "contexts": tidy_contexts(merged["contexts"]),
            "buckets": bucket_counts(rows), "blank": [list(b) for b in blanks],
            "missing": [dict(row, bucket=bucket_of(row), contexts=short_contexts(row["contexts"])) for row in rows]}


FRAME_CONTEXT = re.compile(r"^(frame|gate|crossing)-\d+$")
ROW_CONTEXTS_SHOWN = 8


def tidy_contexts(contexts):
    """Motion walks name a context per captured frame; one `frame-*` (`gate-*`, `crossing-*`) stands for them."""
    return sorted({FRAME_CONTEXT.sub(r"\1-*", name) for name in contexts})


def short_contexts(contexts):
    """A world row lists at most ROW_CONTEXTS_SHOWN walk stages, then how many more (load rows name every stage)."""
    tidy = tidy_contexts(contexts)
    extra = len(tidy) - ROW_CONTEXTS_SHOWN
    return tidy[:ROW_CONTEXTS_SHOWN] + (["+%d more" % extra] if extra > 0 else [])


def tidy_rows(rows):
    return [{**row, "contexts": tidy_contexts(row["contexts"])} for row in rows]


def baseline_report(merged):
    """What is committed as the baseline: the widget misses (the fix list), and counts for the surfaces left out.

    Viewport misses go to the backlog file; load misses number in the hundreds of thousands and name no draw."""
    counts = {surface: sum(1 for row in merged["missing"] if row["surface"] == surface)
              for surface in ("widget", "viewport", "load")}
    return {"version": SUPPORTED_VERSION, "mode": merged["mode"], "contexts": tidy_contexts(merged["contexts"]),
            "counts": counts, "missing": tidy_rows([row for row in merged["missing"] if row["surface"] == "widget"]),
            "drawn": merged["drawn"]}


def viewport_backlog(merged):
    """The M15 backlog: every viewport miss, in the merged report's row shape."""
    return {"version": SUPPORTED_VERSION, "mode": merged["mode"],
            "missing": tidy_rows([row for row in merged["missing"] if row["surface"] == "viewport"])}


def read_json(path):
    with open(path, encoding="utf-8") as handle:
        return json.load(handle)


def write_json(path, data):
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=1)
        handle.write("\n")


def describe(row):
    return "g1[%d] %s  x%d  in %s" % (row["index"], row.get("symbol", "?"), row["count"],
                                      ", ".join(row["contexts"]) or "-")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("reports", nargs="+")
    parser.add_argument("--widget-strict", action="store_true",
                        help="exit 1 if a widget miss is not on the allowlist")
    parser.add_argument("--allowlist", help="JSON list of g1 indices to accept as blank widgets")
    parser.add_argument("--out", help="write the baseline (widget misses, counts, drawn ranges) here")
    parser.add_argument("--viewport-out", help="write the viewport misses (the M15 backlog) here")
    parser.add_argument("--world-strict", action="store_true",
                        help="exit 1 on a zoo-reached viewport/load miss not out of scope, or a blank open sprite")
    parser.add_argument("--out-of-scope", default=DEFAULT_OUT_OF_SCOPE, help="JSON list of upstream-only ranges")
    parser.add_argument("--g1-open", default=DEFAULT_G1_OPEN, help="the open set checked for blank slots")
    parser.add_argument("--world-out", help="write the zoo-reached world misses, bucketed, here")
    args = parser.parse_args(argv)

    allowlist_path = args.allowlist or (DEFAULT_ALLOWLIST if os.path.exists(DEFAULT_ALLOWLIST) else None)
    allowlist = read_json(allowlist_path) if allowlist_path else []
    merged = merge_reports([read_json(path) for path in args.reports], load_symbols())
    if args.out:
        write_json(args.out, baseline_report(merged))
    if args.viewport_out:
        write_json(args.viewport_out, viewport_backlog(merged))

    widgets = [row for row in merged["missing"] if row["kind"] == "g1" and row["surface"] == "widget"]
    offending = widget_misses(merged, allowlist)
    viewport = [row for row in merged["missing"] if row["surface"] == "viewport"]
    print("mode %s: %d widget miss(es) (%d not allowlisted), %d viewport miss(es), %d load miss(es)" % (
        merged["mode"], len(widgets), len(offending), len(viewport),
        sum(1 for row in merged["missing"] if row["surface"] == "load")))
    for row in offending:
        print("  WIDGET " + describe(row))
    failed = bool(args.widget_strict and offending)
    if args.world_strict or args.world_out:
        scope = validate_out_of_scope(read_json(args.out_of_scope)) if os.path.exists(args.out_of_scope) else []
        world = world_misses(merged, scope)
        blanks = blank_slots(args.g1_open)
        if args.world_out:
            write_json(args.world_out, world_report(merged, world, blanks))
        print("world: %d zoo-reached miss(es), %d blank open sprite(s); buckets %s" % (
            len(world), len(blanks), json.dumps(bucket_counts(world))))
        for kind, file, index in blanks:
            print("  BLANK %s %s[%d]" % (kind, file, index))
        failed = failed or bool(args.world_strict and (world or blanks))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
