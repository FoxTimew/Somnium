"""Copy an example outside the engine and build/test it solely through the public CLI.
The original workspace lock is explicitly upgraded; the engine remains untouched.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

from contract import atomic_json, engine_identity, load_project, read_json


def prepare_copy(source_root, project, engine_sha):
    excluded = {'.git', '.somnium', '.cache', '__pycache__', 'CMakeUserPresets.json'}
    files = {path.relative_to(source_root).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
             for path in source_root.rglob('*') if path.is_file()
             and not excluded.intersection(path.relative_to(source_root).parts)}
    ownership = dict(engine_sha=engine_sha, files=files)
    marker = project / '.somnium/copy-proof.json'
    if project.exists():
        if not marker.is_file() or read_json(marker) != ownership:
            raise ValueError(f'Refusing to overwrite an unrelated or obsolete project copy: {project}')
        for name, expected in files.items():
            if name != 'somnium.lock.json' and hashlib.sha256((project / name).read_bytes()).hexdigest() != expected:
                raise ValueError(f'Resumed copy has edited source: {project / name}')
    else:
        shutil.copytree(source_root, project, ignore=shutil.ignore_patterns(*excluded))
        marker.parent.mkdir(parents=True, exist_ok=True)
        atomic_json(marker, ownership)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('engine', 'project', 'work', 'output'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--cmake', required=True)
    parser.add_argument('--shadercross', required=True)
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--compiler-launcher')
    args = parser.parse_args()
    engine, work, output = args.engine.resolve(), args.work.resolve(), args.output.resolve()
    source = load_project(args.project.resolve() / 'project.json')
    identity = engine_identity(engine)
    if identity.dirty or work.is_relative_to(engine):
        raise ValueError('Copied project requires a clean engine and an external work directory')
    project, user = work / 'Projet copié été', work / 'Utilisateur été'
    output.mkdir(parents=True, exist_ok=True)
    user.mkdir(parents=True, exist_ok=True)
    prepare_copy(source.root, project, identity.sha)
    original_home = Path(os.getenv('HOME') or os.getenv('USERPROFILE') or Path.home())
    environment = dict(os.environ, HOME=str(user), USERPROFILE=str(user),
        APPDATA=str(user / 'AppData/Roaming'), LOCALAPPDATA=str(user / 'AppData/Local'),
        XDG_CONFIG_HOME=str(user / 'config'), XDG_DATA_HOME=str(user / 'data'),
        PYTHONUTF8='1', SDL_AUDIO_DRIVER='dummy', SDL_ASSERT='abort')
    environment.setdefault('GIT_CONFIG_GLOBAL', str(original_home / '.gitconfig'))
    for name in ('AppData/Roaming', 'AppData/Local', 'config', 'data'):
        (user / name).mkdir(parents=True, exist_ok=True)
    common = ['--engine', engine, '--cmake', args.cmake, '--shadercross', args.shadercross, '--jobs', args.jobs]
    if args.compiler_launcher:
        common += ['--compiler-launcher', args.compiler_launcher]
    cli = [sys.executable, engine / 'tools/projects/somnium.py']
    records = []

    def run(label, command, *, cpu_tests=False):
        start = time.monotonic()
        # These project tests read shared inputs; scenarios write their own report directory.
        # Keep timing-sensitive audio/window proofs outside this parallel CPU-only batch.
        command_environment = dict(environment, CTEST_PARALLEL_LEVEL=str(max(1, args.jobs))) if cpu_tests else environment
        result = subprocess.run(list(map(str, command)), cwd=user, env=command_environment,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding='utf-8', errors='replace')
        (output / (label + '.log')).write_text(result.stdout, encoding='utf-8')
        records.append(dict(step=label, seconds=round(time.monotonic() - start, 3), exit_code=result.returncode))
        print(f'{label}: {result.returncode} ({records[-1]["seconds"]} s)', flush=True)
        if result.returncode:
            raise RuntimeError(result.stdout)

    run('explicit-lock-upgrade', [*cli, 'upgrade', project, *common])
    lock = read_json(project / 'somnium.lock.json')
    if lock['mode'] != 'commit' or lock['sha'] != identity.sha:
        raise ValueError('The copied workspace lock was not converted to the full engine SHA')
    sys.path.insert(0, str(engine / 'tools/ci'))
    import compilation_metrics
    for preset in ('iteration', 'shipping'):
        before = compilation_metrics.snapshot(environment) if args.compiler_launcher else None
        run(preset + '-build', [*cli, 'build', project, *common, '--preset', preset])
        if before is not None:
            compilation_metrics.write_report(output / 'compilation' / (preset + '.json'), before,
                compilation_metrics.snapshot(environment), preset=preset, jobs=args.jobs, seconds=records[-1]['seconds'])
        run(preset + '-cpu-tests', [*cli, 'test', project, *common, '--preset', preset], cpu_tests=True)
        configurations = read_json(project / 'CMakeUserPresets.json')['configurePresets']
        build = Path(next(item['binaryDir'] for item in configurations if item['name'] == preset)
                     .replace('${sourceDir}', str(project)))
        shutil.copyfile(build / 'somnium-project.json', output / (preset + '-artifacts.json'))
    if engine_identity(engine) != identity:
        raise ValueError('The copied project modified its engine')
    atomic_json(output / 'result.json', dict(status='validated', project=source.data['id'],
        engine_sha=identity.sha, project_path=str(project), user_path=str(user), steps=records))


if __name__ == '__main__':
    main()
