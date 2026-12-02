"""Reject omissions of this project's interface, objectives and level resources.
The engine's shipping guard has its own independent negative tests.
"""
import json
from pathlib import Path
import unittest
from shipping import validate


class ShippingRules(unittest.TestCase):
    def test_sources_codecs_and_level_are_all_required(self):
        commands = [dict(file='/project/src/' + name) for name in ['interface.cpp',
            'interface_codec.cpp', 'objectives.cpp', 'objective_codecs.cpp', 'sound_cue.cpp']]
        markers = [b'game.GameSession', b'Explorez la cour', b'game.KeyPickup',
                   b'game.LockedDoor', b'game.ExitTrigger']
        binary = b' '.join(markers)
        manifest = Path(__file__).resolve().parents[1] / 'assets/playable_manifest.json'
        installed = ['bin/assets/' + name for name in json.loads(manifest.read_text(encoding='utf-8'))['files']]
        validate(commands, binary, installed)
        for index in range(len(commands)):
            with self.assertRaisesRegex(ValueError, 'source'):
                validate(commands[:index] + commands[index + 1:], binary, installed)
        for marker in markers:
            with self.assertRaisesRegex(ValueError, 'interface/codec'):
                validate(commands, binary.replace(marker, b''), installed)
        for index in range(len(installed)):
            with self.assertRaisesRegex(ValueError, 'level data'):
                validate(commands, binary, installed[:index] + installed[index + 1:])


if __name__ == '__main__':
    unittest.main()
