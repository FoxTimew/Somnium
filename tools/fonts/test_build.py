#!/usr/bin/env python3
"""Exercise the real offline font build graph, including missing products and input changes.
Each run owns a temporary fixture; no source or generated product in the worktree is edited.
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    for argument in ["root", "work", "cmake", "ninja", "compiler", "stb", "json"]:
        parser.add_argument(f"--{argument}", required=True)
    args = parser.parse_args()
    root = Path(args.root)
    work = Path(args.work)
    work.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="font contract été ", dir=work) as temporary:
        folder = Path(temporary)
        source = folder / "source"
        source.mkdir()
        shutil.copytree(root / "tools/fonts", source / "tool")
        (source / "host").mkdir()
        shutil.copyfile(root / "tools/host/utf8.manifest", source / "host/utf8.manifest")
        shutil.copytree(root / "engine/runtime/tests/fixtures/fonts/noto", source / "font")
        (source / "CMakeLists.txt").write_text(f'''cmake_minimum_required(VERSION 3.28)
project(FontContract NONE)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${{CMAKE_BINARY_DIR}}/bin")
set(CMAKE_CXX_COMPILER "{Path(args.compiler).as_posix()}")
set(Python3_EXECUTABLE "{Path(sys.executable).as_posix()}")
set(stb_SOURCE_DIR "{Path(args.stb).as_posix()}")
set(json_SOURCE_DIR "{Path(args.json).as_posix()}")
include("{(root / 'cmake/Fonts.cmake').as_posix()}")
somnium_add_font(NAME noto SOURCE "${{CMAKE_CURRENT_SOURCE_DIR}}/font" TOOL_SOURCE "${{CMAKE_CURRENT_SOURCE_DIR}}/tool")
''', encoding="utf-8")
        build = folder / "build"

        def run(command, fail=False):
            result = subprocess.run(list(map(str, command)), capture_output=True,
                                    encoding="utf-8", errors="replace")
            if (result.returncode != 0) != fail:
                raise RuntimeError(result.stdout + result.stderr)
            return result.stdout + result.stderr

        def compile_font(fail=False):
            return run([args.cmake, "--build", build], fail)

        run([args.cmake, "-S", source, "-B", build, "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={args.ninja}"])
        compile_font()
        products = build / "bin/assets/fonts/noto"
        manifest = products / "font.json"
        initial = manifest.read_bytes()
        stamp = manifest.stat().st_mtime_ns
        compile_font()
        assert manifest.stat().st_mtime_ns == stamp, "No-op build rebaked the font"
        for path in [source / "font/NotoSans-Regular.ttf", source / "font/charset.json", source / "tool/bake.cpp",
                     source / "host/utf8.manifest"]:
            time.sleep(1.05)
            path.touch()
            compile_font()
            assert manifest.stat().st_mtime_ns > stamp, f"Missing dependency: {path.name}"
            stamp = manifest.stat().st_mtime_ns
            assert manifest.read_bytes() == initial, "Touch changed deterministic output"
        charset = source / "font/charset.json"
        data = json.loads(charset.read_text(encoding="utf-8"))
        data["codepoints"].pop()
        charset.write_text(json.dumps(data), encoding="utf-8")
        compile_font()
        assert manifest.read_bytes() != initial, "Charset edit did not rebuild the font"
        (products / "atlas-4.r8").unlink()
        compile_font()
        assert (products / "atlas-4.r8").is_file(), "Missing atlas was not regenerated"
        installed = folder / "installed"
        run([args.cmake, "--install", build, "--prefix", installed])
        files = sorted(path.relative_to(installed / "bin/assets/fonts/noto").as_posix()
                       for path in (installed / "bin/assets/fonts/noto").rglob("*") if path.is_file())
        assert files == ["OFL.txt", "atlas-1.r8", "atlas-2.r8", "atlas-3.r8", "atlas-4.r8", "font.json"], files
        (source / "font/NotoSans-Regular.ttf").write_bytes(b"not the pinned font")
        assert "Font source SHA mismatch" in compile_font(fail=True)
        print("Font build: no-op, TTF/charset/baker dependencies, missing atlas, install and invalid SHA passed")


if __name__ == "__main__":
    main()
