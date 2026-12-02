"""Exercise the public project commands and IDE presets outside the engine tree.
Builds and logs stay under the caller's run; no source engine mutation is permitted.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

from contract import atomic_json, engine_identity, read_json
from somnium import build_space


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--cmake', required=True)
    parser.add_argument('--shadercross', required=True)
    parser.add_argument('--ninja', default='ninja')
    parser.add_argument('--jobs', type=int, default=2)
    parser.add_argument('--compiler-launcher')
    parser.add_argument('--backend', choices=['direct3d12', 'vulkan', 'metal'], required=True)
    args = parser.parse_args()
    engine, work, output = args.engine.resolve(), args.work.resolve(), args.output.resolve()
    if work.is_relative_to(engine):
        raise ValueError('The public facade proof must live outside the engine checkout')
    initial = engine_identity(engine)
    if initial.dirty:
        raise ValueError('External project proof requires a clean engine checkout')
    output.mkdir(parents=True, exist_ok=True)
    # Keep the generated shader-generation paths beyond legacy Windows MAX_PATH
    # in CI too, not only in deeper developer workspaces.
    project = work / 'Projets hors dépôt' / 'Projet été'
    user = work / 'Utilisateur été'
    user.mkdir(parents=True, exist_ok=True)
    # Moving the user directory must not disable the runner's Git LFS filters:
    # otherwise Git mistakes the checkout's materialized LFS assets for edits.
    original_home = Path(os.getenv('HOME') or os.getenv('USERPROFILE') or Path.home())
    environment = dict(os.environ, HOME=str(user), USERPROFILE=str(user),
                       APPDATA=str(user / 'AppData/Roaming'), LOCALAPPDATA=str(user / 'AppData/Local'),
                       XDG_CONFIG_HOME=str(user / 'config'), XDG_DATA_HOME=str(user / 'data'),
                       PYTHONUTF8='1', SDL_AUDIO_DRIVER='dummy', SDL_ASSERT='abort')
    environment.setdefault('GIT_CONFIG_GLOBAL', str(original_home / '.gitconfig'))
    for path in [user / 'AppData/Roaming', user / 'AppData/Local', user / 'config', user / 'data']:
        path.mkdir(parents=True, exist_ok=True)
    common = ['--engine', engine, '--cmake', args.cmake, '--ninja', args.ninja,
              '--shadercross', args.shadercross, '--jobs', args.jobs]
    if args.compiler_launcher:
        common += ['--compiler-launcher', args.compiler_launcher]
    cli = [sys.executable, engine / 'tools/projects/somnium.py']
    records = []

    def run(label, command, cwd=work, rejected=None):
        start = time.monotonic()
        result = subprocess.run(list(map(str, command)), cwd=cwd, env=environment,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                encoding='utf-8', errors='replace')
        (output / (label + '.log')).write_text(result.stdout, encoding='utf-8')
        records.append(dict(step=label, seconds=round(time.monotonic()-start, 3), exit_code=result.returncode))
        print(f'{label}: {result.returncode} ({records[-1]["seconds"]} s)', flush=True)
        if rejected is None and result.returncode:
            raise RuntimeError(result.stdout)
        if rejected is not None and (result.returncode == 0 or rejected not in result.stdout):
            raise RuntimeError(f'{label}: expected rejection {rejected!r}\n{result.stdout}')
        return result.stdout

    if project.exists():
        run('existing-project', [*cli, 'presets', project, *common])
    else:
        run('create', [*cli, 'create', project, *common, '--id', 'balise'])
    for preset in ['iteration', 'shipping']:
        # Commands and an IDE consume exactly these user presets; no private CMake target.
        before = None
        if args.compiler_launcher and Path(args.compiler_launcher).stem.lower() == 'sccache':
            sys.path.insert(0, str(engine / 'tools/ci'))
            import compilation_metrics
            before = compilation_metrics.snapshot(environment)
        run(preset + '-build', [*cli, 'build', project, *common, '--preset', preset])
        if before is not None:
            measured = compilation_metrics.write_report(output / 'compilation' / (preset + '.json'),
                before, compilation_metrics.snapshot(environment), preset=preset, jobs=args.jobs,
                seconds=records[-1]['seconds'])
            print(f'Project {preset} configure/build cache: {measured["delta"]}', flush=True)
        run(preset + '-test', [*cli, 'test', project, *common, '--preset', preset])
        configurations = read_json(project / 'CMakeUserPresets.json')['configurePresets']
        chosen = next(value for value in configurations if value['name'] == preset)
        build = Path(chosen['binaryDir'].replace('${sourceDir}', str(project)))
        objects = {path: path.stat().st_mtime_ns for path in build.rglob('*')
                   if path.is_file() and path.suffix in {'.obj', '.o'}}
        build_space(engine, project)
        run(preset + '-ide-noop', [args.cmake, '--build', '--preset', preset, '--parallel', args.jobs], cwd=project)
        changed = [str(path) for path, timestamp in objects.items() if path.stat().st_mtime_ns != timestamp]
        if changed:
            raise RuntimeError(f'No-op IDE build recompiled objects (check dependency paths): {changed[:8]}')
        run(preset + '-open', [*cli, 'open', project, *common, '--preset', preset, '--',
                               '--backend', args.backend, '--frames', 3, '--mute'])
        if preset == 'shipping':
            sys.path.insert(0, str(engine / 'tools'))
            from check_shipping import validate
            targets = run('shipping-targets', [args.cmake, '--build', build, '--target', 'help'])
            validate(targets, read_json(build / 'compile_commands.json'),
                     (build / 'CMakeCache.txt').read_text(encoding='utf-8'))
        artifact = read_json(build / 'somnium-project.json')
        if preset == 'iteration':
            shader = project / 'assets/shaders/interface.frag.hlsl'
            palette = shader.with_name('palette.hlsli')
            original_shader, original_palette = shader.read_bytes(), palette.read_bytes()
            watch_directory = Path(artifact['shader_watch'])
            watch_config = read_json(watch_directory / 'ui.json')
            publication = Path(watch_config['manifest'])
            original_publication = publication.read_bytes()
            watcher = [sys.executable, engine / 'tools/shaders/watch.py', '--build', build,
                       '--watch-directory', watch_directory.parent, '--config', watch_directory.name,
                       '--program', 'ui', '--once']
            try:
                palette.write_bytes(original_palette.replace(b'1.0', b'0.8'))
                run('project-include-reload', watcher)
                changed_publication = publication.read_bytes()
                if changed_publication == original_publication:
                    raise RuntimeError('Project include edit did not publish a new shader generation')
                shader.write_bytes(original_shader.replace(b'float4 mode;', b'float4 mode; float4 extra;')
                                   .replace(b'coverage);', b'coverage + extra.x);'))
                run('project-layout-rejected', watcher, rejected='Restart required')
                if publication.read_bytes() != changed_publication:
                    raise RuntimeError('Invalid shader layout replaced the valid publication')
            finally:
                shader.write_bytes(original_shader)
                palette.write_bytes(original_palette)
            run('project-shader-rollback', watcher)
            if publication.read_bytes() != original_publication:
                raise RuntimeError('Project shader rollback did not restore the original generation')
        if sys.platform.startswith('linux') and preset == 'iteration':
            database = read_json(build / 'compile_commands.json')
            units = sorted({entry['file'] for entry in database
                            if Path(entry['file']).is_relative_to(project)
                            or Path(entry['file']).is_relative_to(engine / 'tools/host')})
            run('project-tidy', ['clang-tidy-18', '--config-file=' + str(engine / '.clang-tidy'),
                                 '--header-filter=(^|/)(engine|tools)/|^' + re.escape(project.as_posix()) + '/',
                                 '-p', build, *units])
        executable = Path(artifact['host'])
        shutil.copyfile(build / 'somnium-project.json', output / (preset + '-artifacts.json'))
        records.append(dict(step=preset + '-binary', sha256=hashlib.sha256(executable.read_bytes()).hexdigest()))

    cmake_file = project / 'CMakeLists.txt'
    baseline = cmake_file.read_text(encoding='utf-8')
    try:
        cmake_file.write_text(baseline + '\ntarget_link_libraries(balise_game PRIVATE somnium::gpu)\n', encoding='utf-8')
        run('private-link-rejected', [args.cmake, '--preset', 'iteration'], cwd=project,
            rejected='links undeclared dependency')
        cmake_file.write_text(baseline + '\ntarget_sources(balise_game PRIVATE src/entry.cpp)\n', encoding='utf-8')
        run('undeclared-source-rejected', [args.cmake, '--preset', 'iteration'], cwd=project,
            rejected='changed its declared sources')
    finally:
        cmake_file.write_text(baseline, encoding='utf-8')
    run('restore-valid-configure', [args.cmake, '--preset', 'iteration'], cwd=project)
    if engine_identity(engine) != initial:
        raise RuntimeError('Project commands changed the engine checkout')
    atomic_json(output / 'result.json', dict(status='validated', engine_sha=initial.sha,
                paths='project and user directories with spaces and accents', steps=records))


if __name__ == '__main__':
    main()
