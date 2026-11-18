"""Prove the runtime sees the committed art (M14 step 2). Stdlib only; run with `python3 -I`.

  python3 -I tools/zoo-art/check_import.py                          # data/zoo/objects vs build/install
  python3 -I tools/zoo-art/check_import.py --index "$ZOO_USER_DATA_PATH/object/objects.idx"

Regenerated art is invisible to the game until `ninja -C build install` copies it into the install tree that
`build/data` points at. This checks every file under each committed object directory against its installed copy,
byte for byte. With `--index`, it also checks that the game's object index is newer than every installed
`object.json`, so a walk run now reads the new art rather than a stale cache. Files only in the install (left over
from an older build) are listed but do not fail the check: the installed `object.json` is byte-equal to the
committed one, so the engine never loads them. Exit status 1 on any failure.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SOURCE = os.path.join(ROOT, "data", "zoo", "objects")
INSTALL = os.path.join(ROOT, "build", "install", "share", "openrct2", "object", "zoo")


def relative_files(root: str) -> set:
    found = set()
    for base, _dirs, files in os.walk(root):
        for name in files:
            found.add(os.path.relpath(os.path.join(base, name), root))
    return found


def same_bytes(a: str, b: str) -> bool:
    with open(a, "rb") as fa, open(b, "rb") as fb:
        return fa.read() == fb.read()


def compare(source: str, install: str) -> tuple:
    """(problems, extras): problems are missing or differing installed files, extras are install-only files."""
    if not os.path.isdir(install):
        return [f"install tree missing: {install}"], []
    src, dst = relative_files(source), relative_files(install)
    problems = [f"not installed: {rel}" for rel in sorted(src - dst)]
    problems += [f"stale install: {rel}" for rel in sorted(src & dst)
                 if not same_bytes(os.path.join(source, rel), os.path.join(install, rel))]
    return problems, sorted(dst - src)


def index_problems(install: str, index: str) -> list:
    if not os.path.isfile(index):
        return [f"object index missing: {index} (run `openrct2 scan-objects`)"]
    stamp = os.path.getmtime(index)
    newer = [rel for rel in sorted(relative_files(install)) if rel.endswith("object.json")
             and os.path.getmtime(os.path.join(install, rel)) > stamp]
    return [f"object index older than {rel} (run `openrct2 scan-objects`)" for rel in newer]


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", default=SOURCE)
    parser.add_argument("--install", default=INSTALL)
    parser.add_argument("--index", help="the game's object index; must be newer than every installed object.json")
    args = parser.parse_args(argv)
    problems, extras = compare(args.source, args.install)
    if args.index:
        problems += index_problems(args.install, args.index)
    for rel in extras:
        print(f"note: install-only file (not referenced): {rel}")
    for problem in problems:
        print(f"FAIL {problem}")
    if problems:
        return 1
    print(f"check_import: OK ({len(relative_files(args.source))} files byte-equal in {args.install})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
