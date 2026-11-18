"""Read access to a generated open base-graphics set (data/zoo/g1-open) for guards and review tools (M15).

A slot's sprite is returned as {(sx, sy): rgb} in screen pixels relative to the sprite's anchor: the point the
engine paints it at. That is the frame every geometry guard compares against tile footprint ground truth.
"""
import json
import os
import sys
from functools import lru_cache

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import zoo_common  # noqa: E402

DEFAULT_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "data", "zoo", "g1-open"))


class OpenSet:
    def __init__(self, directory=DEFAULT_DIR):
        self.directory = directory
        with open(os.path.join(directory, "manifest.json"), encoding="utf-8") as handle:
            self.manifest = json.load(handle)
        self._g1 = self._slots(self.manifest.get("g1", []))
        self._objdata = {file: self._slots(ranges) for file, ranges in self.manifest.get("objdata", {}).items()}
        self._sheets = {}

    @staticmethod
    def _slots(ranges):
        slots = {}
        for block in ranges:
            for offset, name in enumerate(block["sprites"]):
                slots[block["start"] + offset] = name
        return slots

    def g1_name(self, index):
        """The sprite id in slot `index`; None for an intentionally blank slot. KeyError when not covered."""
        return self._g1[index]

    def has_g1(self, index):
        return index in self._g1

    def objdata_name(self, file, index):
        return self._objdata[file][index]

    def record(self, name):
        return self.manifest["sprites"][name]

    def pixels(self, name):
        """{(sx, sy): (r, g, b, a)} of the sprite's opaque pixels, anchor-relative."""
        if name is None:
            return {}
        rec = self.record(name)
        if rec["sheet"] not in self._sheets:
            self._sheets[rec["sheet"]] = zoo_common.read_png(os.path.join(self.directory, rec["sheet"]))
        _, _, rows = self._sheets[rec["sheet"]]
        out = {}
        for r in range(rec["srcHeight"]):
            row = rows[rec["srcY"] + r]
            for c in range(rec["srcWidth"]):
                px = row[(rec["srcX"] + c) * 4:(rec["srcX"] + c) * 4 + 4]
                if px[3] >= 128:
                    out[(rec["x"] + c, rec["y"] + r)] = tuple(px)
        return out

    def g1_pixels(self, index):
        return self.pixels(self.g1_name(index))

    def objdata_pixels(self, file, index):
        return self.pixels(self.objdata_name(file, index))


@lru_cache(maxsize=None)
def default_set():
    return OpenSet()
