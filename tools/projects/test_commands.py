"""Check IDE preset ownership, build identity and subprocess argument boundaries.
Tool discovery is substituted; the manifest/lock validator has real Git tests.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import contract
from prove_copy import prepare_copy
import somnium
from test_contract import fixture, write


class ExecutableTests(unittest.TestCase):
    @unittest.skipIf(os.name == 'nt', 'POSIX executable aliases; native C++ build covers Windows')
    def test_driver_dispatch_keeps_the_requested_alias(self):
        with tempfile.TemporaryDirectory(prefix='Somnium driver été ') as folder:
            root = Path(folder)
            driver, alias = root / 'driver', root / 'driver++'
            driver.write_text('#!/bin/sh\ncase "$0" in *++) printf CXX;; *) printf C;; esac\n', encoding='utf-8')
            driver.chmod(0o755)
            alias.symlink_to(driver)
            selected = somnium.executable(alias)
            result = subprocess.run([selected], capture_output=True, text=True, check=True)
            self.assertEqual(result.stdout, 'CXX')
            self.assertTrue(Path(selected).is_absolute())


class CommandTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='Somnium commandes été ')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.engine = self.root / 'Moteur été'
        self.project_root = self.root / 'Jeu séparé'
        fixture(self.project_root)
        self.project = contract.load_project(self.project_root / 'project.json')
        write(self.engine / 'CMakePresets.json', dict(configurePresets=[
            dict(name='base', cacheVariables=dict(SOMNIUM_ENABLE_DEBUG_UI='ON', BUILD_TESTING='ON')),
            dict(name='iteration', inherits='base', cacheVariables=dict(CMAKE_BUILD_TYPE='Debug', SOMNIUM_ENABLE_ITERATION='ON')),
            dict(name='shipping', inherits='base', cacheVariables=dict(CMAKE_BUILD_TYPE='Release', SOMNIUM_ENABLE_DEBUG_UI='OFF'))]))
        write(self.engine / 'tools/ci/toolchain.json', dict(cmake='3.31.6', ninja='1.12.1'))
        self.args = argparse.Namespace(cmake='cmake', ninja='ninja', cxx_compiler='c++',
            c_compiler='cc', shadercross=str(self.root / 'Outils été/shadercross'), preset='iteration',
            compiler_launcher=None)
        self.identity = contract.EngineIdentity('a' * 40, 1, False)
        for name, result in [('verify_lock', self.identity), ('scan', set()),
                             ('version', 'tool 1.0'), ('executable', None)]:
            mock = patch.object(somnium, name, return_value=result).start()
            self.addCleanup(patch.stopall)
            if name == 'executable':
                mock.side_effect = lambda value: str(self.root / 'Outils été' / value)

    def test_presets_are_local_and_include_both_modes(self):
        _, directory = somnium.prepare(self.project, self.engine, self.args)
        data = contract.read_json(self.project_root / 'CMakeUserPresets.json')
        self.assertTrue(directory.is_relative_to(self.project_root / '.somnium/build'))
        self.assertEqual(directory.name, 'iteration')
        presets = {item['name']: item for item in data['configurePresets']}
        self.assertEqual(set(presets), {'iteration', 'shipping'})
        for name, item in presets.items():
            self.assertEqual(item['cacheVariables']['Somnium_DIR'], str(self.engine / 'cmake/project'))
            self.assertEqual(item['cacheVariables']['SOMNIUM_BUILD_EXAMPLES'], 'OFF')
            self.assertEqual(item['cacheVariables']['SOMNIUM_PROJECT_TESTING'], 'ON')
        self.assertEqual(presets['shipping']['cacheVariables']['SOMNIUM_ENABLE_DEBUG_UI'], 'OFF')
        self.assertNotIn(str(self.engine), self.project.manifest.read_text(encoding='utf-8'))

    def test_tool_or_engine_change_selects_a_different_build(self):
        _, first = somnium.prepare(self.project, self.engine, self.args)
        _, same = somnium.prepare(self.project, self.engine, self.args)
        self.assertEqual(first, same)
        with patch.object(somnium, 'version', return_value='tool 2.0'):
            _, changed_tool = somnium.prepare(self.project, self.engine, self.args)
        with patch.object(somnium, 'verify_lock', return_value=contract.EngineIdentity('b' * 40, 1, False)):
            _, changed_engine = somnium.prepare(self.project, self.engine, self.args)
        self.assertEqual(len({first, changed_tool, changed_engine}), 3)

    def test_existing_user_presets_are_never_overwritten(self):
        path = self.project_root / 'CMakeUserPresets.json'
        original = '{"version":6,"configurePresets":[]}\n'
        path.write_text(original, encoding='utf-8')
        with self.assertRaisesRegex(contract.ContractError, 'not owned by Somnium'):
            somnium.prepare(self.project, self.engine, self.args)
        self.assertEqual(path.read_text(encoding='utf-8'), original)

    def test_launch_arguments_remain_separate_without_a_shell(self):
        command = [self.root / 'Outils été/host', '--project', self.project.manifest, '--capture-output', 'sortie été/image']
        with patch.object(somnium.subprocess, 'run') as run:
            somnium.invoke(command, self.project_root)
        run.assert_called_once_with(list(map(str, command)), cwd=self.project_root, check=True)


class CopyProofTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='Somnium copie été ')
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        self.source, self.copy = root / 'source', root / 'Projet copié été'
        self.source.mkdir()
        (self.source / 'game.cpp').write_text('original', encoding='utf-8')
        write(self.source / 'somnium.lock.json', dict(mode='workspace'))

    def test_fresh_copy_and_resume_preserve_sources_and_upgraded_lock(self):
        write(self.source / '.somnium/local.json', dict(local=True))
        write(self.source / 'CMakeUserPresets.json', dict(local=True))
        prepare_copy(self.source, self.copy, 'a' * 40)
        self.assertTrue((self.copy / '.somnium/copy-proof.json').is_file())
        self.assertFalse((self.copy / '.somnium/local.json').exists())
        self.assertFalse((self.copy / 'CMakeUserPresets.json').exists())
        lock = self.copy / 'somnium.lock.json'
        write(lock, dict(mode='commit', sha='a' * 40))
        before = (self.copy / 'game.cpp').stat().st_mtime_ns
        prepare_copy(self.source, self.copy, 'a' * 40)
        self.assertEqual((self.copy / 'game.cpp').read_text(encoding='utf-8'), 'original')
        self.assertEqual((self.copy / 'game.cpp').stat().st_mtime_ns, before)
        self.assertEqual(contract.read_json(lock)['mode'], 'commit')
        self.assertEqual(contract.read_json(self.source / 'somnium.lock.json')['mode'], 'workspace')

    def test_edited_copy_is_rejected_without_overwrite(self):
        prepare_copy(self.source, self.copy, 'a' * 40)
        path = self.copy / 'game.cpp'
        path.write_text('edited', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'edited source'):
            prepare_copy(self.source, self.copy, 'a' * 40)
        self.assertEqual(path.read_text(encoding='utf-8'), 'edited')

    def test_foreign_directory_is_preserved(self):
        self.copy.mkdir()
        path = self.copy / 'personal.txt'
        path.write_text('keep', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'unrelated or obsolete'):
            prepare_copy(self.source, self.copy, 'a' * 40)
        self.assertEqual(path.read_text(encoding='utf-8'), 'keep')
        self.assertFalse((self.copy / 'game.cpp').exists())

    def test_copy_from_a_different_engine_revision_is_rejected(self):
        prepare_copy(self.source, self.copy, 'a' * 40)
        with self.assertRaisesRegex(ValueError, 'unrelated or obsolete'):
            prepare_copy(self.source, self.copy, 'b' * 40)


if __name__ == '__main__':
    unittest.main()
