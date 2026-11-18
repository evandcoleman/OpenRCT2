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


if __name__ == "__main__":
    unittest.main()
