"""Assert courtyard integration behavior through the engine's generic CPU host.
Only disposable asset copies are edited; historical input recordings are read unchanged.
"""
import argparse
import copy
import json
import math
from pathlib import Path
import shutil
import struct
import subprocess


def entities(sample):
    return {entry['id']: entry for entry in sample['canonical']['entities']}


def component(sample, identity, name):
    return entities(sample)[identity]['components'][name]['data']


def state(sample):
    return sample['canonical'], sample['temporal']


def initial(sample):
    assert state(sample) == (sample['initial']['canonical'], sample['initial']['temporal'])
    assert sample['simulation_tick'] == 0


class Proof:
    def __init__(self, args):
        self.args = args
        self.assets = args.output / 'Assets été'
        self.assets.mkdir(parents=True, exist_ok=True)
        shutil.copytree(args.assets, self.assets, dirs_exist_ok=True)

    def run(self, name, spec):
        source, output = self.args.output / (name + '.json'), self.args.output / (name + '-report.json')
        source.write_text(json.dumps(spec, ensure_ascii=False), encoding='utf-8')
        subprocess.run(list(map(str, [self.args.host, self.args.products, self.assets, source, output])), check=True)
        result = json.loads(output.read_text(encoding='utf-8'))
        assert result['allocations'] == 0, name
        return result, {sample['step']: sample for sample in result['samples']}

    def replay(self, name, events):
        path = 'cpu-' + name + '.json'
        (self.assets / path).write_text(json.dumps(dict(version=2, events=events)), encoding='utf-8')
        return path

    def session(self, name, events, steps, samples, *, extent=(960, 540), scene='scenes/title.json',
                mapping='input/title.json', restore=()):
        return self.run(name, dict(schema=1, scene=scene, input=mapping,
                                  replay=self.replay(name, events), steps=steps, samples=samples,
                                  extent=list(extent), measure=[], restore=list(restore)))

    def interface(self):
        def key(step, name, down=True):
            return dict(step=step, kind='key', control=name, down=down)

        def pointer(step, x, y, width=960, height=540):
            return dict(step=step, kind='pointer', x=x, y=y, width=width, height=height, present=True)

        def click(step, down):
            return dict(step=step, kind='mouseButton', control='Left', down=down)

        _, samples = self.session('confirmation-boundary', [key(0, 'W'), key(0, 'Return')], 2, [0, 1])
        original = json.loads((self.assets / 'scenes/title.json').read_text(encoding='utf-8'))
        initial_scene = dict(canonical=original)
        start = component(initial_scene, 'character', 'somnium.Transform')['position']
        assert component(samples[0], 'game-session', 'game.GameSession')['screen'] == 'playing'
        assert component(samples[0], 'character', 'somnium.Transform')['position'] == start
        end = component(samples[1], 'character', 'somnium.Transform')['position']
        assert math.isclose(math.dist(start, end), .05, rel_tol=1e-4)
        assert samples[0]['quads'] > 25

        result, samples = self.session('held-click-snapshot', [
            pointer(0, 640, 440, 1280, 720), click(0, True), click(1, False)],
            2, [0, 1], extent=(1280, 720), restore=[1])
        assert component(samples[0], 'game-session', 'game.GameSession')['controls']['armed'] == 1
        assert result['restored'] == [1]
        assert component(samples[1], 'game-session', 'game.GameSession')['screen'] == 'playing'

        _, samples = self.session('focus-and-gamepad', [
            pointer(0, 480, 350), click(0, True), dict(step=1, kind='focusLost'), click(1, False),
            dict(step=2, kind='gamepadConnected', device=1),
            dict(step=2, kind='gamepadButton', device=1, control='South', down=True)], 3, [0, 1, 2])
        assert component(samples[0], 'game-session', 'game.GameSession')['controls']['armed'] == 1
        assert component(samples[1], 'game-session', 'game.GameSession')['controls']['armed'] == 0
        assert component(samples[1], 'game-session', 'game.GameSession')['screen'] == 'title'
        assert component(samples[2], 'game-session', 'game.GameSession')['screen'] == 'playing'

        # Read only clip names from this project's authored GLB; sampling stays in the engine.
        mesh = component(initial_scene, 'character-visual', 'somnium.MeshRenderer')['model']
        raw = (self.assets / mesh).read_bytes()
        size, kind = struct.unpack_from('<II', raw, 12)
        assert raw[:4] == b'glTF' and kind == 0x4E4F534A
        clips = {entry['name']: index for index, entry in enumerate(json.loads(raw[20:20+size])['animations'])}
        frozen_scene = copy.deepcopy(original)
        animation = component(dict(canonical=frozen_scene), 'character-visual', 'somnium.AnimationPlayer')
        animation.update(clip=clips['idle'], targetClip=clips['walk'], targetTime=.3, fade=.2, fadeDuration=.2)
        (self.assets / 'cpu-frozen.json').write_text(json.dumps(frozen_scene), encoding='utf-8')
        _, samples = self.session('paused-completed-fade', [key(120, 'Return')], 122,
                                  [0, 119, 120, 121], scene='cpu-frozen.json')
        assert samples[0]['paused'] and state(samples[0]) == state(samples[119])
        assert samples[0]['simulation_tick'] == samples[119]['simulation_tick'] == 0
        player = component(samples[0], 'character-visual', 'somnium.AnimationPlayer')
        assert player['targetClip'] == clips['walk'] and player['fade'] == .2
        assert samples[121]['simulation_tick'] == 1
        player = component(samples[121], 'character-visual', 'somnium.AnimationPlayer')
        assert player['clip'] == clips['walk'] and player['targetClip'] == clips['idle']

        events = json.loads((self.assets / 'replays/playable-keyboard.json').read_text())['events']
        events = [event for event in events if event['step'] <= 552]
        events += [key(553, 'Down'), key(554, 'Down', False), key(555, 'Return'), key(556, 'Return', False)]
        _, samples = self.session('pause-restart', events, 557, [551, 555], scene='scenes/playable.json',
                                  mapping='input/playable.json')
        assert component(samples[551], 'game-session', 'game.GameSession')['keyOwned']
        assert component(samples[551], 'game-session', 'game.GameSession')['screen'] == 'paused'
        initial(samples[555])

        for key_owned, opened in [(False, False), (True, False), (True, True)]:
            scene = json.loads((self.assets / 'scenes/playable.json').read_text(encoding='utf-8'))
            sample = dict(canonical=scene)
            component(sample, 'character', 'somnium.Transform')['position'] = [5, 0, -6.5]
            component(sample, 'game-session', 'game.GameSession').update(screen='playing', keyOwned=key_owned)
            if key_owned:
                component(sample, 'key', 'game.KeyPickup').update(visual='', collected=True)
                scene['entities'] = [entry for entry in scene['entities'] if entry['id'] != 'key-visual']
            if opened:
                component(sample, 'door-east', 'game.Door').update(state='open', progress=1)
            name = f'exit-{key_owned}-{opened}'
            (self.assets / (name + '.json')).write_text(json.dumps(scene), encoding='utf-8')
            _, samples = self.session(name, [], 2, [1], scene=name + '.json', mapping='input/playable.json')
            assert component(samples[1], 'game-session', 'game.GameSession')['screen'] == \
                ('finished' if opened else 'playing')

        result, _ = self.run('steady-audio-allocation', dict(
            schema=1, scene='scenes/courtyard.json', input='input/courtyard.json',
            replay=self.replay('steady-audio', [key(0, 'D')]), steps=136, extent=[1280, 720],
            samples=[], measure=[[8, 135]]))
        assert any(event['emitter'] == 'character' and event['spatial'] for event in result['audio'])

    def playable(self):
        labels = ['SOMNIUM', 'Jouer', 'Quitter', 'Porte verrouillée : trouvez la clé',
                  'E / A : ramasser la clé', 'Clé : acquise', 'Pause', 'Reprendre',
                  'Recommencer', 'Titre', 'E / A : déverrouiller la porte',
                  'Sortie atteinte', 'Rejouer', 'Temps : ']
        steps = sorted(set([0, 5, 205, 210, 255, 535, 540, 551, 666, 895,
                            1080, 1085, 1090, 1101, 1105, 1116] + list(range(552, 664))))
        for width, height in [(1280, 720), (1920, 1080)]:
            for control in ['keyboard', 'gamepad']:
                result, samples = self.run(f'playable-{control}-{width}', dict(
                    schema=1, scene='scenes/playable.json', input='input/playable.json',
                    replay=f'replays/playable-{control}.json', steps=1122,
                    extent=[width, height], samples=steps, measure=[[20, 1079]],
                    labels=[dict(font='fonts/noto/font.json', text=text) for text in labels]))
                def session(step):
                    return component(samples[step], 'game-session', 'game.GameSession')

                def contains(step, *texts):
                    assert all(samples[step]['labels'][text] for text in texts), (step, texts)

                assert session(0)['screen'] == 'title'
                contains(0, 'SOMNIUM', 'Jouer', 'Quitter')
                initial(samples[5])
                for step in (205, 210):
                    assert component(samples[step], 'door-east', 'game.Door')['state'] == 'closed'
                    assert not session(step)['keyOwned']
                    contains(step, labels[3])
                assert math.isclose(component(samples[255], 'character', 'somnium.Transform')['position'][2],
                                    -1.5, abs_tol=1e-5)
                contains(535, labels[4])
                assert session(540)['keyOwned']
                assert component(samples[540], 'key', 'game.KeyPickup')['collected']
                assert 'key-visual' not in entities(samples[540])
                contains(540, 'Clé : acquise')
                assert session(551)['screen'] == 'paused'
                contains(551, 'Pause', 'Reprendre', 'Recommencer', 'Titre')
                for step in range(552, 664):
                    assert state(samples[step]) == state(samples[551]), step
                    assert samples[step]['simulation_tick'] == samples[551]['simulation_tick']
                assert session(666)['screen'] == 'playing'
                contains(895, labels[10])
                assert session(1080)['screen'] == 'finished'
                assert component(samples[1080], 'door-east', 'game.Door')['state'] == 'open'
                assert session(1080)['keyOwned']
                contains(1080, 'Sortie atteinte', 'Rejouer', 'Temps : ')
                assert session(1080)['elapsedSteps'] == samples[1080]['simulation_tick'] == 922
                assert session(1085)['elapsedSteps'] == 922
                for step in (1090, 1105):
                    initial(samples[step])
                for step in (1101, 1116):
                    assert session(step)['screen'] == 'title' and not session(step)['keyOwned']
                    assert 'key-visual' in entities(samples[step])
                    contains(step, 'Jouer')
                assert result['quit']
                refused = [event for event in result['audio'] if event['step'] == 210]
                assert any(event['ordinal'] == 2 and event['interface'] for event in refused)
                assert all(not event['spatial'] for event in refused)
                pickups = [event for event in result['audio'] if event['step'] == 540 and event['emitter'] == 'key']
                assert len(pickups) == 1 and pickups[0]['spatial'] and not pickups[0]['interface']
                paused = [event for event in result['audio'] if 545 <= event['step'] < 665]
                assert all(event['interface'] for event in paused)
                assert any(event['ordinal'] == 0 for event in paused)

    def edit(self, name, commands, steps, samples, replay='', *, scene='scenes/courtyard.json',
             mapping='input/courtyard.json'):
        # Every proof starts with the authored scene, independent of previous Save commands.
        shutil.copyfile(self.args.assets / scene, self.assets / scene)
        return self.run(name, dict(schema=1, scene=scene, input=mapping,
                                  replay=replay, steps=steps, extent=[1280, 720], samples=samples,
                                  measure=[], editor=commands))

    def editor(self):
        commands = [dict(step=index, command=dict(op=op, **fields)) for index, op, fields in [
            (1, 'duplicate', dict(id='door-west')), (2, 'undo', {}), (3, 'redo', {}),
            (4, 'save', {}), (5, 'reload', dict(discard=False))]]
        result, samples = self.edit('duplicate-door', commands, 6, list(range(6)))
        duplicated = result['commands'][0]['selected']
        before, after = entities(samples[0]), entities(samples[1])
        assert len(after) == len(before) + 3 and duplicated not in before
        original_pivot = component(samples[0], 'door-west', 'game.Door')['pivot']
        pivot = component(samples[1], duplicated, 'game.Door')['pivot']
        assert pivot != original_pivot
        assert component(samples[1], pivot, 'somnium.Hierarchy')['parent'] == duplicated
        children = [entry for entry in after.values()
                    if entry['components']['somnium.Hierarchy']['data']['parent'] == pivot]
        assert len(children) == 1 and 'somnium.MeshRenderer' in children[0]['components']
        assert component(samples[1], duplicated, 'somnium.Hierarchy')['parent'] == \
            component(samples[0], 'door-west', 'somnium.Hierarchy')['parent']
        assert state(samples[2]) == state(samples[0]) and not samples[2]['editor']['dirty']
        assert state(samples[3]) == state(samples[1]) == state(samples[4]) == state(samples[5])
        assert not samples[4]['editor']['dirty'] and not samples[5]['editor']['dirty']

        character = copy.deepcopy(component(samples[0], 'character', 'game.Character'))
        character['walkReferenceSpeed'] = 1.25
        commands = [dict(step=1, command=dict(op='set', id='character', component='game.Character', data=character)),
                    *[dict(step=index, command=dict(op=op, **fields)) for index, op, fields in [
                        (2, 'save', {}), (3, 'undo', {}), (4, 'redo', {}), (5, 'reload', dict(discard=False))]]]
        _, samples = self.edit('walk-speed', commands, 6, list(range(6)))
        assert component(samples[0], 'character', 'game.Character')['walkReferenceSpeed'] == 3
        assert component(samples[1], 'character', 'game.Character')['walkReferenceSpeed'] == 1.25
        assert samples[1]['editor']['dirty'] and not samples[2]['editor']['dirty']
        assert state(samples[3]) == state(samples[0]) and samples[3]['editor']['dirty']
        assert state(samples[4]) == state(samples[2]) == state(samples[5])
        assert not samples[4]['editor']['dirty'] and not samples[5]['editor']['dirty']

        commands = [dict(step=1, command=dict(op='remove', id='character', component='game.Character')),
                    dict(step=2, command=dict(op='play'), expect_error=True),
                    dict(step=3, command=dict(op='undo')),
                    dict(step=4, command=dict(op='remove', id='camera', component='game.FollowCamera')),
                    dict(step=5, command=dict(op='play'), expect_error=True)]
        _, samples = self.edit('failed-start', commands, 6, list(range(6)))
        for before, after in [(1, 2), (4, 5)]:
            assert state(samples[before]) == state(samples[after])
            assert not samples[after]['editor']['playing']
        assert state(samples[0]) == state(samples[3])

        character = copy.deepcopy(component(samples[0], 'character', 'game.Character'))
        character['speed'] = 4
        moving = self.replay('edit-move', [dict(step=20, kind='key', control='D', down=True)])
        commands = [dict(step=1, command=dict(op='set', id='character', component='game.Character', data=character)),
                    dict(step=20, command=dict(op='play')),
                    *[dict(step=30, command=dict(op=op), expect_error=True) for op in ('save', 'undo', 'redo')],
                    dict(step=30, command=dict(op='stop')),
                    dict(step=31, command=dict(op='save')),
                    dict(step=32, command=dict(op='save')),
                    dict(step=33, command=dict(op='reload', discard=False))]
        _, samples = self.edit('edit-save-play-stop', commands, 34, [0, 1, 29, 30, 31, 32, 33], moving)
        assert state(samples[29]) != state(samples[1])
        assert component(samples[29], 'character-visual', 'somnium.AnimationPlayer')['time'] > 0
        assert state(samples[30]) == state(samples[1])
        assert samples[30]['editor']['dirty'] and samples[30]['editor']['undo'] == 1
        for step in (31, 32, 33):
            assert state(samples[step]) == state(samples[1])
            assert not samples[step]['editor']['dirty']
        saved = json.loads((self.assets / 'scenes/courtyard.json').read_text(encoding='utf-8'))
        assert saved == samples[1]['canonical']

        playable = dict(canonical=json.loads((self.args.assets / 'scenes/playable.json').read_text(encoding='utf-8')))
        session = copy.deepcopy(component(playable, 'game-session', 'game.GameSession'))
        session.update(screen='paused', elapsedSteps=123)
        session['navigationSound']['gain'] = .25
        commands = [dict(step=1, command=dict(op='set', id='game-session', component='game.GameSession', data=session)),
                    dict(step=2, command=dict(op='play')), dict(step=5, command=dict(op='stop')),
                    dict(step=6, command=dict(op='save')), dict(step=7, command=dict(op='reload', discard=False)),
                    dict(step=8, command=dict(op='set', id='game-session', component='game.GameSession',
                                              data=component(playable, 'game-session', 'game.GameSession'))),
                    dict(step=9, command=dict(op='undo'))]
        _, samples = self.edit('editable-session', commands, 10, [0, 1, 4, 5, 6, 7, 8, 9],
                               scene='scenes/playable.json', mapping='input/playable.json')
        for step in (5, 6, 7, 9):
            assert state(samples[step]) == state(samples[1])
            assert component(samples[step], 'game-session', 'game.GameSession')['elapsedSteps'] == 123
        assert component(samples[8], 'game-session', 'game.GameSession')['screen'] == 'title'

        events = [dict(step=1, kind='key', control='D', down=True)]
        (self.assets / 'cpu-move.json').write_text(json.dumps(dict(version=1, events=events)), encoding='utf-8')
        commands = [dict(step=0, command=dict(op='stop'), expect_error=True)]
        samples_at = [0]
        for cycle in range(100):
            start = cycle * 10 + 1
            commands += [dict(step=start, command=dict(op='play')),
                         dict(step=start, command=dict(op='play'), expect_error=True),
                         dict(step=start+3, command=dict(op='stop'))]
            samples_at += [start+2, start+3]
        _, samples = self.edit('play-stop-cycles', commands, 1001, samples_at, 'cpu-move.json')
        for cycle in range(100):
            start = cycle * 10 + 1
            assert state(samples[start+2]) != state(samples[0])
            assert state(samples[start+3]) == state(samples[0])
            assert not samples[start+3]['editor']['playing']

        shutil.copyfile(self.args.assets / 'scenes/courtyard.json', self.assets / 'scenes/courtyard.json')
        result, _ = self.run('snapshot-benchmark', dict(
            schema=1, scene='scenes/courtyard.json', input='input/courtyard.json', replay='',
            steps=1, extent=[1280, 720], samples=[], measure=[], editor=[], benchmark=True))
        assert result['benchmark']['samples'] == 200 and result['benchmark']['undo_memory_budget_met']

    def modules(self):
        shutil.copytree(self.args.assets, self.assets, dirs_exist_ok=True)
        def exchanges(*entries):
            return dict(root=str(self.args.modules.resolve()), exchanges=[
                dict(step=step, publication=name + '.json', expect_error=failed)
                for step, name, failed in entries])

        result, samples = self.run('module-progression', dict(
            schema=1, scene='scenes/courtyard.json', input='input/courtyard.json',
            replay='replays/courtyard.json', steps=402, extent=[1280, 720], measure=[],
            samples=[0, 299, 300, 339, 340, 341, 342, 400, 401],
            modules=exchanges((300, 'v2', False), (342, 'v2', False),
                              (343, 'bad_abi', True), (344, 'bad_start', True),
                              (345, 'bad_codec', True), (346, 'bad_asset', True))))
        assert 0 < component(samples[299], 'door-west', 'game.Door')['progress'] < 1
        assert component(samples[339], 'door-west', 'game.Door')['state'] == 'open'
        first = result['exchanges'][0]
        storage = lambda entries: next(value for value in entries if value['codec'] == 'game.Character')
        assert storage(first['before'])['size'] != storage(first['after'])['size']
        assert storage(first['before'])['type'] != storage(first['after'])['type']
        assert all(exchange['error'] for exchange in result['exchanges'][2:])
        position = lambda step: component(samples[step], 'character', 'somnium.Transform')['position']
        assert math.isclose(math.dist(position(339), position(340)), .1, abs_tol=2e-5)
        player = component(samples[341], 'character-visual', 'somnium.AnimationPlayer')
        assert 0 < player['fade'] < player['fadeDuration']
        assert position(400) == position(401)

        events = [dict(step=0, kind='pointer', x=480, y=350, width=960, height=540, present=True),
                  *[dict(step=step, kind='mouseButton', control='Left', down=down)
                    for step, down in [(0, True), (1, False), (2, True), (3, False)]]]
        result, samples = self.run('module-held-click', dict(
            schema=1, scene='scenes/title.json', input='input/title.json',
            replay=self.replay('module-click', events), steps=4, samples=[0, 1, 3],
            extent=[960, 540], measure=[], modules=exchanges((1, 'v2', False))))
        assert component(samples[0], 'game-session', 'game.GameSession')['controls']['armed'] == 1
        assert component(samples[1], 'game-session', 'game.GameSession')['controls']['armed'] == 0
        assert component(samples[1], 'game-session', 'game.GameSession')['screen'] == 'title'
        assert component(samples[3], 'game-session', 'game.GameSession')['screen'] == 'playing'
        assert result['exchanges'][0]['success']

        result, samples = self.run('module-paused-progress', dict(
            schema=1, scene='scenes/playable.json', input='input/playable.json',
            replay='replays/playable-keyboard.json', steps=556, samples=[551, 555],
            extent=[1280, 720], measure=[], modules=exchanges((554, 'v2', False))))
        assert state(samples[551]) == state(samples[555])
        assert component(samples[555], 'game-session', 'game.GameSession')['keyOwned']
        assert 'key-visual' not in entities(samples[555])
        assert samples[555]['paused'] and result['exchanges'][0]['success']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('host', 'assets', 'products', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--iteration', choices=['ON', 'OFF'], required=True)
    parser.add_argument('--modules', type=Path)
    args = parser.parse_args()
    proof = Proof(args)
    proof.playable()
    proof.interface()
    if args.iteration == 'ON':
        proof.editor()
        if args.modules:
            proof.modules()
    print('Courtyard project CPU scenarios: validated')


if __name__ == '__main__':
    main()
