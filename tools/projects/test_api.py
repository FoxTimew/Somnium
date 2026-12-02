"""Prove include aliases and test-only dependencies cannot bypass the game API.
Fixtures use portable external project paths, including spaces and accents.
"""
from pathlib import Path
import tempfile
import unittest

import check_api
import contract
from test_contract import fixture

ENGINE = Path(__file__).resolve().parents[2]


class ApiTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='Somnium API été ')
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name) / 'Projet é'
        fixture(self.root)
        self.project = contract.load_project(self.root / 'project.json')

    def test_public_and_project_headers(self):
        (self.root / 'src/game.cpp').write_text('#include <somnium/scene/world.hpp>\n#include <game/state.hpp>\n')
        (self.root / 'include/game/state.hpp').write_text('#include <entt/entt.hpp>\n#include <string>\n')
        (self.root / 'tests/game.cpp').write_text('#include <doctest/doctest.h>\n')
        check_api.scan(self.project, ENGINE)

    def test_forbidden_headers_including_project_tests(self):
        for source in ['src/game.cpp', 'tests/game.cpp']:
            for name in ['SDL3/SDL_gpu.h', 'somnium/platform/window.hpp', 'somnium/gpu/device.hpp',
                         'somnium/renderer/draw_list.hpp', 'somnium/runtime/engine.hpp',
                         'imgui.h', 'spdlog/spdlog.h', 'somnium/audio/output.hpp']:
                with self.subTest(source=source, name=name):
                    path = self.root / source
                    path.write_text(f'#include <{name}>\n')
                    with self.assertRaisesRegex(contract.ContractError, 'outside the public game API'):
                        check_api.scan(self.project, ENGINE)
                    path.write_text('// reset\n')

    def test_recursive_alias_macro_and_framework_rejected(self):
        source = self.root / 'src/game.cpp'
        source.write_text('#include <game/state.hpp>\n')
        header = self.root / 'include/game/state.hpp'
        private = (ENGINE / 'engine/runtime/src/play_session.hpp').as_posix()
        header.write_text(f'#include "{private}"\n')
        with self.assertRaisesRegex(contract.ContractError, 'external include alias'):
            check_api.scan(self.project, ENGINE)
        header.write_text('#define SECRET "somnium/runtime/engine.hpp"\n#include SECRET\n')
        with self.assertRaisesRegex(contract.ContractError, 'nonliteral'):
            check_api.scan(self.project, ENGINE)
        header.write_text('#include <doctest/doctest.h>\n')
        with self.assertRaisesRegex(contract.ContractError, 'outside the public game API'):
            check_api.scan(self.project, ENGINE)

    def test_public_closure_never_reaches_private_modules(self):
        closure = check_api.engine_closure(ENGINE)
        self.assertTrue(closure)
        for path in closure:
            self.assertIn('include', path.parts)
            self.assertNotIn(path.relative_to(ENGINE / 'engine').parts[0],
                             {'platform', 'gpu', 'renderer', 'debug_ui', 'audio'})

    def test_compiler_depfiles_detect_forced_private_and_third_party_headers(self):
        build = self.root / '.somnium/build'
        packages = {name: self.root.parent / 'cache' / name for name in ['SDL', 'glm', 'doctest', 'imgui', 'spdlog']}
        source = self.root / 'src/game.cpp'
        for path in [ENGINE / 'engine/runtime/src/play_session.hpp',
                     ENGINE / 'engine/platform/include/somnium/platform/file_reader.hpp',
                     packages['SDL'] / 'include/SDL3/SDL.h', packages['imgui'] / 'imgui.h',
                     packages['spdlog'] / 'include/spdlog/spdlog.h', packages['doctest'] / 'doctest.h']:
            with self.subTest(path=path), self.assertRaises(contract.ContractError):
                check_api.verify_dependencies(self.project, ENGINE, build, {source: {path}}, packages)
        check_api.verify_dependencies(self.project, ENGINE, build,
            {source: {packages['glm'] / 'glm/glm.hpp'}, self.root / 'tests/game.cpp': {packages['doctest'] / 'doctest.h'}}, packages)


if __name__ == '__main__':
    unittest.main()
