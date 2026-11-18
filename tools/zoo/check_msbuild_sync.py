#!/usr/bin/env python3
"""Check that the Windows MSBuild projects list every file CMake builds (D-2601).

CMake globs (libopenrct2, openrct2-ui, openrct2-cli) or lists explicitly (tests); the .vcxproj files list every
file by hand. MSBuild cannot run here, so this script is the gate. Exits 1 when a project is missing a
compile unit or a header CMake builds, lacks a ZOO_* definition its CMake target sets, lists a source under the wrong
item tag (ClCompile for .cpp, ClInclude for .h/.hpp), or lists a path that is not on disk (a wildcard must match).

Upstream's own projects trail CMake in a few places. Those gaps are named in the allowlists below, so only
drift introduced since is reported.
"""
from __future__ import annotations

import argparse
import os
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable

ITEM_TAGS = "ClCompile|ClInclude|None|Text|ResourceCompile|Midl"
ITEM_RE = re.compile(rf'<({ITEM_TAGS})\s+Include="([^"]+)"')
DEFINE_RE = re.compile(r"\b(ZOO_[A-Z_]+)=")
SOURCE_EXTS = (".cpp",)
HEADER_EXTS = (".h", ".hpp")

# Platform-specific units that no Windows project compiles (upstream's vcxproj omits them too).
PLATFORM_ONLY = frozenset(
    {
        "src/openrct2/core/Http.Android.cpp",
        "src/openrct2/platform/Platform.Emscripten.cpp",
    }
)
# Headers upstream's libopenrct2.vcxproj never listed. Headers are not compiled, so this only affects the IDE tree.
UPSTREAM_UNLISTED_HEADERS = frozenset(
    {
        "src/openrct2/actions/CommandFlag.h",
        "src/openrct2/actions/GameCommand.h",
        "src/openrct2/core/CoordsRange.hpp",
        "src/openrct2/drawing/Drawing.Sprite.h",
        "src/openrct2/drawing/DrawingLock.hpp",
        "src/openrct2/drawing/ImageIndexType.h",
        "src/openrct2/interface/StdInOutConsole.h",
        "src/openrct2/interface/ViewportFlags.h",
        "src/openrct2/interface/WindowTypes.h",
        "src/openrct2/localisation/StringIdType.h",
        "src/openrct2/object/PathAdditionFlags.h",
        "src/openrct2/paint/entity/Paint.Balloon.h",
        "src/openrct2/paint/support/WoodenSupports.hpp",
        "src/openrct2/paint/track/coaster/TwisterRollerCoaster.h",
        "src/openrct2/rct12/ScenarioPatcher.h",
        "src/openrct2/ride/RideManager.hpp",
        "src/openrct2/world/Direction.hpp",
    }
)
ALLOWED_MISSING = PLATFORM_ONLY | UPSTREAM_UNLISTED_HEADERS


@dataclass(frozen=True)
class GlobTarget:
    """A project whose CMake target globs a directory."""

    vcxproj: str
    source_dir: str
    cmakelists: str


@dataclass(frozen=True)
class ListedTarget:
    """A project whose CMake target lists files explicitly in a CMakeLists.txt (tests)."""

    vcxproj: str
    cmakelists: str
    list_name: str


GLOB_TARGETS = (
    GlobTarget("src/openrct2/libopenrct2.vcxproj", "src/openrct2", "src/openrct2/CMakeLists.txt"),
    GlobTarget("src/openrct2-ui/libopenrct2ui.vcxproj", "src/openrct2-ui", "src/openrct2-ui/CMakeLists.txt"),
    GlobTarget("src/openrct2-cli/openrct2-cli.vcxproj", "src/openrct2-cli", "src/openrct2-cli/CMakeLists.txt"),
)
# Every project that lists files; each listed path must exist.
ALL_VCXPROJ = (
    "src/openrct2/libopenrct2.vcxproj",
    "src/openrct2-ui/libopenrct2ui.vcxproj",
    "src/openrct2-cli/openrct2-cli.vcxproj",
    "src/openrct2-win/openrct2-win.vcxproj",
    "src/openrct2-data/openrct2-data.vcxproj",
    "src/openrct2-deps/openrct2-deps.vcxproj",
    "test/tests/tests.vcxproj",
)
EXPECTED_TAG = {".cpp": "ClCompile", ".h": "ClInclude", ".hpp": "ClInclude"}
LISTED_TARGETS = (ListedTarget("test/tests/tests.vcxproj", "test/tests/CMakeLists.txt", "test_files"),)


@dataclass
class Report:
    problems: list[str] = field(default_factory=list)
    checked: dict[str, int] = field(default_factory=dict)

    @property
    def ok(self) -> bool:
        return not self.problems


def _norm(path: str | Path) -> str:
    return os.path.normpath(str(path)).replace(os.sep, "/")


def vcxproj_entries(root: Path, vcxproj: str) -> list[tuple[str, str]]:
    """(item tag, repo-relative path) of every file item a .vcxproj lists (backslashes and `..` resolved)."""
    text = (root / vcxproj).read_text(encoding="utf-8-sig")
    base = Path(vcxproj).parent
    return [(tag, _norm(base / item.replace("\\", "/"))) for tag, item in ITEM_RE.findall(text)]


