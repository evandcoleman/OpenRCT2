"""Unit tests for check_msbuild_sync.py. Run: python3 -m unittest discover -s tools/zoo -p 'test_*.py'."""
import tempfile
import unittest
from pathlib import Path

import check_msbuild_sync as sync

VCXPROJ = """<?xml version="1.0" encoding="utf-8"?>
<Project ToolsVersion="14.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <ItemGroup>
{items}
  </ItemGroup>
  <ItemDefinitionGroup><ClCompile>{defs}</ClCompile></ItemDefinitionGroup>
</Project>
"""


def write(root: Path, rel: str, text: str = "") -> None:
    path = root / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def vcxproj(root: Path, rel: str, items: list[tuple[str, str]], defs: str = "") -> None:
    lines = "\n".join(f'    <{tag} Include="{path}" />' for tag, path in items)
    write(root, rel, VCXPROJ.format(items=lines, defs=defs))


class VcxprojItemsTests(unittest.TestCase):
    def test_resolves_backslashes_and_parent_references_to_repo_relative_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            vcxproj(root, "test/tests/tests.vcxproj", [("ClCompile", "zoo\\A.cpp"), ("ClCompile", "..\\..\\src\\ui\\B.cpp")])
            self.assertEqual(sync.vcxproj_items(root, "test/tests/tests.vcxproj"), {"test/tests/zoo/A.cpp", "src/ui/B.cpp"})


class GlobTargetTests(unittest.TestCase):
    def check(self, root: Path) -> sync.Report:
        if not (root / "src/lib/CMakeLists.txt").exists():
            write(root, "src/lib/CMakeLists.txt", "")
        report = sync.Report()
        sync.check_glob_target(root, sync.GlobTarget("src/lib/lib.vcxproj", "src/lib", "src/lib/CMakeLists.txt"), report)
        return report

    def test_reports_a_compile_unit_and_header_the_project_does_not_list(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/lib/zoo/New.cpp")
            write(root, "src/lib/zoo/New.h")
            write(root, "src/lib/Old.cpp")
            vcxproj(root, "src/lib/lib.vcxproj", [("ClCompile", "Old.cpp")])
            report = self.check(root)
            self.assertEqual(
                report.problems,
                ["src/lib/lib.vcxproj: missing src/lib/zoo/New.cpp", "src/lib/lib.vcxproj: missing src/lib/zoo/New.h"],
            )

    def test_passes_when_every_cmake_file_is_listed_and_ignores_non_source_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/lib/zoo/New.cpp")
            write(root, "src/lib/notes.md")
            vcxproj(root, "src/lib/lib.vcxproj", [("ClCompile", "zoo\\New.cpp")])
            self.assertTrue(self.check(root).ok)

    def test_a_missing_define_the_cmake_target_sets_is_reported_for_every_glob_target(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/lib/CMakeLists.txt", "target_compile_definitions(lib PRIVATE ZOO_LEGACY_IMPORT_DEFAULT=$<BOOL:${X}> OTHER=1)\n")
            vcxproj(root, "src/lib/lib.vcxproj", [], "ZOO_OTHER=1")
            self.assertEqual(
                self.check(root).problems,
                ["src/lib/lib.vcxproj: missing preprocessor definition ZOO_LEGACY_IMPORT_DEFAULT (set in src/lib/CMakeLists.txt)"],
            )

    def test_passes_when_the_project_defines_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/lib/CMakeLists.txt", "target_compile_definitions(lib PRIVATE ZOO_LEGACY_IMPORT_DEFAULT=$<BOOL:${X}>)\n")
            vcxproj(root, "src/lib/lib.vcxproj", [], "ZOO_LEGACY_IMPORT_DEFAULT=0;")
            self.assertTrue(self.check(root).ok)

    def test_named_upstream_gaps_are_not_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "src/openrct2/core/Http.Android.cpp")
            write(root, "src/openrct2/world/Direction.hpp")
            vcxproj(root, "src/openrct2/libopenrct2.vcxproj", [])
            write(root, "src/openrct2/CMakeLists.txt", "")
            report = sync.Report()
            sync.check_glob_target(root, sync.GlobTarget("src/openrct2/libopenrct2.vcxproj", "src/openrct2", "src/openrct2/CMakeLists.txt"), report)
            self.assertTrue(report.ok)


class TagAndPathTests(unittest.TestCase):
    def check(self, root: Path) -> list[str]:
        report = sync.Report()
        sync.check_tags_and_paths(root, "p/p.vcxproj", report)
        return report.problems

    def test_a_cpp_under_clinclude_and_a_header_under_clcompile_are_reported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for rel in ("p/A.cpp", "p/B.h", "p/C.hpp"):
                write(root, rel)
            vcxproj(root, "p/p.vcxproj", [("ClInclude", "A.cpp"), ("ClCompile", "B.h"), ("ClInclude", "C.hpp")])
            self.assertEqual(
                self.check(root),
                ["p/p.vcxproj: p/A.cpp is a ClInclude, expected ClCompile", "p/p.vcxproj: p/B.h is a ClCompile, expected ClInclude"],
            )

    def test_a_listed_path_missing_on_disk_fails_and_so_does_a_wildcard_matching_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "p/Real.cpp")
            vcxproj(
                root,
                "p/p.vcxproj",
                [("ClCompile", "Real.cpp"), ("ClInclude", "Gone.h"), ("None", "shaders\\**\\*.frag")],
            )
            self.assertEqual(
                self.check(root),
                ["p/p.vcxproj: lists p/Gone.h, which is not on disk", "p/p.vcxproj: p/shaders/**/*.frag matches no file"],
            )

    def test_a_wildcard_that_matches_a_file_passes(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "p/shaders/a/x.frag")
            vcxproj(root, "p/p.vcxproj", [("None", "shaders\\**\\*.frag")])
            self.assertEqual(self.check(root), [])


