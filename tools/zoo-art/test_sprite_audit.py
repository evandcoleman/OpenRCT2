"""python3 -I -m unittest discover -s tools/zoo-art -p 'test_sprite_audit.py'"""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import sprite_audit  # noqa: E402


def report(missing, mode="open", contexts=("a",), drawn=((1, 3),)):
    return {"version": 1, "mode": mode, "contexts": list(contexts), "missing": missing, "drawn": {"g1": [list(r) for r in drawn]}}


def miss(index, surface="widget", count=1, contexts=("a",), kind="g1", file=None):
    row = {"kind": kind, "index": index, "surface": surface, "count": count, "contexts": list(contexts)}
    if file:
        row["file"] = file
    return row


class SymbolTests(unittest.TestCase):
    def test_names_an_index_from_sprite_ids(self):
        symbols = sprite_audit.load_symbols()
        self.assertEqual(sprite_audit.symbol_for(23207, symbols), "SPR_MENU_NEW_GAME")

    def test_names_a_nearby_index_as_an_offset_from_the_base(self):
        self.assertEqual(sprite_audit.symbol_for(105, {100: ["SPR_X"]}), "SPR_X+5")

    def test_unknown_far_index_has_no_name(self):
        self.assertIsNone(sprite_audit.symbol_for(5000, {100: ["SPR_X"]}))


class MergeTests(unittest.TestCase):
    def test_sums_counts_and_unions_contexts_and_ranges(self):
        merged = sprite_audit.merge_reports([
            report([miss(7, count=2, contexts=("a",))], contexts=("a",), drawn=((1, 3),)),
            report([miss(7, count=3, contexts=("b",))], contexts=("b",), drawn=((4, 6), (9, 9))),
        ])
        self.assertEqual(merged["missing"], [miss(7, count=5, contexts=("a", "b"))])
        self.assertEqual(merged["contexts"], ["a", "b"])
        self.assertEqual(merged["drawn"]["g1"], [[1, 6], [9, 9]])

    def test_surfaces_stay_separate(self):
        merged = sprite_audit.merge_reports([report([miss(7, "widget"), miss(7, "viewport")])])
        self.assertEqual([row["surface"] for row in merged["missing"]], ["viewport", "widget"])

    def test_rejects_other_versions_and_mixed_modes(self):
        with self.assertRaises(ValueError):
            sprite_audit.merge_reports([dict(report([]), version=2)])
        with self.assertRaises(ValueError):
            sprite_audit.merge_reports([report([], mode="open"), report([], mode="rct2")])


class GateTests(unittest.TestCase):
    def merged(self):
        return sprite_audit.merge_reports([report([miss(7), miss(8), miss(9, "viewport"), miss(1, "load", kind="objdata", file="F.DAT")])])

    def test_widget_misses_exclude_viewport_load_and_allowlisted(self):
        self.assertEqual([r["index"] for r in sprite_audit.widget_misses(self.merged(), [8])], [7])

    def test_viewport_backlog_holds_only_viewport_misses(self):
        self.assertEqual([r["index"] for r in sprite_audit.viewport_backlog(self.merged())["missing"]], [9])

    def test_baseline_keeps_widget_misses_only_with_counts_for_the_rest(self):
        baseline = sprite_audit.baseline_report(self.merged())
        self.assertEqual([r["index"] for r in baseline["missing"]], [7, 8])
        self.assertEqual(baseline["counts"], {"widget": 2, "viewport": 1, "load": 1})

    def test_frame_contexts_collapse_to_one(self):
        merged = sprite_audit.merge_reports([report([miss(7, contexts=("frame-001", "frame-002", "m8-title"))],
                                                    contexts=("frame-001", "frame-002", "m8-title"))])
        tidy = sprite_audit.baseline_report(merged)
        self.assertEqual(tidy["missing"][0]["contexts"], ["frame-*", "m8-title"])
        self.assertEqual(tidy["contexts"], ["frame-*", "m8-title"])

    def run_main(self, missing, extra=()):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "r.json")
            with open(path, "w") as handle:
                json.dump(report(missing), handle)
            return sprite_audit.main(["--widget-strict", *extra, path])

    def test_strict_exit_code_is_1_on_a_widget_miss_and_0_when_clean(self):
        self.assertEqual(self.run_main([miss(7)]), 1)
        self.assertEqual(self.run_main([miss(9, "viewport")]), 0)

    def test_allowlist_clears_the_exit_code(self):
        with tempfile.TemporaryDirectory() as tmp:
            allow = os.path.join(tmp, "allow.json")
            with open(allow, "w") as handle:
                json.dump([7], handle)
            self.assertEqual(self.run_main([miss(7)], ("--allowlist", allow)), 0)


ZOO = ("m11-pen", "gate-01")
UPSTREAM = ("m8-everything-main", "m8-title-toolbox")


def write_manifest(tmp, sprites, g1, objdata=None, sheet_rows=None):
    """A g1-open manifest whose one sheet is 4x2 RGBA: row 0 opaque, row 1 transparent."""
    import zoo_common
    os.makedirs(os.path.join(tmp, "sheets"), exist_ok=True)
    rows = sheet_rows or [bytes([9, 9, 9, 255] * 4), bytes([0, 0, 0, 0] * 4)]
    zoo_common.write_png(os.path.join(tmp, "sheets", "s.png"), 4, len(rows), rows)
    records = {name: {"sheet": "sheets/s.png", "srcX": 0, "srcY": y, "srcWidth": 4, "srcHeight": 1, "x": 0, "y": 0}
               for name, y in sprites.items()}
    with open(os.path.join(tmp, "manifest.json"), "w") as handle:
        json.dump({"version": 1, "sprites": records, "g1": g1, "objdata": objdata or {}}, handle)


