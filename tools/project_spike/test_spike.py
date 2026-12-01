"""Check the relocation helper's header precedence independently of an engine build.
The compiled four-case comparison exercises the actual CMake/ABI contracts.
"""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).parent / "source"))
from install_headers import install


class HeaderInstallation(unittest.TestCase):
    def test_precedence_buckets_and_reinstall(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            first, second, lists, output = [root / name for name in ["generated", "source", "lists", "installed"]]
            for path in [first, second, lists]:
                path.mkdir()
            (first / "revision.h").write_text("generated")
            (second / "revision.h").write_text("fallback")
            (second / "public.hpp").write_text("public")
            (second / "private.cpp").write_text("not a public header")
            (lists / "sdl.txt").write_text(f"{first}\n{second}\n")
            (lists / "other.txt").write_text(f"{second}\n")
            install(lists, output)
            self.assertEqual((output / "sdl/revision.h").read_text(), "generated")
            self.assertEqual((output / "other/revision.h").read_text(), "fallback")
            self.assertFalse((output / "sdl/private.cpp").exists())
            (first / "revision.h").write_text("changed")
            install(lists, output)
            self.assertEqual((output / "sdl/revision.h").read_text(), "changed")

    def test_missing_header_root_is_explicit(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            (root / "target.txt").write_text(str(root / "missing"))
            with self.assertRaisesRegex(RuntimeError, "Header root missing"):
                install(root, root / "output")


if __name__ == "__main__":
    unittest.main()