class ListedTargetTests(unittest.TestCase):
    CMAKE = """set(test_files
   "${CMAKE_CURRENT_SOURCE_DIR}/A.cpp"
   # a comment with "quoted text.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/zoo/B.cpp"
   "${CMAKE_CURRENT_SOURCE_DIR}/../../src/ui/C.cpp")
target_compile_definitions(T PRIVATE ZOO_SOURCE_DATA_DIR="x" ZOO_TEST_DATA_DIR="y")
"""

    def target(self) -> sync.ListedTarget:
        return sync.ListedTarget("test/tests/tests.vcxproj", "test/tests/CMakeLists.txt", "test_files")

    def build(self, root: Path, items, defs: str) -> sync.Report:
        for rel in ("test/tests/A.cpp", "test/tests/zoo/B.cpp", "src/ui/C.cpp"):
            write(root, rel)
        write(root, "test/tests/CMakeLists.txt", self.CMAKE)
        vcxproj(root, "test/tests/tests.vcxproj", items, defs)
        report = sync.Report()
        sync.check_listed_target(root, self.target(), report)
        return report

    def test_parses_the_explicit_list_ignoring_comments_and_resolving_parent_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            write(root, "test/tests/CMakeLists.txt", self.CMAKE)
            self.assertEqual(
                sync.cmake_listed_files(root, "test/tests/CMakeLists.txt", "test_files"),
                {"test/tests/A.cpp", "test/tests/zoo/B.cpp", "src/ui/C.cpp"},
            )

    def test_reports_a_missing_test_file_and_a_missing_zoo_definition(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = self.build(
                Path(tmp),
                [("ClCompile", "A.cpp"), ("ClCompile", "..\\..\\src\\ui\\C.cpp")],
                "ZOO_SOURCE_DATA_DIR=&quot;x&quot;;",
            )
            self.assertEqual(
                report.problems,
                [
                    "test/tests/tests.vcxproj: missing test/tests/zoo/B.cpp",
                    "test/tests/tests.vcxproj: missing preprocessor definition ZOO_TEST_DATA_DIR (set in test/tests/CMakeLists.txt)",
                ],
            )

    def test_passes_when_files_and_definitions_match(self):
        with tempfile.TemporaryDirectory() as tmp:
            report = self.build(
                Path(tmp),
                [("ClCompile", "A.cpp"), ("ClCompile", "zoo\\B.cpp"), ("ClCompile", "..\\..\\src\\ui\\C.cpp")],
                "ZOO_SOURCE_DATA_DIR=x;ZOO_TEST_DATA_DIR=y",
            )
            self.assertTrue(report.ok, report.problems)


class RepoTests(unittest.TestCase):
    def test_the_real_repository_is_in_sync(self):
        report = sync.run_check(Path(__file__).resolve().parents[2])
        self.assertTrue(report.ok, "\n".join(report.problems[:20]))


if __name__ == "__main__":
    unittest.main()
