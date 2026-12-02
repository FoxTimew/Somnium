"""Exercise the generated graph guard against project-source contamination.
A project target cannot be hidden behind a harmless-looking target name.
"""
import json
from pathlib import Path
import tempfile
import unittest

from check_engine_only import validate


class GraphTests(unittest.TestCase):
    def test_project_input_is_rejected_by_resolved_path(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary).resolve()
            build = root / 'build'
            reply = build / '.cmake/api/v1/reply'
            reply.mkdir(parents=True)
            (reply / 'index-1.json').write_text(json.dumps({
                'reply': {'codemodel-v2': {'jsonFile': 'model.json'}}}))
            (reply / 'model.json').write_text(json.dumps({'configurations': [{'targets': [
                {'name': 'somnium_runtime', 'jsonFile': 'runtime.json'},
                {'name': 'somnium_fixture_module_game', 'jsonFile': 'fixture.json'}]}]}))
            (reply / 'runtime.json').write_text(json.dumps({'sources': [{'path': 'engine/runtime/src/engine.cpp'}]}))
            fixture = reply / 'fixture.json'
            fixture.write_text(json.dumps({'sources': [{'path': 'tools/testing/game_module_fixture.cpp'}]}))
            validate(build, root)
            for name in ['game', 'sandbox', 'examples', 'assets']:
                for path in [f'{name}/hidden.cpp', str(root / name / 'hidden.cpp')]:
                    with self.subTest(path=path):
                        fixture.write_text(json.dumps({'sources': [{'path': path}]}))
                        with self.assertRaisesRegex(ValueError, 'depends on project input'):
                            validate(build, root)


if __name__ == '__main__':
    unittest.main()
