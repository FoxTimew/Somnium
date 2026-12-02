"""Verify the frozen phase-7 migration inventory, including serialized public names.
Only reviewed path/provenance edits and the extracted checker source may differ.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re


def sha(path):
    data = path.read_bytes()
    if path.suffix in {'.json', '.md', '.py', '.hlsl', '.hlsli', '.txt'}:
        data = data.replace(b'\r\n', b'\n')
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--project', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    root, project = args.engine.resolve(), args.project.resolve()
    records = root / 'docs/validation/phase-7/migration'
    baseline = json.loads((records / 'before.json').read_text(encoding='utf-8'))
    changes = json.loads((records / 'approved-path-changes.json').read_text(encoding='utf-8'))
    results = []
    for name, old in baseline['files'].items():
        if name in changes['documentation']:
            continue
        path = root / name
        if name.startswith('assets/shaders/'):
            folder = 'engine/gpu/tests/shaders' if Path(name).name in {
                'passthrough.vert.hlsl', 'textured.frag.hlsl'} else 'engine/renderer/shaders'
            path = root / folder / Path(name).name
        elif name.startswith('assets/'):
            path = project / name
        elif name.startswith('game/tests/'):
            path = project / 'tests' / name.removeprefix('game/tests/')
        elif name.startswith('tools/assets/') and not path.is_file():
            path = project / name
        actual = sha(path)
        expected = changes['reviewed_text'].get(name, {}).get('sha256', old)
        if actual != expected:
            raise ValueError(f'Migration changed frozen content: {name} -> {path} ({actual})')
        results.append(dict(before=name, after=str(path.relative_to(root)),
                            before_sha256=old, after_sha256=actual, identical=old == actual))
    codecs = '\n'.join(path.read_text(encoding='utf-8') for path in (project / 'src').glob('*codec*.cpp'))
    components = sorted(set(re.findall(r'ComponentCodec\s*(?:\w+)?\s*\{\s*"(game\.[^"]+)"', codecs)))
    if components != baseline['serialized_components']:
        raise ValueError(f'Registered component names changed: {components}')
    inputs = {}
    for path in sorted((project / 'assets/input').glob('*.json')):
        mapping = json.loads(path.read_text(encoding='utf-8'))
        inputs[path.name] = {key: [entry['name'] for entry in mapping.get(key, [])]
                             for key in ('actions', 'axes', 'contexts')}
    if inputs != baseline['input_names']:
        raise ValueError('Serialized action/axis/context names or order changed')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(dict(status='validated', baseline_commit=baseline['commit'],
        files=results, serialized_components=components, input_names=inputs), indent=2) + '\n', encoding='utf-8')
    print(f'Migration: {len(results)} frozen files, stable component/action/axis/context names')


if __name__ == '__main__':
    main()
