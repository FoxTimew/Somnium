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

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import run_clang_tidy as tidy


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
target_compile_definitions(probe PRIVATE SOMNIUM_CACHE_PROBE_ID=${PROBE_ID})
target_compile_definitions(unrelated PRIVATE SOMNIUM_CACHE_PROBE_ID=${PROBE_ID})
''')
        (source / "engine/probe.cpp").write_text('#include "wrapper.hpp"\nstatic_assert(SOMNIUM_CACHE_PROBE_ID != 0);\nint main() { return value; }\n')
        (source / "engine/wrapper.hpp").write_text('#include "value with space.hpp"\n')
        (source / "game/unrelated.cpp").write_text('static_assert(SOMNIUM_CACHE_PROBE_ID != 0);\nint unrelated() { return 7; }\n')
        header = source / "engine/value with space.hpp"
        header.write_text("constexpr int value = 1;\n")
        build = source / "build"
        subprocess.run([args.cmake, "-S", str(source), "-B", str(build), "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_CXX_COMPILER_LAUNCHER=sccache",
                        # Cached MSVC /showIncludes embeds absolute paths. Separate
                        # temporary fixtures while retaining the 1 -> 2 -> 1 cache hit.
                        "-DPROBE_ID=0x" + hashlib.sha256(str(source).encode()).hexdigest()[:16]], check=True)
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


if __name__ == "__main__":
    main()
