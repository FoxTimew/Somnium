"""Exercise portable manifests and engine locks using real disposable Git trees.
Negative cases must fail before any build or host can consume the project.
"""
import copy
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import contract


def write(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def fixture(root):
    files = ["src/game.cpp", "src/entry.cpp", "include/game/state.hpp", "tests/game.cpp",
             "assets/scènes/titre.json", "assets/input/default.json", "assets/fonts/font.ttf",
             "assets/fonts/charset.json", "assets/fonts/LICENSE.txt", "shaders/model.hlsl"]
    for name in files:
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("{}\n", encoding="utf-8")
    data = dict(schema=1, id="balise", name="La Balise", executable="Balise", version="1.0.0",
                assets_root="assets", scene="scènes/titre.json", input="input/default.json",
                module=dict(sources=["src/game.cpp"], include_dirs=["include"], entry="src/entry.cpp"),
                tests=[dict(name="game", sources=["tests/game.cpp"])],
                fonts=[dict(id="main", source="assets/fonts/font.ttf", charset="assets/fonts/charset.json",
                            license="assets/fonts/LICENSE.txt")], shaders=[],
                export=dict(assets=["scènes/titre.json", "input/default.json"]))
    write(root / "project.json", data)
    return data


class ManifestTests(unittest.TestCase):
    def test_module_test_variants_are_scoped_and_do_not_override_engine_flags(self):
        data = fixture(self.root)
        good = dict(name='replacement', source_definitions={'BALISE_TEST_LAYOUT': 2},
                    entry_definitions={'BALISE_TEST_FAILURE': 0})
        data['module']['test_variants'] = [good]
        write(self.root / 'project.json', data)
        self.assertEqual(contract.load_project(self.root / 'project.json').data['module']['test_variants'], [good])
        for variant in [dict(good, name='game'), dict(good, source_definitions={'SOMNIUM_ENABLE_ITERATION': 0}),
                        dict(good, source_definitions={'BALISE_TEST_LAYOUT': True}),
                        dict(good, source_definitions={'BALISE_TEST_LAYOUT': '2;bad'}),
                        dict(good, source_definitions={'BALISE_TEST_LAYOUT': 2**31}),
                        dict(good, entry_definitions={'BALISE_TEST_LAYOUT': 3})]:
            data['module']['test_variants'] = [variant]
            write(self.root / 'project.json', data)
            with self.subTest(variant=variant), self.assertRaises(contract.ContractError):
                contract.load_project(self.root / 'project.json')
        data['module']['test_variants'] = [good, good]
        write(self.root / 'project.json', data)
        with self.assertRaises(contract.ContractError):
            contract.load_project(self.root / 'project.json')

    def test_script_test_is_project_relative_and_cannot_mix_cpp(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            data = fixture(root)
            (root / 'tests/scenario.py').write_text('print("scenario")\n', encoding='utf-8')
            data['tests'] = [dict(name='scenario', script='tests/scenario.py')]
            write(root / 'project.json', data)
            self.assertEqual(contract.load_project(root / 'project.json').data['tests'], data['tests'])
            for test in [dict(name='missing'),
                         dict(name='mixed', script='tests/scenario.py', sources=['tests/game.cpp']),
                         dict(name='includes', script='tests/scenario.py', include_dirs=['include']),
                         dict(name='wrong', script='tests/game.cpp'),
                         dict(name='outside', script='../scenario.py')]:
                with self.subTest(test=test):
                    data['tests'] = [test]
                    write(root / 'project.json', data)
                    with self.assertRaises(contract.ContractError):
                        contract.load_project(root / 'project.json')

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="Somnium contrat é ")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name) / "Projet été"
        self.data = fixture(self.root)
        self.path = self.root / "project.json"

    def load(self, data=None):
        if data is not None:
            write(self.path, data)
        return contract.load_project(self.path)

    def test_minimal_and_shader_override(self):
        project = self.load()
        self.assertEqual(project.root, self.root.resolve())
        self.assertEqual(project.assets, self.root.resolve() / "assets")
        self.data["shaders"] = [dict(role="model.lambert", source="shaders/model.hlsl", stage="fragment",
                                     entrypoint="psMain", include_dirs=["shaders"])]
        self.load(self.data)

    def test_resolution_is_independent_of_cwd(self):
        previous = Path.cwd()
        try:
            os.chdir(self.root.parent)
            self.load()
        finally:
            os.chdir(previous)

    def test_schema_fields_and_duplicate_json_keys(self):
        for field in self.data:
            data = copy.deepcopy(self.data)
            del data[field]
            with self.subTest(field=field), self.assertRaisesRegex(contract.ContractError, "missing fields"):
                self.load(data)
        for value in (True, 2, "1", None):
            data = {**self.data, "schema": value}
            with self.subTest(value=value), self.assertRaisesRegex(contract.ContractError, "schema"):
                self.load(data)
        with self.assertRaisesRegex(contract.ContractError, "unknown fields.*engine"):
            self.load({**self.data, "engine": "C:/somewhere"})
        self.path.write_text('{"schema":1,"schema":1}', encoding="utf-8")
        with self.assertRaisesRegex(contract.ContractError, "duplicate key 'schema'"):
            self.load()

    def test_names_and_types(self):
        for value in ("", "has spaces", "../escape", "CON", "LPT9", "X;message", 12, None):
            with self.subTest(value=value), self.assertRaises(contract.ContractError):
                self.load({**self.data, "executable": value})
        for field, value in (("tests", {}), ("module", []), ("fonts", []), ("version", "main")):
            with self.subTest(field=field), self.assertRaises(contract.ContractError):
                self.load({**self.data, field: value})

    def test_font_license_cannot_overwrite_a_generated_product(self):
        path = self.root / 'assets/fonts/font.json'
        path.write_text('license', encoding='utf-8')
        self.data['fonts'][0]['license'] = 'assets/fonts/font.json'
        with self.assertRaisesRegex(contract.ContractError, 'collides with a generated font product'):
            self.load(self.data)

    def test_path_escape_case_and_duplicates(self):
        for value in ("../src/game.cpp", str(self.root / "src/game.cpp"), "src/../src/game.cpp",
                      "src\\game.cpp", "src//game.cpp", "src/GAME.cpp", "src/missing.cpp",
                      "src/game.cpp ", "src/game.cpp:stream", "src/game.cpp;other"):
            data = copy.deepcopy(self.data)
            data["module"]["sources"] = [value]
            with self.subTest(value=value), self.assertRaisesRegex(contract.ContractError, "project.module.sources"):
                self.load(data)
        data = copy.deepcopy(self.data)
        data["module"]["sources"] *= 2
        with self.assertRaisesRegex(contract.ContractError, "duplicate path"):
            self.load(data)
        data["module"]["sources"] = ["src/entry.cpp"]
        with self.assertRaisesRegex(contract.ContractError, "entry is compiled separately"):
            self.load(data)

    def test_link_cannot_smuggle_external_sources(self):
        outside = self.root.parent / "outside"
        outside.mkdir()
        (outside / "game.cpp").write_text("// outside\n", encoding="utf-8")
        link = self.root / "linked"
        if os.name == "nt":
            # Junction creation needs no elevation or developer-mode symlink permission.
            result = subprocess.run(["cmd", "/c", "mklink", "/J", str(link), str(outside)],
                                    capture_output=True, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
        else:
            link.symlink_to(outside, target_is_directory=True)
        self.addCleanup(lambda: link.rmdir() if os.name == "nt" else link.unlink())
        data = copy.deepcopy(self.data)
        data["module"]["sources"] = ["linked/game.cpp"]
        with self.assertRaisesRegex(contract.ContractError, "symbolic link or junction"):
            self.load(data)

    def test_shader_roles_and_output_collisions(self):
        shader = dict(role="model.vertex", source="shaders/model.hlsl", stage="vertex",
                      entrypoint="vsMain", include_dirs=[])
        for key, value in (("role", "new.pass"), ("stage", "fragment"), ("entrypoint", "main")):
            with self.subTest(key=key), self.assertRaises(contract.ContractError):
                self.load({**self.data, "shaders": [{**shader, key: value}]})
        with self.assertRaisesRegex(contract.ContractError, "duplicate shader role"):
            self.load({**self.data, "shaders": [shader, shader]})
        for field, message in (("tests", "duplicate test name"), ("fonts", "duplicate font output")):
            with self.subTest(field=field), self.assertRaisesRegex(contract.ContractError, message):
                self.load({**self.data, field: self.data[field] * 2})
        data = copy.deepcopy(self.data)
        data["export"]["assets"].append("fonts/font.ttf")
        with self.assertRaisesRegex(contract.ContractError, "reserved generated namespaces"):
            self.load(data)
        data["export"]["assets"] = [self.data["scene"]]
        with self.assertRaisesRegex(contract.ContractError, "initial scene and input"):
            self.load(data)


class LockTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="Somnium verrou é ")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.engine = self.root / "Moteur été"
        self.internal = self.engine / "examples" / "test"
        fixture(self.internal)
        write(self.engine / "cmake/project/contract.json", {"version": contract.CONTRACT_VERSION})
        (self.engine / ".gitignore").write_text(".cache/\n", encoding="utf-8")
        self.git("init", "--quiet")
        self.git("add", ".")
        self.commit()
        self.external = self.root / "Projet extérieur"
        shutil.copytree(self.internal, self.external)

    def git(self, *args):
        result = subprocess.run(["git", "-c", "user.name=Contract test", "-c", "user.email=test@invalid",
                                 "-c", "commit.gpgsign=false", "-C", str(self.engine), *args],
                                capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.strip()

    def commit(self):
        self.git("commit", "--quiet", "-m", "test fixture")

    def project(self, root=None):
        return contract.load_project((root or self.external) / "project.json")

    def test_external_lock_uses_only_full_sha_and_contract(self):
        project = self.project()
        contract.upgrade_lock(project, self.engine)
        lock = contract.read_json(self.external / contract.LOCK_NAME)
        self.assertEqual(lock, dict(schema=1, contract=1, mode="commit", sha=self.git("rev-parse", "HEAD")))
        self.assertFalse(contract.verify_lock(project, self.engine).dirty)
        (self.engine / "next.txt").write_text("next\n", encoding="utf-8")
        self.git("add", ".")
        self.commit()
        provided = self.git("rev-parse", "HEAD")
        with self.assertRaisesRegex(contract.ContractError, f"expected {lock['sha']}, supplied {provided}"):
            contract.verify_lock(project, self.engine)
        self.assertEqual(contract.read_json(self.external / contract.LOCK_NAME), lock)
        contract.upgrade_lock(project, self.engine)
        self.assertEqual(contract.verify_lock(project, self.engine).sha, provided)

    def test_workspace_has_no_sha_and_copy_requires_explicit_upgrade(self):
        project = self.project(self.internal)
        contract.upgrade_lock(project, self.engine)
        self.assertEqual(contract.read_json(self.internal / contract.LOCK_NAME),
                         dict(schema=1, contract=1, mode="workspace"))
        self.assertTrue(contract.verify_lock(project, self.engine).dirty)
        self.git("add", ".")
        self.commit()
        shutil.copyfile(self.internal / contract.LOCK_NAME, self.external / contract.LOCK_NAME)
        with self.assertRaisesRegex(contract.ContractError, "workspace lock requires"):
            contract.verify_lock(self.project(), self.engine)
        contract.upgrade_lock(self.project(), self.engine)
        contract.verify_lock(self.project(), self.engine)

    def test_dirty_tracked_untracked_and_ignored(self):
        project = self.project()
        contract.upgrade_lock(project, self.engine)
        (self.engine / ".cache").mkdir()
        (self.engine / ".cache/local.txt").write_text("ignored", encoding="utf-8")
        self.assertFalse(contract.verify_lock(project, self.engine).dirty)
        for path in (self.engine / "new.txt", self.engine / ".gitignore"):
            before = path.read_bytes() if path.exists() else None
            path.write_text("changed", encoding="utf-8")
            with self.subTest(path=path), self.assertRaisesRegex(contract.ContractError, "clean engine checkout"):
                contract.verify_lock(project, self.engine)
            with self.assertRaisesRegex(contract.ContractError, "clean engine checkout"):
                contract.upgrade_lock(project, self.engine)
            if before is None:
                path.unlink()
            else:
                path.write_bytes(before)

    def test_bad_lock_and_contract_show_expected_and_provided(self):
        project = self.project()
        with self.assertRaisesRegex(contract.ContractError, contract.LOCK_NAME):
            contract.verify_lock(project, self.engine)
        contract.upgrade_lock(project, self.engine)
        path = self.external / contract.LOCK_NAME
        original = contract.read_json(path)
        for key, value in (("schema", 2), ("mode", "branch"), ("sha", "main"), ("contract", 2), ("contract", True)):
            write(path, {**original, key: value})
            with self.subTest(key=key, value=value), self.assertRaisesRegex(contract.ContractError, f"lock.{key}"):
                contract.verify_lock(project, self.engine)
        write(path, {**original, "contract": 9})
        with self.assertRaisesRegex(contract.ContractError, "expected 9, supplied engine has 1"):
            contract.verify_lock(project, self.engine)

    def test_failed_upgrade_keeps_previous_lock_and_leaves_no_temporary(self):
        project = self.project()
        contract.upgrade_lock(project, self.engine)
        path = self.external / contract.LOCK_NAME
        before = path.read_bytes()
        with patch.object(contract.os, "replace", side_effect=OSError("replacement denied")):
            with self.assertRaisesRegex(contract.ContractError, "atomic write failed"):
                contract.upgrade_lock(project, self.engine)
        self.assertEqual(path.read_bytes(), before)
        self.assertFalse(list(self.external.glob(f".{contract.LOCK_NAME}.*")))

    def test_command_reports_dirty_workspace_and_fails_missing_lock(self):
        command = [sys.executable, str(Path(contract.__file__).resolve()),
                   str(self.internal / "project.json"), "--engine", str(self.engine)]
        failed = subprocess.run(command, capture_output=True, text=True, check=False)
        self.assertEqual(failed.returncode, 1)
        self.assertIn(contract.LOCK_NAME, failed.stderr)
        self.assertNotIn("Traceback", failed.stderr)
        success = subprocess.run([*command, "--upgrade-lock"], capture_output=True, text=True, check=False)
        self.assertEqual(success.returncode, 0, success.stderr)
        checked = subprocess.run(command, capture_output=True, text=True, check=False)
        self.assertEqual(checked.returncode, 0, checked.stderr)
        self.assertTrue(json.loads(checked.stdout)["dirty"])
        self.assertIn("modified engine tree", checked.stderr)


if __name__ == "__main__":
    unittest.main()
