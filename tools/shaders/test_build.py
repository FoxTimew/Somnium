# Exercises the real build graph with transitive includes, option changes and missing products.
# This uses the pinned CLI, never a mock compiler or a generated reference implementation.
import argparse
import json
import os
from pathlib import Path
import subprocess
import shutil
import sys
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--compiler", required=True)
    parser.add_argument("--cmake", default=shutil.which("cmake"), help="Native CMake executable, supplied by CTest")
    parser.add_argument("--ninja", default=shutil.which("ninja"))
    args = parser.parse_args()
    # Work is a dedicated test output directory; do not remove a caller-supplied tree.
    args.work.mkdir(parents=True, exist_ok=True)
    import tempfile
    with tempfile.TemporaryDirectory(prefix="shader contract été ", dir=args.work) as folder:
        root = Path(folder)
        source = root / "source"
        source.mkdir()
        (source / "nested.hlsli").write_text("#define TEST_DEPTH 0.5\n")
        (source / "common.hlsli").write_text('#include "nested.hlsli"\n')
        extra = root / "project includes"
        extra.mkdir()
        (extra / "offset.hlsli").write_text("#define TEST_OFFSET 0\n")
        (source / "probe.hlsl").write_text('#include "common.hlsli"\n#include "offset.hlsli"\nfloat4 vsMain(uint id : SV_VertexID) : SV_Position { return float4(float(id) * SCALE + TEST_OFFSET, 0, TEST_DEPTH, 1); }\n')
        (source / "fragment.hlsl").write_text('#include "common.hlsli"\nfloat4 psMain() : SV_Target0 { return float4(1, 1, TEST_DEPTH, 1); }\n')
        (source / "layout.txt").write_text("transfer layout version 1\n")
        script = f'''cmake_minimum_required(VERSION 3.28)
project(ShaderContract NONE)
set(CMAKE_OSX_DEPLOYMENT_TARGET 13.3)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${{CMAKE_BINARY_DIR}}/bin")
include("{(args.root / 'cmake/Shaders.cmake').as_posix()}")
add_custom_target(consumer ALL)
somnium_add_shaders(TARGET consumer NAME probe SOURCE probe.hlsl STAGE vertex ENTRYPOINT ${{ENTRY}} INCLUDE_DIRECTORY "${{CMAKE_CURRENT_SOURCE_DIR}}" INCLUDE_DIRECTORIES "{extra.as_posix()}" DEFINES SCALE=${{SCALE}} DEPENDENCIES "${{CMAKE_CURRENT_SOURCE_DIR}}/layout.txt")
somnium_add_shaders(TARGET consumer NAME fragment SOURCE fragment.hlsl STAGE fragment ENTRYPOINT psMain INCLUDE_DIRECTORY "${{CMAKE_CURRENT_SOURCE_DIR}}")
somnium_add_shader_program(TARGET consumer NAME probe STAGES vertex=probe fragment=fragment)
'''
        (source / "CMakeLists.txt").write_text(script)
        build = root / "build"

        def run(command, fail=False):
            started = time.monotonic()
            result = subprocess.run(list(map(str, command)), capture_output=True,
                                    encoding="utf-8", errors="replace")
            print(f"Shader contract: {command[1]} {time.monotonic() - started:.3f}s", flush=True)
            if (result.returncode != 0) != fail:
                raise RuntimeError(result.stdout + result.stderr)
            return result.stdout + result.stderr

        def configure(entry="vsMain", scale="1", compiler=args.compiler):
            return run([args.cmake, "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug",
                        f"-DCMAKE_MAKE_PROGRAM={args.ninja}", f"-DPython3_EXECUTABLE={sys.executable}",
                        f"-DSOMNIUM_SHADERCROSS_EXECUTABLE={compiler}", f"-DENTRY={entry}", f"-DSCALE={scale}"],
                       fail=entry != "vsMain" or compiler != args.compiler)

        def compile_all():
            return run([args.cmake, "--build", build, "--", "-d", "explain"])

        configure()
        compile_all()
        manifest = build / "shaders/Debug/probe.vsMain.vert.json"
        initial = manifest.stat().st_mtime_ns
        no_op = compile_all()
        assert manifest.stat().st_mtime_ns == initial, "No-op rebuild changed outputs\n" + no_op
        time.sleep(1.05)
        (extra / "offset.hlsli").write_text("#define TEST_OFFSET 0.125\n")
        compile_all()
        assert manifest.stat().st_mtime_ns > initial, "Additional project include root did not rebuild"
        initial = manifest.stat().st_mtime_ns
        time.sleep(1.05)  # Filesystem/Ninja timestamp granularity, not an engine wait.
        (source / "nested.hlsli").write_text("#define TEST_DEPTH 0.25\n")
        compile_all()
        assert manifest.stat().st_mtime_ns > initial, "Transitive include did not rebuild"
        initial = manifest.stat().st_mtime_ns
        time.sleep(1.05)
        (source / "layout.txt").write_text("transfer layout version 2\n")
        compile_all()
        assert manifest.stat().st_mtime_ns > initial, "Explicit transfer layout dependency did not rebuild"
        previous = manifest.read_bytes()
        configure(scale="2")
        compile_all()
        assert manifest.read_bytes() != previous, "Changed compile definitions did not rebuild"
        (build / "shaders/Debug/probe.vsMain.vert.dxil").unlink()
        compile_all()
        assert (build / "shaders/Debug/probe.vsMain.vert.dxil").exists()
        (source / "new.hlsli").write_text("#define NEW_DEPTH 0.75\n")
        (source / "nested.hlsli").write_text('#include "new.hlsli"\n#define TEST_DEPTH NEW_DEPTH\n')
        compile_all()
        initial = manifest.stat().st_mtime_ns
        time.sleep(1.05)
        (source / "new.hlsli").write_text("#define NEW_DEPTH 0.625\n")
        compile_all()
        assert manifest.stat().st_mtime_ns > initial, "New transitive include not tracked"
        (source / "nested.hlsli").write_text("#define TEST_DEPTH 0.125\n")
        (source / "new.hlsli").unlink()
        compile_all()
        run([args.cmake, "--install", build, "--prefix", root / "installed"])
        data = json.loads(manifest.read_text())
        for item in data["formats"].values():
            assert (root / "installed/bin/assets/shaders" / item["file"]).stat().st_size == item["bytes"]
        rejected_entry = configure(entry="main")
        assert "main is forbidden" in " ".join(rejected_entry.split()), rejected_entry
        missing_tool = configure(compiler=str(root / "absent"))
        assert "Bootstrap explicitly" in " ".join(missing_tool.split()), missing_tool
        configure()
        program = build / "bin/assets/shaders/probe.program.json"
        from watch import build as watch_build
        config = json.loads((build / "shader-watch/Debug/probe.json").read_text())
        assert (source / "layout.txt").as_posix() in config["sources"], "Watcher omitted explicit layout dependency"
        assert watch_build(config, build, "Debug")
        previous_program = program.read_bytes()
        probe = source / "probe.hlsl"
        timestamp = probe.stat()
        probe.write_text("deliberate invalid HLSL\n")
        # A content watcher must not delegate correctness to Ninja's mtime test.
        os.utime(probe, ns=(timestamp.st_atime_ns, timestamp.st_mtime_ns))
        assert not watch_build(config, build, "Debug")
        assert program.read_bytes() == previous_program, "Failed HLSL replaced the live publication"
        status = json.loads((program.parent / "probe.status.json").read_text())
        assert not status["ok"] and status["message"], "Failed compiler diagnostic was not published"
        print("Shader build contract: no-op, transitive/add/remove includes, defines, products, install, names and failures OK")


if __name__ == "__main__":
    main()
