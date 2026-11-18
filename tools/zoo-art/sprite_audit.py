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
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SPRITE_IDS = os.path.join(ROOT, "src", "openrct2", "SpriteIds.h")
DEFAULT_ALLOWLIST = os.path.join(ROOT, "docs", "zoo", "audit", "widget-allowlist.json")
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
        for entry in report.get("missing", []):
            key = (entry["kind"], entry["surface"], entry.get("file", ""), entry["index"])
            slot = missing.setdefault(key, {"count": 0, "contexts": set()})
            slot["count"] += entry["count"]
            slot["contexts"].update(entry.get("contexts", []))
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


FRAME_CONTEXT = re.compile(r"^frame-\d+$")


def tidy_contexts(contexts):
    """Motion walks name a context per captured frame; one `frame-*` stands for all of them."""
    return sorted({"frame-*" if FRAME_CONTEXT.match(name) else name for name in contexts})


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
    if args.widget_strict and offending:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
