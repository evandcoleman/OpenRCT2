#!/usr/bin/env python3
"""Generate src/openrct2-ui/ZooCursorData.cpp: the open cursors for ZOO_NO_RCT2 mode (M15 step 10, D-2517).

    python3 -I tools/zoo-art/make_cursors.py

Drawn procedurally in tools/zoo-art/base_gfx/cursors.py; deterministic. test_cursors.py checks the output is current.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from base_gfx import cursors  # noqa: E402

OUT = os.path.join(HERE, "..", "..", "src", "openrct2-ui", "ZooCursorData.cpp")


def main():
    with open(OUT, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(cursors.cpp_source())
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
