"""Check manifest-to-host translation and isolated output ownership.
Only generated products may contain machine paths; source manifests stay intact.
"""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import configure
import contract
from test_contract import fixture


class ConfigureTests(unittest.TestCase):
    def test_script_test_uses_host_without_private_project_includes(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            data = fixture(root / 'project')
            (root / 'project/tests/scenario.py').write_text('# project assertions\n')
            data['tests'].append(dict(name='scenario', script='tests/scenario.py'))
            (root / 'project/project.json').write_text(json.dumps(data), encoding='utf-8')
            project = contract.load_project(root / 'project/project.json')
            with patch.object(configure, 'verify_lock', return_value=contract.EngineIdentity('a' * 40, 1, False)), \
                 patch.object(configure, 'scan'):
                configure.generate(project, root / 'engine', root / 'inputs.cmake', root / 'build', True)
            output = (root / 'inputs.cmake').read_text(encoding='utf-8')
            self.assertIn('set(P_TEST_1_SCRIPT ' + configure.quote(project.root / 'tests/scenario.py'), output)
            self.assertIn('set(P_TEST_1_SOURCES )', output)
            self.assertNotIn('engine/runtime/src', output)

    def test_descriptor_roots_modes_and_source_identity(self):
        with tempfile.TemporaryDirectory(prefix='Somnium configuration été ') as folder:
            root = Path(folder)
            fixture(root / 'Projet é')
            project = contract.load_project(root / 'Projet é/project.json')
            original = project.manifest.read_bytes()
            with patch.object(configure, 'verify_lock', return_value=contract.EngineIdentity('a' * 40, 1, False)), \
                 patch.object(configure, 'scan'):
                for iteration, isolated, development in [
                        (True, False, True), (False, False, False), (True, True, True),
                        (False, True, True), (False, True, False)]:
                    with self.subTest(iteration=iteration, isolated=isolated, development=development):
                        configure.generate(project, root / 'engine', root / 'inputs.cmake',
                                           root / 'build', iteration, isolated, development)
                        binary = root / 'build' / ('projects/balise/bin' if isolated else 'bin')
                        result = json.loads((binary / 'assets/project.json').read_text(encoding='utf-8'))
                        self.assertEqual(result['scene'], project.data['scene'])
                        self.assertEqual(result['data_roots'], [str(project.assets)] if development else [])
                        self.assertEqual(result['source_root'], str(project.assets) if iteration else '')
                        self.assertEqual(result['module_root'], str(binary / 'modules') if iteration else '')
                        self.assertIn(configure.quote(binary), (root / 'inputs.cmake').read_text(encoding='utf-8'))
                        self.assertEqual(project.manifest.read_bytes(), original)
                previous = (binary / 'assets/project.json').read_bytes()
                with self.assertRaisesRegex(contract.ContractError, 'DEVELOPMENT'):
                    configure.generate(project, root / 'engine', root / 'inputs.cmake',
                                       root / 'build', True, isolated, False)
                self.assertEqual((binary / 'assets/project.json').read_bytes(), previous)

    def test_cmake_literals_do_not_interpolate_project_values(self):
        value = 'a]===]b]=]${injected}'
        quoted = configure.quote(value)
        self.assertTrue(quoted.startswith('[==['))
        self.assertTrue(quoted.endswith(']==]'))
        self.assertIn(value, quoted)

    def test_only_game_source_edits_change_generation(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            fixture(root / 'project')
            project = contract.load_project(root / 'project/project.json')
            source = project.root / 'src/game.cpp'
            test = project.root / 'tests/game.cpp'
            with patch.object(configure, 'verify_lock', return_value=contract.EngineIdentity('a' * 40, 1, False)), \
                 patch.object(configure, 'scan', return_value={(source, False), (test, True)}):
                def generation():
                    configure.generate(project, root / 'engine', root / 'inputs.cmake', root / 'build', True)
                    return next(line for line in (root / 'inputs.cmake').read_text(encoding='utf-8').splitlines()
                                if line.startswith('set(P_GENERATION '))
                first = generation()
                test.write_text('// test-only change\n')
                self.assertEqual(generation(), first)
                source.write_text('// new gameplay generation\n')
                self.assertNotEqual(generation(), first)


if __name__ == '__main__':
    unittest.main()
