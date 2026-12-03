#!/usr/bin/env python3
"""Prove that Ninja observes header edits through the real compiler cache.
This catches localized MSVC /showIncludes corruption on both misses and hits.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import compilation_metrics

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import run_clang_tidy as tidy


def unicode_dependencies(parent, cmake):
    source = parent / 'Projet été'
    source.mkdir()
    build = source / 'Build été'
    # Ninja relativizes external includes. The unnormalized joined path must
    # exceed MAX_PATH even though the resolved header itself is shorter.
    headers = parent / 'External headers'
    length = len(str(build / os.path.relpath(headers / 'valeur café.hpp', build)))
    headers /= 'includes-' + 'x' * max(1, 275 - length)
    headers.mkdir(parents=True)
    dependency = build / os.path.relpath(headers / 'valeur café.hpp', build)
    if len(str(dependency)) <= 260:
        raise RuntimeError('Long relative dependency fixture did not exceed MAX_PATH')
    (source / 'CMakeLists.txt').write_text('''cmake_minimum_required(VERSION 3.28)
project(UnicodeDependencyProbe LANGUAGES CXX)
add_executable(probe main.cpp)
target_include_directories(probe PRIVATE "${PROBE_HEADERS}")
if(MSVC)
    target_compile_options(probe PRIVATE /utf-8)
endif()
''', encoding='utf-8')
    (source / 'main.cpp').write_text('#include "valeur café.hpp"\nint main() { return value; }\n', encoding='utf-8')
    header = headers / 'valeur café.hpp'
    header.write_text('constexpr int value = 1;\n', encoding='utf-8')
    launcher = (f"{sys.executable};{Path(__file__).with_name('msvc_cache.py').resolve()};{build}"
                if os.name == 'nt' else 'sccache')
    subprocess.run([cmake, '-S', source, '-B', build, '-G', 'Ninja',
                    '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_CXX_COMPILER_LAUNCHER=' + launcher,
                    '-DPROBE_HEADERS=' + str(headers)], check=True)
    for value in [1, 2, 1]:
        header.write_text(f'constexpr int value = {value};\n', encoding='utf-8')
        stamp = max(path.stat().st_mtime_ns for path in build.rglob('*') if path.is_file()) + 1_000_000_000
        os.utime(header, ns=(stamp, stamp))
        subprocess.run([cmake, '--build', build], check=True)
        executable = build / ('probe.exe' if os.name == 'nt' else 'probe')
        if subprocess.run([executable]).returncode != value:
            raise RuntimeError('Accented header edit did not rebuild its compilation unit')
        # Retire the deliberately future timestamp before checking the no-op.
        objects = {path: path.stat().st_mtime_ns for path in build.rglob('*')
                   if path.is_file() and path.suffix in {'.obj', '.o'}}
        stamp = min(objects.values()) - 1_000_000_000
        os.utime(header, ns=(stamp, stamp))
        subprocess.run([cmake, '--build', build], check=True)
        if any(path.stat().st_mtime_ns != timestamp for path, timestamp in objects.items()):
            raise RuntimeError('No-op build recompiles objects with accented dependency paths')
    print('Accented paths and external dependency over MAX_PATH: edits rebuild, no-op preserves every object')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--work", type=Path, required=True)
    args = parser.parse_args()
    args.work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.work, prefix="compiler-cache-") as folder:
        source = Path(folder).resolve()
        if source.parent != args.work.resolve():
            raise RuntimeError("Dependency probe escaped its temporary parent")
        (source / "engine").mkdir()
        (source / "game").mkdir()
        (source / "CMakeLists.txt").write_text('''cmake_minimum_required(VERSION 3.28)
project(CacheDependencyProbe LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_executable(probe engine/probe.cpp)
add_library(unrelated STATIC game/unrelated.cpp)
file(WRITE "${CMAKE_BINARY_DIR}/generated.hpp" "constexpr int offset = 0;\\n")
target_include_directories(probe PRIVATE "${CMAKE_BINARY_DIR}")
target_compile_definitions(probe PRIVATE SOMNIUM_CACHE_PROBE_ID=${PROBE_ID})
target_compile_definitions(unrelated PRIVATE SOMNIUM_CACHE_PROBE_ID=${PROBE_ID})
''')
        (source / "engine/probe.cpp").write_text('#include "wrapper.hpp"\n#include "generated.hpp"\nstatic_assert(SOMNIUM_CACHE_PROBE_ID != 0);\nint main() { return value + offset; }\n')
        (source / "engine/wrapper.hpp").write_text('#include "value with space.hpp"\n')
        (source / "game/unrelated.cpp").write_text('static_assert(SOMNIUM_CACHE_PROBE_ID != 0);\nint unrelated() { return 7; }\n')
        header = source / "engine/value with space.hpp"
        header.write_text("constexpr int value = 1;\n")
        build = source / "build"
        configure = [args.cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_CXX_COMPILER_LAUNCHER=sccache",
                        # Cached MSVC /showIncludes embeds absolute paths. Separate
                        # temporary fixtures while retaining the 1 -> 2 -> 1 cache hit.
                        "-DPROBE_ID=0x" + hashlib.sha256(str(source).encode()).hexdigest()[:16]]
        if os.name == "nt":
            launcher = f"{sys.executable};{Path(__file__).with_name('msvc_cache.py').resolve()};{build}"
            configure[configure.index("-DCMAKE_CXX_COMPILER_LAUNCHER=sccache")] = "-DCMAKE_CXX_COMPILER_LAUNCHER=" + launcher
        subprocess.run(configure, check=True)
        for value in [1, 2, 1]:
            header.write_text(f"constexpr int value = {value};\n")
            # WSL can adjust its wall clock backwards after resuming. Establish
            # the mtime ordering this dependency test needs, without a timed sleep.
            latest = max((path.stat().st_mtime_ns for path in build.rglob("*")
                          if path.is_file()), default=header.stat().st_mtime_ns)
            stamp = max(header.stat().st_mtime_ns, latest + 1_000_000_000)
            os.utime(header, ns=(stamp, stamp))
            subprocess.run([args.cmake, "--build", str(build)], check=True)
            executable = build / ("probe.exe" if (build / "probe.exe").exists() else "probe")
            actual = subprocess.run([str(executable)]).returncode
            if actual != value:
                raise RuntimeError(f"Ninja missed a header edit through sccache: expected {value}, got {actual}")
            database = json.loads((build / "compile_commands.json").read_text(encoding="utf-8"))
            records = subprocess.check_output(["ninja", "-C", str(build), "-t", "deps"], text=True, encoding="utf-8")
            dependencies = tidy.source_dependencies(tidy.owned_entries(database, source),
                                                    tidy.ninja_dependencies(records, build))
            if set(tidy.affected_sources(dependencies, {header})) != {source / "engine/probe.cpp"}:
                raise RuntimeError(f"Changed transitive header did not select exactly its compilation unit; Ninja records:\n{records}")
            if tidy.affected_sources(dependencies, {source / "README.md"}):
                raise RuntimeError("Documentation-only change unexpectedly selected compilation units")
        print("Compiler-cache header invalidation: passed (1 -> 2 -> 1)")
        print("Tidy dependency selection: transitive header with spaces selected exactly one of two units, on cache misses and hits")
        # Same source/content, different generated-header path, as between CI runs.
        # Retire the deliberately future source-header timestamp: the later
        # rebuild must be caused by generated.hpp alone, not that earlier probe.
        stamp = min(path.stat().st_mtime_ns for path in build.rglob("*") if path.is_file()) - 1_000_000_000
        os.utime(header, ns=(stamp, stamp))
        relocated = source / "another build"
        configure[configure.index("-B") + 1] = str(relocated)
        if os.name == "nt":
            configure = [item.replace(str(build), str(relocated)) if item.startswith("-DCMAKE_CXX_COMPILER_LAUNCHER=") else item for item in configure]
        subprocess.run(configure, check=True)
        before = compilation_metrics.snapshot(os.environ)
        subprocess.run([args.cmake, "--build", str(relocated), "--target", "probe"], check=True)
        delta = compilation_metrics.difference(before, compilation_metrics.snapshot(os.environ))
        expected_hits = 0 if os.name == "nt" else 1
        if delta["hits"] != expected_hits or delta["requests"] != 1:
            raise RuntimeError(f"Fresh build violated the generated-header cache policy: {delta}")
        generated = relocated / "generated.hpp"
        records = subprocess.check_output(["ninja", "-C", str(relocated), "-t", "deps"], text=True, encoding="utf-8")
        database = json.loads((relocated / "compile_commands.json").read_text(encoding="utf-8"))
        database = [entry for entry in database if Path(entry["file"]).name == "probe.cpp"]
        dependencies = tidy.source_dependencies(tidy.owned_entries(database, source),
                                                tidy.ninja_dependencies(records, relocated))
        if set(tidy.affected_sources(dependencies, {generated})) != {source / "engine/probe.cpp"}:
            raise RuntimeError("Cache hit retained the previous build's generated-header dependency")
        generated.write_text("constexpr int offset = 5;\n")
        latest = max(path.stat().st_mtime_ns for path in relocated.rglob("*") if path.is_file())
        os.utime(generated, ns=(latest + 1_000_000_000, latest + 1_000_000_000))
        subprocess.run([args.cmake, "--build", str(relocated), "--target", "probe"], check=True)
        executable = relocated / ("probe.exe" if os.name == "nt" else "probe")
        if subprocess.run([str(executable)]).returncode != 6:
            raise RuntimeError("Cache hit lost invalidation after editing the current generated header")
        before = compilation_metrics.snapshot(os.environ)
        subprocess.run([args.cmake, "--build", str(relocated), "--target", "unrelated"], check=True)
        ordinary = compilation_metrics.difference(before, compilation_metrics.snapshot(os.environ))
        if ordinary["hits"] != 1 or ordinary["requests"] != 1:
            raise RuntimeError(f"Source-only unit lost cross-build cache reuse: {ordinary}")
        print(f"Fresh build cache hits={expected_hits}: generated header belongs to the new build and invalidates correctly")
        print("Source-only unit: cross-build cache hit retained")
        unicode_dependencies(source, args.cmake)


if __name__ == "__main__":
    main()
