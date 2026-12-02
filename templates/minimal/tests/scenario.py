"""Prove this project's behavior through the engine's CPU host, without private headers.
Only copies in the test output directory are edited; source assets remain unchanged.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('host', 'assets', 'products', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--iteration', choices=['ON', 'OFF'], required=True)
    parser.add_argument('--modules', type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    assets = args.output / 'Assets été'
    shutil.copytree(args.assets, assets, dirs_exist_ok=True)
    (assets / 'test-replay.json').write_text(json.dumps(dict(version=1, events=[
        dict(step=1, kind='key', control='Space', down=True),
        dict(step=2, kind='key', control='Space', down=False),
        dict(step=10, kind='key', control='Space', down=True),
        dict(step=11, kind='key', control='Space', down=False),
    ])), encoding='utf-8')
    base = dict(schema=1, scene='scenes/beacon.json', input='input/beacon.json',
                replay='test-replay.json', steps=30, extent=[1280, 720],
                samples=[0, 1, 9, 10, 29], measure=[[2, 29]], restore=[7])

    def run(name, scenario):
        source, report = args.output / (name + '.json'), args.output / (name + '-report.json')
        source.write_text(json.dumps(scenario), encoding='utf-8')
        subprocess.run(list(map(str, [args.host, args.products, assets, source, report])), check=True)
        return json.loads(report.read_text(encoding='utf-8'))

    def pulse(sample):
        return next(entity for entity in sample['canonical']['entities'] if entity['id'] == 'beacon')['components']['balise.Pulse']['data']

    report = run('pulse', base)
    samples = {sample['step']: sample for sample in report['samples']}
    assert pulse(samples[0])['active']
    assert not pulse(samples[1])['active']
    assert pulse(samples[1])['elapsed'] == pulse(samples[9])['elapsed']
    assert pulse(samples[10])['active']
    assert pulse(samples[29])['elapsed'] > pulse(samples[10])['elapsed']
    assert all(sample['quads'] == 1 for sample in samples.values())
    assert report['allocations'] == 0
    assert report['audio'] == []
    assert report['restored'] == [7]
    if args.iteration == 'ON':
        assert args.modules, 'iteration tests require their built module publication'
        exchanging = dict(base, replay='', steps=2, samples=[0, 1], measure=[],
                          modules=dict(root=str(args.modules.resolve()), exchanges=[
                              dict(step=1, publication='game.json', expect_error=False)]))
        exchanging.pop('restore')
        exchanged = run('module', exchanging)
        assert exchanged['exchanges'][0]['success']
    for field, value in [('measure', [[8, 2]]), ('samples', [30]),
                         ('extent', [0, 720]), ('editor', [dict(step=30, command={})])]:
        invalid = args.output / 'invalid.json'
        invalid.write_text(json.dumps(dict(base, **{field: value})), encoding='utf-8')
        failed = subprocess.run(list(map(str, [args.host, args.products, assets, invalid,
                                               args.output / 'invalid-report.json'])),
                                capture_output=True, encoding='utf-8')
        assert failed.returncode == 1, failed.stderr
        assert 'Invalid CPU scenario' in failed.stderr, failed.stderr
    if args.iteration == 'ON':
        edited = dict(period=3, amplitude=.25, elapsed=0, active=True)
        scenario = dict(base, replay='', steps=5, samples=list(range(5)), measure=[], editor=[
            dict(step=0, command=dict(op='set', id='beacon', component='balise.Pulse', data=edited)),
            dict(step=1, command=dict(op='undo')),
            dict(step=2, command=dict(op='redo')),
            dict(step=3, command=dict(op='save')),
            dict(step=4, command=dict(op='reload', discard=False)),
        ])
        scenario.pop('restore')
        result = run('edition', scenario)
        samples = result['samples']
        assert pulse(samples[0]) == edited
        assert pulse(samples[1])['period'] == 2
        assert pulse(samples[2]) == pulse(samples[3]) == pulse(samples[4]) == edited
        assert samples[0]['editor']['dirty'] and not samples[1]['editor']['dirty']
        assert not samples[3]['editor']['dirty'] and not samples[4]['editor']['dirty']
    print('Project CPU replay: validated; editor: ' +
          ('validated' if args.iteration == 'ON' else 'absent in static configuration'))


if __name__ == '__main__':
    main()