def vcxproj_items(root: Path, vcxproj: str) -> set[str]:
    return {path for _, path in vcxproj_entries(root, vcxproj)}


def glob_files(root: Path, source_dir: str) -> set[str]:
    """What CMake's GLOB_RECURSE picks up: every .cpp/.h/.hpp below the target's folder."""
    base = root / source_dir
    return {
        _norm(p.relative_to(root))
        for p in base.rglob("*")
        if p.is_file() and p.suffix in SOURCE_EXTS + HEADER_EXTS
    }


def _command_body(text: str, command: str, first_arg: str) -> str | None:
    """Text between `command(first_arg` and its closing paren, skipping parens inside quoted strings."""
    match = re.search(rf"\b{command}\(\s*{re.escape(first_arg)}\b", text)
    if not match:
        return None
    depth, quoted = 1, False
    for i in range(match.end(), len(text)):
        char = text[i]
        if char == '"':
            quoted = not quoted
        elif not quoted and char == "(":
            depth += 1
        elif not quoted and char == ")":
            depth -= 1
            if depth == 0:
                return text[match.end() : i]
    return None


def cmake_listed_files(root: Path, cmakelists: str, list_name: str) -> set[str]:
    """Quoted paths inside `set(<list_name> ... )`, with ${CMAKE_CURRENT_SOURCE_DIR} resolved."""
    text = (root / cmakelists).read_text(encoding="utf-8")
    body = _command_body(text, "set", list_name)
    if body is None:
        raise ValueError(f"set({list_name} ...) not found in {cmakelists}")
    body = re.sub(r"(?m)^\s*#.*$", "", body)
    here = Path(cmakelists).parent
    files = set()
    for item in re.findall(r'"([^"]+)"', body):
        files.add(_norm(here / item.replace("${CMAKE_CURRENT_SOURCE_DIR}/", "")))
    return files


def cmake_zoo_defines(root: Path, cmakelists: str) -> set[str]:
    text = (root / cmakelists).read_text(encoding="utf-8")
    return set(DEFINE_RE.findall(text))


def compare(expected: Iterable[str], listed: set[str], allowed: frozenset[str] = frozenset()) -> list[str]:
    """Files CMake builds that the project does not list, minus the named upstream gaps."""
    return sorted(f for f in set(expected) if f not in listed and f not in allowed)


def check_defines(root: Path, vcxproj: str, cmakelists: str, report: Report) -> None:
    """Every ZOO_*= definition the CMake target sets must appear in the project file."""
    text = (root / vcxproj).read_text(encoding="utf-8-sig")
    for define in sorted(cmake_zoo_defines(root, cmakelists)):
        if f"{define}=" not in text:
            report.problems.append(f"{vcxproj}: missing preprocessor definition {define} (set in {cmakelists})")


def check_tags_and_paths(root: Path, vcxproj: str, report: Report) -> None:
    """Sources sit under the right item tag, and every listed path exists (a wildcard must match something)."""
    for tag, path in vcxproj_entries(root, vcxproj):
        expected = EXPECTED_TAG.get(Path(path).suffix)
        if expected and tag != expected:
            report.problems.append(f"{vcxproj}: {path} is a {tag}, expected {expected}")
        if "*" in path:
            if not any(root.glob(path)):
                report.problems.append(f"{vcxproj}: {path} matches no file")
        elif not (root / path).exists():
            report.problems.append(f"{vcxproj}: lists {path}, which is not on disk")


def check_glob_target(root: Path, target: GlobTarget, report: Report) -> None:
    built = glob_files(root, target.source_dir)
    listed = vcxproj_items(root, target.vcxproj)
    report.checked[target.vcxproj] = len(built)
    for f in compare(built, listed, ALLOWED_MISSING):
        report.problems.append(f"{target.vcxproj}: missing {f}")
    check_defines(root, target.vcxproj, target.cmakelists, report)


def check_listed_target(root: Path, target: ListedTarget, report: Report) -> None:
    built = cmake_listed_files(root, target.cmakelists, target.list_name)
    listed = vcxproj_items(root, target.vcxproj)
    report.checked[target.vcxproj] = len(built)
    for f in compare(built, listed):
        report.problems.append(f"{target.vcxproj}: missing {f}")
    for f in sorted(p for p in built if not (root / p).exists()):
        report.problems.append(f"{target.cmakelists}: lists {f}, which is not on disk")
    check_defines(root, target.vcxproj, target.cmakelists, report)


def run_check(root: Path) -> Report:
    report = Report()
    for target in GLOB_TARGETS:
        check_glob_target(root, target, report)
    for target in LISTED_TARGETS:
        check_listed_target(root, target, report)
    for vcxproj in ALL_VCXPROJ:
        if (root / vcxproj).exists():
            check_tags_and_paths(root, vcxproj, report)
    return report


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
    args = parser.parse_args(argv)
    report = run_check(args.root)
    for line in report.problems:
        print(f"FAIL: {line}", file=sys.stderr)
    for project, count in report.checked.items():
        print(f"checked {project}: {count} CMake files")
    print("msbuild sync: ok" if report.ok else f"msbuild sync: {len(report.problems)} problem(s)")
    return 0 if report.ok else 1


if __name__ == "__main__":
    sys.exit(main())
