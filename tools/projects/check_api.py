"""Check project includes and actual compiler dependencies against the game API.
Hosts have a different interface; project tests receive no private exception.
"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

from contract import ContractError, load_project, read_json

STANDARD = set('''algorithm any array atomic barrier bit bitset cassert cctype cerrno
cfenv cfloat charconv chrono cinttypes ciso646 climits clocale cmath codecvt compare
complex concepts condition_variable coroutine csetjmp csignal cstdarg cstddef
cstdint cstdio cstdlib cstring ctime cuchar cwchar cwctype deque exception execution
filesystem format forward_list fstream functional future initializer_list iomanip
ios iosfwd iostream istream iterator latch limits list locale map memory
memory_resource mutex new numbers numeric optional ostream queue random ranges
ratio regex scoped_allocator semaphore set shared_mutex source_location span
sstream stack stdexcept stop_token streambuf string string_view strstream syncstream
system_error thread tuple type_traits typeindex typeinfo unordered_map unordered_set
utility valarray variant vector version assert.h ctype.h errno.h fenv.h float.h
inttypes.h iso646.h limits.h locale.h math.h setjmp.h signal.h stdarg.h stdbool.h
stddef.h stdint.h stdio.h stdlib.h string.h tgmath.h time.h uchar.h wchar.h wctype.h'''.split())


def includes(path):
    source = path.read_text(encoding='utf-8').replace('\\\n', '')
    source = re.sub(r'/\*.*?\*/|//[^\n]*', '', source, flags=re.S)
    for line in source.splitlines():
        match = re.match(r'^\s*#\s*include\s*(.*)', line)
        if match:
            literal = re.fullmatch(r'[<"]([^>"]+)[>"]\s*', match[1])
            if not literal:
                raise ContractError(f'{path}: macro/nonliteral include is outside the project contract')
            yield literal[1]


def specification(engine):
    spec = read_json(engine / 'cmake/project/api.json')
    return spec, {f'somnium/{module}/{name}' for module, names in spec['headers'].items() for name in names}


def scan(project, engine):
    spec, allowed = specification(engine)
    module = project.data['module']
    groups = [(False, [*module['sources'], module['entry']], module['include_dirs'])]
    groups += [(True, test.get('sources', []), [*module['include_dirs'], *test.get('include_dirs', [])])
               for test in project.data['tests']]
    visited = set()
    for test, sources, directories in groups:
        pending = [project.root / name for name in sources]
        while pending:
            path = pending.pop().resolve()
            if (path, test) in visited:
                continue
            visited.add((path, test))
            for name in includes(path):
                # Resolve local includes too; an alias to an engine private header
                # must not escape inspection merely because it lacks 'somnium/'.
                candidates = [path.parent / name, *[project.root / folder / name for folder in directories]]
                found = next((p.resolve() for p in candidates if p.is_file()), None)
                if found is not None:
                    if not found.is_relative_to(project.root) or name in allowed:
                        raise ContractError(f'{path}: external include alias or shadowed game API: {name}')
                    pending.append(found)
                elif name in allowed or name in STANDARD:
                    continue
                elif any(name.startswith(prefix) for prefix in spec['third_party']):
                    continue
                elif test and any(name.startswith(prefix) for prefix in spec['test_only']):
                    continue
                else:
                    raise ContractError(f'{path}: include outside the public game API: {name}')
    return visited


def engine_closure(engine):
    _, allowed = specification(engine)
    pending = list(allowed - {'somnium/runtime/module_build.hpp'})
    closure = set()
    while pending:
        name = pending.pop()
        module = name.split('/')[1]
        path = (engine / 'engine' / module / 'include' / name).resolve()
        if path in closure:
            continue
        if not path.is_file():
            raise ContractError(f'Game API header missing: {path}')
        closure.add(path)
        for dependency in includes(path):
            if dependency.startswith('somnium/') and dependency != 'somnium/runtime/module_build.hpp':
                pending.append(dependency)
    return closure


def dependency_packages(build):
    result = {}
    for line in (build / 'CMakeCache.txt').read_text(encoding='utf-8').splitlines():
        match = re.fullmatch(r'CPM_PACKAGE_(.+)_SOURCE_DIR:[^=]+=(.+)', line)
        if match:
            result[match[1]] = Path(match[2]).resolve()
    if not result:
        raise ContractError('No pinned dependency roots in CMake cache')
    return result


def verify_dependencies(project, engine, build, actual, packages):
    allowed = engine_closure(engine) | {(build / 'generated/somnium/runtime/module_build.hpp').resolve()}
    public = {'glm', 'EnTT', 'expected', 'json', 'tracy'}
    tests = {(project.root / name).resolve() for test in project.data['tests'] for name in test.get('sources', [])}
    for source, paths in actual.items():
        for path in paths:
            package = next((name for name, root in packages.items() if path.is_relative_to(root)), None)
            if package is not None:
                if package not in public and not (package == 'doctest' and source in tests):
                    raise ContractError(f'{source}: compiler dependency on undeclared package {package}: {path}')
            elif path.is_relative_to(engine) and not path.is_relative_to(project.root) and path not in allowed:
                raise ContractError(f'{source}: compiler dependency outside public closure: {path}')


def dependencies(project, engine, build, ninja):
    sys.path.insert(0, str(engine / 'tools'))
    from run_clang_tidy import ninja_dependencies, source_dependencies
    database = read_json(build / 'compile_commands.json')
    entries = []
    for entry in database:
        source = (Path(entry['directory']) / entry['file']).resolve()
        if source.is_relative_to(project.root) and not source.is_relative_to(build):
            entries.append((source, entry))
    if not entries:
        raise ContractError('No project objects found; build the project before checking depfiles')
    targets = {(Path(entry['directory']) / entry['output']).resolve() for _, entry in entries}
    text = subprocess.check_output([ninja, '-C', str(build), '-t', 'deps'], encoding='utf-8')
    actual = source_dependencies(entries, ninja_dependencies(text, build, targets))
    verify_dependencies(project, engine, build, actual, dependency_packages(build))
    return len(entries)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manifest', type=Path)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--build', type=Path)
    parser.add_argument('--ninja', default='ninja')
    args = parser.parse_args()
    try:
        project = load_project(args.manifest)
        engine = args.engine.resolve()
        checked = scan(project, engine)
        count = dependencies(project, engine, args.build.resolve(), args.ninja) if args.build else 0
        print(f'Game API: {len(checked)} source/header contexts, {count} compiled objects checked')
    except (ContractError, OSError, RuntimeError, subprocess.CalledProcessError) as error:
        print(f'Somnium game API: {error}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