class WorldTests(unittest.TestCase):
    """--world-strict (M15, D-2506): every viewport or load miss a zoo walk reaches."""

    def test_load_rows_without_contexts_take_the_contexts_of_an_all_zoo_report(self):
        merged = sprite_audit.merge_reports([report([miss(2086, "load", contexts=())], contexts=ZOO)])
        self.assertEqual(merged["missing"][0]["contexts"], sorted(ZOO))

    def test_load_rows_of_a_report_with_upstream_walks_stay_unattributed(self):
        merged = sprite_audit.merge_reports([report([miss(2086, "load", contexts=())], contexts=ZOO + UPSTREAM)])
        self.assertEqual(merged["missing"][0]["contexts"], [sprite_audit.UNATTRIBUTED])
        self.assertEqual(sprite_audit.world_misses(merged), [])

    def test_world_misses_keep_zoo_viewport_and_load_rows_only(self):
        merged = sprite_audit.merge_reports([report([
            miss(5048, "viewport", contexts=("m8-zoo-main",)),
            miss(14000, "viewport", contexts=UPSTREAM),
            miss(3, "load", kind="objdata", file="PKENT1.DAT", contexts=("m10-pen-z0",)),
            miss(7, "widget", contexts=ZOO),
        ], contexts=ZOO + UPSTREAM + ("m8-zoo-main", "m10-pen-z0"))])
        self.assertEqual(sorted((r["surface"], r["index"]) for r in sprite_audit.world_misses(merged)),
                         [("load", 3), ("viewport", 5048)])

    def test_out_of_scope_ranges_and_files_are_filtered(self):
        merged = sprite_audit.merge_reports([report([
            miss(11500, "load", contexts=ZOO), miss(11600, "load", contexts=ZOO),
            miss(0, "load", kind="objdata", file="BURGB.DAT", contexts=ZOO),
            miss(1, "load", kind="objdata", file="WFW1.DAT", contexts=ZOO)], contexts=ZOO)])
        scope = [{"g1": [11441, 11550], "reason": "r", "evidence": "e"},
                 {"objdata": "BURGB.DAT", "reason": "r", "evidence": "e"}]
        self.assertEqual([(r["kind"], r["index"]) for r in sprite_audit.world_misses(merged, scope)],
                         [("g1", 11600), ("objdata", 1)])

    def test_out_of_scope_objdata_entry_can_name_an_index_range(self):
        merged = sprite_audit.merge_reports([report([
            miss(86, "load", kind="objdata", file="TARMAC.DAT", contexts=ZOO),
            miss(87, "load", kind="objdata", file="TARMAC.DAT", contexts=ZOO),
            miss(108, "load", kind="objdata", file="TARMAC.DAT", contexts=ZOO),
            miss(109, "load", kind="objdata", file="TARMAC.DAT", contexts=ZOO)], contexts=ZOO)])
        scope = [{"objdata": "TARMAC.DAT", "range": [87, 108], "reason": "r", "evidence": "e"}]
        self.assertEqual([r["index"] for r in sprite_audit.world_misses(merged, scope)], [86, 109])

    def test_out_of_scope_entries_need_a_reason_and_evidence(self):
        with self.assertRaises(ValueError):
            sprite_audit.validate_out_of_scope([{"g1": [1, 2], "reason": "r"}])

    def test_blank_slots_are_covered_slots_whose_sheet_rect_is_fully_transparent(self):
        with tempfile.TemporaryDirectory() as tmp:
            write_manifest(tmp, {"solid": 0, "empty": 1},
                           [{"start": 10, "sprites": ["solid", "empty", None]}],
                           {"F.DAT": [{"start": 4, "sprites": ["empty"]}]})
            self.assertEqual(sprite_audit.blank_slots(tmp), [("g1", "", 11), ("objdata", "F.DAT", 4)])

    def test_buckets_name_the_art_a_row_needs(self):
        self.assertEqual(sprite_audit.bucket_of(miss(2100, "load")), "terrain.sand")
        self.assertEqual(sprite_audit.bucket_of(miss(0, "load", kind="objdata", file="PKENT1.DAT")), "objdata.PKENT1")
        self.assertEqual(sprite_audit.bucket_of(miss(99999, "load")), "g1.other")

    def run_world(self, missing, contexts, extra=()):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "r.json")
            with open(path, "w") as handle:
                json.dump(report(missing, contexts=contexts), handle)
            write_manifest(tmp, {"solid": 0}, [{"start": 1, "sprites": ["solid"]}])
            scope = os.path.join(tmp, "scope.json")
            with open(scope, "w") as handle:
                json.dump([], handle)
            return sprite_audit.main(["--world-strict", "--g1-open", tmp, "--out-of-scope", scope, *extra, path])

    def test_world_strict_exit_code(self):
        self.assertEqual(self.run_world([miss(5048, "viewport", contexts=ZOO)], ZOO), 1)
        self.assertEqual(self.run_world([miss(5048, "viewport", contexts=UPSTREAM)], UPSTREAM), 0)

    def test_world_strict_fails_on_a_blank_open_sprite(self):
        with tempfile.TemporaryDirectory() as tmp:
            write_manifest(tmp, {"empty": 1}, [{"start": 1, "sprites": ["empty"]}])
            path = os.path.join(tmp, "r.json")
            with open(path, "w") as handle:
                json.dump(report([], contexts=ZOO), handle)
            scope = os.path.join(tmp, "scope.json")
            with open(scope, "w") as handle:
                json.dump([], handle)
            self.assertEqual(sprite_audit.main(["--world-strict", "--g1-open", tmp, "--out-of-scope", scope, path]), 1)


if __name__ == "__main__":
    unittest.main()
