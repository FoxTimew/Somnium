"""Translate the checked manifest into local CMake inputs and a launch descriptor.
Paths are injected at configure time; neither output belongs in project version control.
"""
import argparse
import hashlib
from pathlib import Path
import sys

from contract import ContractError, atomic_json, load_project, verify_lock
from check_api import scan


def quote(value):
    value = str(value).replace('\\', '/')
    delimiter = '='
    while ']' + delimiter + ']' in value:
        delimiter += '='
    return '[' + delimiter + '[' + value + ']' + delimiter + ']'


def generate(project, engine, output, runtime_root, iteration, isolated=False, development=None):
    development = iteration if development is None else development
    if iteration and not development:
        raise ContractError('Iteration requires DEVELOPMENT data mode')
    identity = verify_lock(project, engine)
    contexts = scan(project, engine)
    if identity.dirty:
        print('Warning: internal example uses a modified engine tree', file=sys.stderr)
    if any(char in str(project.root) for char in ';\n\r"$'):
        raise ContractError('CMake project location cannot contain semicolons, newlines, quotes or dollar signs')
    data = project.data
    runtime_root = runtime_root.resolve()
    if isolated:
        runtime_root = runtime_root / 'projects' / data['id'] / 'bin'
    else:
        runtime_root = runtime_root / 'bin'
    descriptor = runtime_root / 'assets/project.json'
    module_root = runtime_root / 'modules'
    lines = ['# Generated from the validated project manifest; do not commit.']
    def set_value(name, *values):
        lines.append(f'set({name} ' + ' '.join(quote(value) for value in values) + ')')
    def path(name):
        return project.root / name
    for key in ('id', 'name', 'executable', 'version'):
        set_value('P_' + key.upper(), data[key])
    set_value('P_ROOT', project.root)
    set_value('P_ASSETS_ROOT', project.assets)
    set_value('P_CONTRACT', identity.contract)
    set_value('P_ENGINE_SHA', identity.sha)
    set_value('P_MANIFEST_SHA', hashlib.sha256(project.manifest.read_bytes()).hexdigest())
    set_value('P_SOURCES', *map(path, data['module']['sources']))
    set_value('P_INCLUDES', *map(path, data['module']['include_dirs']))
    set_value('P_ENTRY', path(data['module']['entry']))
    variants = data['module'].get('test_variants', [])
    set_value('P_VARIANTS', *range(len(variants)))
    for index, variant in enumerate(variants):
        set_value(f'P_VARIANT_{index}_NAME', variant['name'])
        for role in ('source', 'entry'):
            definitions = [f'{key}={value}' for key, value in sorted(variant[role + '_definitions'].items())]
            set_value(f'P_VARIANT_{index}_{role.upper()}', *definitions)
    generation_files = sorted({source for source, test in contexts if not test})
    generation = hashlib.sha256()
    for source in generation_files:
        generation.update(source.relative_to(project.root).as_posix().encode('utf-8') + b'\0')
        generation.update(source.read_bytes().replace(b'\r\n', b'\n') + b'\0')
    set_value('P_GENERATION_FILES', *generation_files)
    set_value('P_GENERATION', 'g_' + generation.hexdigest() if iteration else 'static_game')
    set_value('P_RUNTIME_DIRECTORY', runtime_root)
    set_value('P_DESCRIPTOR', descriptor)
    set_value('P_MODULE_ROOT', module_root)
    set_value('P_TESTS', *range(len(data['tests'])))
    for index, test in enumerate(data['tests']):
        set_value(f'P_TEST_{index}_NAME', test['name'])
        set_value(f'P_TEST_{index}_SOURCES', *map(path, test.get('sources', [])))
        if 'script' in test:
            set_value(f'P_TEST_{index}_SCRIPT', path(test['script']))
        set_value(f'P_TEST_{index}_INCLUDES', *map(path, test.get('include_dirs', [])))
    set_value('P_FONTS', *range(len(data['fonts'])))
    for index, font in enumerate(data['fonts']):
        set_value(f'P_FONT_{index}_ID', font['id'])
        for field in ('source', 'charset', 'license'):
            set_value(f'P_FONT_{index}_{field.upper()}', path(font[field]))
    set_value('P_SHADERS', *range(len(data['shaders'])))
    for index, shader in enumerate(data['shaders']):
        set_value(f'P_SHADER_{index}_ROLE', shader['role'])
        set_value(f'P_SHADER_{index}_SOURCE', path(shader['source']))
        set_value(f'P_SHADER_{index}_INCLUDES', *map(path, shader['include_dirs']))
    set_value('P_EXPORT_ASSETS', *data['export']['assets'])
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text('\n'.join(lines) + '\n', encoding='utf-8')
    launch = dict(schema=1, contract=identity.contract, id=data['id'], name=data['name'],
                  version=data['version'], scene=data['scene'], input=data['input'],
                  source_root=str(project.assets) if iteration else '',
                  module_root=str(module_root.resolve()) if iteration else '',
                  data_roots=[str(project.assets)] if development else [])
    descriptor.parent.mkdir(parents=True, exist_ok=True)
    atomic_json(descriptor, launch)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--runtime-root', type=Path, required=True)
    parser.add_argument('--isolated-output', action='store_true')
    parser.add_argument('--iteration', choices=['ON', 'OFF'], required=True)
    parser.add_argument('--data-mode', choices=['DEVELOPMENT', 'COOKED'], required=True)
    args = parser.parse_args()
    try:
        generate(load_project(args.manifest), args.engine.resolve(), args.output,
                 args.runtime_root, args.iteration == 'ON', args.isolated_output,
                 args.data_mode == 'DEVELOPMENT')
    except (ContractError, OSError) as error:
        print(f'Somnium configure: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
