#!/usr/bin/env python3
"""Create and drive a project through the same public CMake facade as an IDE.
Only the ignored user presets contain an engine location or machine tool paths.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tempfile

from contract import (ContractError, atomic_json, engine_identity, identifier,
                      load_project, read_json, upgrade_lock, verify_lock)
from check_api import scan

VENDOR = 'somnium.dev/project'
PRESETS = ('iteration', 'shipping')


def manifest_path(path):
    return path / 'project.json' if path.is_dir() else path


def executable(value):
    path = shutil.which(str(value))
    if path is None:
        raise ContractError(f'Required tool is absent: {value}')
    # Driver names carry semantics (clang++/clang, c++/cc). Keep the selected
    # executable alias while making it independent of the caller's directory.
    return os.path.abspath(path)


def version(command):
    result = subprocess.run(command, capture_output=True, encoding='utf-8', errors='replace')
    text = result.stdout + result.stderr
    # MSVC with /Bv and no input reports its version, then returns 2 (D8003).
    if not text.strip() or (result.returncode and Path(command[0]).stem.lower() != 'cl'):
        raise ContractError(f'Cannot identify tool {command[0]}: {text.strip()}')
    return text.replace('\r\n', '\n').strip()


def resolved_preset(engine, name):
    presets = {item['name']: item for item in read_json(engine / 'CMakePresets.json')['configurePresets']}
    def resolve(current, parents=()):
        if current in parents or current not in presets:
            raise ContractError(f'Invalid engine preset inheritance: {current}')
        item = presets[current]
        bases = item.get('inherits', [])
        if isinstance(bases, str):
            bases = [bases]
        values = {}
        # CMake's first parent wins a conflict.
        for base in reversed(bases):
            values.update(resolve(base, (*parents, current)))
        values.update(item.get('cacheVariables', {}))
        return values
    return resolve(name)


def prepare(project, engine, args):
    identity = verify_lock(project, engine)
    scan(project, engine)
    if identity.dirty:
        print('Warning: internal example uses a modified engine tree', file=sys.stderr)
    cmake = executable(args.cmake)
    ninja = executable(args.ninja)
    cxx = executable(args.cxx_compiler or os.getenv('CXX') or ('cl' if os.name == 'nt' else 'c++'))
    cc = executable(args.c_compiler or os.getenv('CC') or ('cl' if os.name == 'nt' else 'cc'))
    launcher = executable(args.compiler_launcher) if args.compiler_launcher else None
    tool_info = dict(cmake=version([cmake, '--version']), ninja=version([ninja, '--version']),
                     compiler=version([cxx, '/Bv' if Path(cxx).stem.lower() == 'cl' else '--version']),
                     c_compiler=version([cc, '/Bv' if Path(cc).stem.lower() == 'cl' else '--version']),
                     cxx=cxx, cc=cc, system=platform.system(), machine=platform.machine(),
                     flags={name: os.getenv(name, '') for name in ('CFLAGS', 'CXXFLAGS', 'LDFLAGS')})
    tool_info['pins'] = read_json(engine / 'tools/ci/toolchain.json')
    tool_info['launcher'] = {'path': launcher, 'version': version([launcher, '--version'])} if launcher else None
    fingerprint = hashlib.sha256(json.dumps(dict(engine=identity.sha, contract=identity.contract,
        tools=tool_info), sort_keys=True).encode()).hexdigest()[:24]
    user = project.root / 'CMakeUserPresets.json'
    if user.exists() and read_json(user).get('vendor', {}).get(VENDOR, {}).get('schema') != 1:
        raise ContractError(f'{user}: existing presets are not owned by Somnium; preserve and merge them explicitly')
    configurations = []
    for name in PRESETS:
        directory = project.root / '.somnium/build' / fingerprint / name
        cache = resolved_preset(engine, name)
        cache.update(Somnium_DIR=str(engine / 'cmake/project'), SOMNIUM_BUILD_EXAMPLES='OFF',
                     SOMNIUM_PROJECT_TESTING='ON', BUILD_TESTING='OFF',
                     CMAKE_MAKE_PROGRAM=ninja, CMAKE_C_COMPILER=cc, CMAKE_CXX_COMPILER=cxx,
                     Python3_EXECUTABLE=sys.executable, SOMNIUM_WARNINGS_AS_ERRORS='ON')
        if args.shadercross:
            cache['SOMNIUM_SHADERCROSS_EXECUTABLE'] = str(Path(args.shadercross).resolve())
        if launcher:
            cache.update(CMAKE_C_COMPILER_LAUNCHER=launcher, CMAKE_CXX_COMPILER_LAUNCHER=launcher)
            if os.name == 'nt' and Path(launcher).stem.lower() == 'sccache':
                guarded = ';'.join([sys.executable, str(engine / 'tools/ci/msvc_cache.py'), str(directory)])
                cache.update(CMAKE_C_COMPILER_LAUNCHER=guarded, CMAKE_CXX_COMPILER_LAUNCHER=guarded,
                             CMAKE_POLICY_DEFAULT_CMP0141='NEW', CMAKE_MSVC_DEBUG_INFORMATION_FORMAT='Embedded')
            elif os.name != 'nt':
                cache['CMAKE_DISABLE_PRECOMPILE_HEADERS'] = 'ON'
        configurations.append(dict(name=name, generator='Ninja',
            binaryDir=f'${{sourceDir}}/.somnium/build/{fingerprint}/{name}', cacheVariables=cache))
    presets = dict(version=6, vendor={VENDOR: dict(schema=1, engine_sha=identity.sha,
                   engine_contract=identity.contract, tools=fingerprint)}, configurePresets=configurations,
                   buildPresets=[dict(name=name, configurePreset=name) for name in PRESETS],
                   testPresets=[dict(name=name, configurePreset=name, output=dict(outputOnFailure=True),
                                    execution=dict(noTestsAction='error')) for name in PRESETS])
    atomic_json(user, presets)
    return cmake, project.root / '.somnium/build' / fingerprint / args.preset


def invoke(command, cwd):
    print('Somnium:', subprocess.list2cmdline(list(map(str, command))), flush=True)
    subprocess.run(list(map(str, command)), cwd=cwd, check=True)


def build_space(engine, directory):
    sys.path.insert(0, str(engine / 'tools/ci'))
    from storage import require_space
    cleanup = ('tools/ci/windows.ps1' if os.name == 'nt' else 'bash tools/ci/linux.sh') + ' cleanup'
    require_space(directory, f'from {engine}: {cleanup}; source-project builds require explicit owner cleanup')


def create(destination, engine, args):
    destination = destination.resolve()
    if destination.exists():
        raise ContractError(f'Project destination already exists: {destination}')
    identifier(args.id, 'project.id')
    identifier(args.executable or args.id, 'project.executable')
    identity = engine_identity(engine)
    if identity.dirty and not destination.is_relative_to(engine / 'examples'):
        raise ContractError('Creating an external project requires a clean engine checkout')
    template = engine / 'templates/minimal'
    if not (template / 'project.json').is_file():
        raise ContractError(f'Project template is absent: {template}')
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = Path(tempfile.mkdtemp(prefix='.somnium-create-', dir=destination.parent)).resolve()
    try:
        shutil.copytree(template, temporary, dirs_exist_ok=True)
        data = read_json(temporary / 'project.json')
        data.update(id=args.id, name=args.name or args.id, executable=args.executable or args.id)
        atomic_json(temporary / 'project.json', data)
        project = load_project(temporary / 'project.json')
        upgrade_lock(project, engine)
        temporary.rename(destination)
    finally:
        if temporary.exists():
            if temporary.parent != destination.parent or temporary.is_symlink() or temporary.is_junction():
                raise ContractError(f'Unsafe temporary cleanup: {temporary}')
            shutil.rmtree(temporary)
    return load_project(destination / 'project.json')


def main(argv=None):
    arguments = list(sys.argv[1:] if argv is None else argv)
    host_arguments = []
    if '--' in arguments:
        at = arguments.index('--')
        arguments, host_arguments = arguments[:at], arguments[at + 1:]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['create', 'build', 'open', 'test', 'upgrade', 'presets'])
    parser.add_argument('project', type=Path)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--preset', choices=PRESETS, default='iteration')
    parser.add_argument('--cmake', default='cmake')
    parser.add_argument('--ninja', default='ninja')
    parser.add_argument('--shadercross', default=os.getenv('SOMNIUM_SHADERCROSS_EXECUTABLE'))
    parser.add_argument('--c-compiler')
    parser.add_argument('--cxx-compiler')
    parser.add_argument('--compiler-launcher', help='Optional shared compiler cache, also recorded in the IDE presets')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--id')
    parser.add_argument('--name')
    parser.add_argument('--executable')
    args = parser.parse_args(arguments)
    if args.jobs < 1 or (host_arguments and args.command != 'open'):
        parser.error('Positive --jobs required; trailing arguments are only valid for open')
    if args.command == 'create' and not args.id:
        parser.error('create requires --id')
    try:
        engine = args.engine.resolve()
        project = (create(args.project, engine, args) if args.command == 'create'
                   else load_project(manifest_path(args.project)))
        if args.command == 'upgrade':
            upgrade_lock(project, engine)
            print('Engine lock explicitly upgraded')
            return 0
        cmake, build = prepare(project, engine, args)
        if args.command in ('create', 'presets'):
            print(f'IDE presets ready: {project.root / "CMakeUserPresets.json"}')
        elif args.command == 'build':
            build_space(engine, build)
            invoke([cmake, '--preset', args.preset], project.root)
            build_space(engine, build)
            invoke([cmake, '--build', '--preset', args.preset, '--parallel', args.jobs], project.root)
        elif args.command == 'test':
            invoke([Path(cmake).with_name('ctest.exe' if os.name == 'nt' else 'ctest'),
                    '--preset', args.preset], project.root)
        elif args.command == 'open':
            artifacts = read_json(build / 'somnium-project.json')
            if artifacts['manifest_sha256'] != hashlib.sha256(project.manifest.read_bytes()).hexdigest():
                raise ContractError('Project manifest changed; build before opening')
            host = Path(artifacts['host'])
            if not host.is_file():
                raise ContractError(f'Host is absent; build the {args.preset} preset first: {host}')
            invoke([host, '--project', artifacts['descriptor'], *host_arguments], project.root)
    except (ContractError, OSError, subprocess.CalledProcessError) as error:
        print(f'Somnium: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
