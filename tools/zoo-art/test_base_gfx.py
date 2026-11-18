"""python3 -I -m unittest discover -s tools/zoo-art -p 'test_base_gfx.py'

Guards for the open base graphics (data/zoo/g1-open, M15). Art comes only from local procedural generation: the
generator may read the repo's own sources and nothing from RCT1/RCT2 (D-2501).
"""
import builtins
import glob
import importlib
import io
import os
import re
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)

# Where the generator may read from: its own code, the engine headers it takes indices and the palette from, and
# OpenRCT2's own resources. Everything else (an RCT2 install, g1.dat, csg, OBJDATA, the cursor bitmaps) is refused.
ALLOWED_READ_ROOTS = tuple(os.path.join(ROOT, p) for p in (
    "tools/zoo-art", "src/openrct2/SpriteIds.h", "src/openrct2/drawing/ImageImporter.h", "resources/palettes"))
FORBIDDEN_TEXT = re.compile(r"(?i)g1\.dat|g2\.dat|csg1|cursordata|game_path|rct2_path|\bopen\([^)]*objdata")
GENERATOR_SOURCES = [os.path.join(HERE, "make_base_gfx.py")] + sorted(glob.glob(os.path.join(HERE, "base_gfx", "*.py")))


def run_generator(out):
    """Imports make_base_gfx afresh and runs its main() into `out`; returns every path it opened for reading.

    Fresh imports: the palette and sprite tables are read at import time."""
    for name in [n for n in sys.modules if n in ("make_base_gfx", "zoo_palette", "zoo_common") or n.startswith("base_gfx")]:
        del sys.modules[name]
    reads = []
    real_open = builtins.open

    def recording_open(path, mode="r", *args, **kwargs):
        if not any(flag in mode for flag in "wax+"):
            reads.append(os.path.realpath(os.fspath(path)))
        return real_open(path, mode, *args, **kwargs)

    with mock.patch.object(builtins, "open", recording_open), mock.patch.object(io, "open", recording_open), \
            mock.patch.object(sys, "argv", ["make_base_gfx.py", "--out", out]), \
            mock.patch("sys.stdout", new_callable=io.StringIO):
        importlib.import_module("make_base_gfx").main()
    return reads


class ProvenanceTests(unittest.TestCase):
    def test_no_rct2_inputs(self):
        with tempfile.TemporaryDirectory() as out:
            reads = run_generator(out)
        allowed = tuple(os.path.realpath(root) for root in ALLOWED_READ_ROOTS)
        outside = sorted({path for path in reads if not path.startswith(allowed)
                          and not path.startswith(os.path.realpath(out))})
        self.assertEqual(outside, [], "the generator read files outside its own sources")
        self.assertTrue(reads, "the recorder saw no reads: the check is not wired")

    def test_generator_sources_name_no_rct2_file(self):
        for path in GENERATOR_SOURCES:
            with open(path, encoding="utf-8") as handle:
                self.assertIsNone(FORBIDDEN_TEXT.search(handle.read()), path)


if __name__ == "__main__":
    unittest.main()
