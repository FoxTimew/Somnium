# Exercises dependency-based analysis selection and its fail-closed boundaries.
# Real compiler/cache depfiles are additionally tested by ci/test_compiler_cache.py.
from pathlib import Path
import json
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import run_clang_tidy as tidy


class DependencySelectionTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        self.build = self.root / "build with spaces"
        self.build.mkdir()
        self.a, self.b = self.root / "engine/a.cpp", self.root / "game/b.cpp"
        self.header = self.root / "engine/include/shared header.hpp"
        self.private = self.root / "engine/private.hpp"
        self.entries = []
        for source, output in [(self.a, "a.o"), (self.a, "a-variant.o"), (self.b, "b.o")]:
            (self.build / output).touch()
            self.entries.append({"directory": str(self.build), "file": str(source), "output": output})

    def records(self):
        def block(target, paths):
            return f"{target}: #deps {len(paths)}, deps mtime 123 (VALID)\n" + "".join(f"    {p}\n" for p in paths) + "\n"
        return (block("a.o", [self.a, self.header]) + block("a-variant.o", [self.a, self.private])
                + block("b.o", [self.b, self.header]))

    def dependencies(self, text=None):
        return tidy.source_dependencies(tidy.owned_entries(self.entries, self.root),
                                        tidy.ninja_dependencies(text or self.records(), self.build))

    def test_source_shared_header_and_variant_private_header(self):
        deps = self.dependencies()
        self.assertEqual(set(tidy.affected_sources(deps, {self.a})), {self.a})
        self.assertEqual(set(tidy.affected_sources(deps, {self.header})), {self.a, self.b})
        self.assertEqual(set(tidy.affected_sources(deps, {self.private})), {self.a})
        self.assertEqual(tidy.affected_sources(deps, {self.root / "README.md"}), {})

    def test_relative_paths_and_spaces_are_resolved(self):
        deps = self.dependencies(self.records().replace(str(self.header), "../engine/include/shared header.hpp"))
        self.assertIn(self.header, deps[self.a])
        # Ninja counts spelling aliases separately; normalization must not make
        # their otherwise valid depfile appear truncated.
        text = f"a.o: #deps 2, deps mtime 123 (VALID)\n    {self.header}\n    ../engine/include/shared header.hpp\n"
        self.assertEqual(tidy.ninja_dependencies(text, self.build)[self.build / "a.o"],
                         (True, {self.header}))

    def test_shader_output_aliases_are_excluded_but_duplicate_objects_fail(self):
        shaders = "shaders/x.spv: #deps 1, deps mtime 123 (VALID)\n    a.hlsl\n\n"
        targets = {self.build / entry["output"] for entry in self.entries}
        records = tidy.ninja_dependencies(self.records() + shaders + shaders, self.build, targets)
        self.assertEqual(len(records), 3)
        with self.assertRaisesRegex(RuntimeError, "Duplicate"):
            tidy.ninja_dependencies(self.records() * 2, self.build, targets)

    def test_stale_missing_malformed_or_empty_dependency_data_fails(self):
        for text in [self.records().replace("VALID", "STALE", 1),
                     self.records().replace("a.o: #deps 2", "a.o: #deps 8"),
                     "unknown format\n"]:
            with self.subTest(text=text[:50]), self.assertRaises(RuntimeError):
                self.dependencies(text)
        with self.assertRaisesRegex(RuntimeError, "Missing/stale"):
            tidy.source_dependencies(tidy.owned_entries(self.entries, self.root), {})

    def test_msvc_header_only_records_and_source_with_no_headers(self):
        records = {self.build / "a.o": (True, {self.header}),
                   self.build / "a-variant.o": (True, {self.private}),
                   self.build / "b.o": (True, set())}
        deps = tidy.source_dependencies(tidy.owned_entries(self.entries, self.root), records)
        self.assertEqual(deps[self.a], {self.a, self.header, self.private})
        self.assertEqual(deps[self.b], {self.b})
        parsed = tidy.ninja_dependencies("b.o: #deps 0, deps mtime 123 (VALID)\n\n", self.build)
        self.assertEqual(parsed[self.build / "b.o"], (True, set()))

    def test_missing_object_or_output_fails(self):
        (self.build / "a.o").unlink()
        with self.assertRaisesRegex(RuntimeError, "Missing/stale"):
            self.dependencies()
        self.entries[0].pop("output")
        with self.assertRaisesRegex(RuntimeError, "no object output"):
            self.dependencies()

    def test_dependencies_are_excluded_and_empty_database_rejected(self):
        foreign = {"directory": str(self.build), "file": "../vendor/library.cpp", "output": "third.o"}
        self.assertEqual(len(tidy.owned_entries(self.entries + [foreign], self.root)), 3)
        with self.assertRaisesRegex(RuntimeError, "No Somnium"):
            tidy.owned_entries([foreign], self.root)

    def test_changed_selection_records_exact_reasons_and_full_mode_needs_no_deps(self):
        (self.build / "compile_commands.json").write_text(json.dumps(self.entries), encoding="utf-8")
        with patch.object(tidy, "changed_files", return_value=("base", "head", {"engine/private.hpp"}, set())), \
             patch.object(tidy, "full_reason", return_value=None), \
             patch.object(tidy.subprocess, "check_output", return_value=self.records()):
            report, sources = tidy.selection(self.root, self.build, "changed", "main", "18.1.3", "ninja")
        self.assertEqual(sources, [self.a])
        self.assertEqual(report["causes"], {"engine/a.cpp": ["engine/private.hpp"]})
        self.assertEqual((report["source_count"], report["object_count"]), (2, 3))
        with patch.object(tidy.subprocess, "check_output", side_effect=AssertionError("Full needs no Git/Ninja")):
            report, sources = tidy.selection(self.root, self.build, "full", "main", "18.1.3", "ninja")
        self.assertEqual(set(sources), {self.a, self.b})
        self.assertEqual(report["scope"], "full")

    def test_configuration_tool_pin_and_actual_version_force_full(self):
        pins = {"clang_linux": "18.1.3", "clang_tidy_windows": "18.1.3"}
        path = self.root / "tools/ci/toolchain.json"
        path.parent.mkdir(parents=True)
        path.write_text(json.dumps(pins), encoding="utf-8")
        with patch.object(tidy, "git", return_value=json.dumps(pins)):
            self.assertIsNone(tidy.full_reason(self.root, "base", set(), set(), "18.1.3"))
            self.assertIn("configuration", tidy.full_reason(self.root, "base", {".clang-tidy"}, set(), "18.1.3"))
            self.assertIn("version", tidy.full_reason(self.root, "base", set(), set(), "18.1.8"))
            self.assertIn("removed header", tidy.full_reason(self.root, "base", set(), {"engine/old.hpp"}, "18.1.3"))
            path.write_text(json.dumps({key: "18.1.8" for key in pins}), encoding="utf-8")
            self.assertIn("version", tidy.full_reason(self.root, "base", set(), set(), "18.1.3"))


