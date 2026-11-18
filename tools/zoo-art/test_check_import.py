"""check_import: the runtime sees the committed art (python3 -I -m unittest discover -s tools/zoo-art -p 'test_*.py')."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_import  # noqa: E402


def write(path: str, data: bytes, mtime: float = None) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(data)
    if mtime is not None:
        os.utime(path, (mtime, mtime))


class CheckImportTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.source = os.path.join(self.tmp.name, "src")
        self.install = os.path.join(self.tmp.name, "install")
        for root in (self.source, self.install):
            write(os.path.join(root, "zoo.x", "object.json"), b"{}", 1000)
            write(os.path.join(root, "zoo.x", "images", "a.png"), b"new", 1000)

    def tearDown(self):
        self.tmp.cleanup()

    def run_check(self, *extra):
        return check_import.main(["--source", self.source, "--install", self.install, *extra])

    def test_byte_equal_install_passes(self):
        self.assertEqual(self.run_check(), 0)

    def test_stale_installed_image_fails(self):
        write(os.path.join(self.install, "zoo.x", "images", "a.png"), b"old")
        self.assertEqual(self.run_check(), 1)

    def test_image_missing_from_install_fails(self):
        write(os.path.join(self.source, "zoo.x", "images", "b.png"), b"new")
        self.assertEqual(self.run_check(), 1)

    def test_install_only_leftover_is_not_a_failure(self):
        write(os.path.join(self.install, "zoo.x", "images", "old.png"), b"old")
        self.assertEqual(self.run_check(), 0)

    def test_object_index_older_than_install_fails(self):
        index = os.path.join(self.tmp.name, "objects.idx")
        write(index, b"idx", 500)
        self.assertEqual(self.run_check("--index", index), 1)
        os.utime(index, (2000, 2000))
        self.assertEqual(self.run_check("--index", index), 0)


if __name__ == "__main__":
    unittest.main()