class GitComparisonTests(unittest.TestCase):
    def test_main_baseline_dirty_untracked_removed_and_missing_ref(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder).resolve()

            def git(*args):
                return subprocess.check_output(["git", "-C", str(root), "-c", "core.autocrlf=false",
                    "-c", "user.name=CI fixture", "-c", "user.email=ci@example.invalid", "-c", "commit.gpgsign=false",
                    *args], stderr=subprocess.STDOUT).decode().strip()

            git("init", "-b", "main")
            (root / "a.hpp").write_text("one\n")
            git("add", ".")
            git("commit", "-m", "base")
            baseline = git("rev-parse", "HEAD")
            git("switch", "-c", "feature")
            (root / "README.md").write_text("two\n")
            git("add", ".")
            git("commit", "-m", "docs")
            (root / "a.hpp").unlink()
            (root / "new header.hpp").write_text("new\n")
            base, _, changed, removed = tidy.changed_files(root, "main")
            self.assertEqual(base, baseline)
            self.assertEqual(changed, {"a.hpp", "new header.hpp", "README.md"})
            self.assertEqual(removed, {"a.hpp"})
            with self.assertRaises(subprocess.CalledProcessError):
                tidy.changed_files(root, "missing-main")
            git("add", ".")
            git("commit", "-m", "headers")
            git("switch", "main")
            git("merge", "--no-ff", "feature", "-m", "phase")
            base, head, changed, _ = tidy.changed_files(root, "main")
            self.assertEqual(base, baseline)
            self.assertNotEqual(base, head)
            self.assertIn("new header.hpp", changed)


if __name__ == "__main__":
    unittest.main()
