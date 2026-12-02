#!/usr/bin/env python3
"""Compare bounded compiler parallelism using real commands from a configured build.
Only output paths are changed; the measured units never replace build objects.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import ctypes
import json
import os
from pathlib import Path
import shlex
import subprocess
import time
from storage import require_space


def arguments(command):
    if os.name != "nt":
        return shlex.split(command)
    count = ctypes.c_int()
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    split.restype = ctypes.POINTER(ctypes.c_wchar_p)
    values = split(command, ctypes.byref(count))
    if not values:
        raise RuntimeError("Cannot parse compiler command")
    try:
        return list(values[:count.value])
    finally:
        release = ctypes.windll.kernel32.LocalFree
        release.argtypes = [ctypes.c_void_p]
        release.restype = ctypes.c_void_p
        release(values)


def redirect(command, output):
    command = list(command)
    found = False
    for index, value in enumerate(command):
        if value == "-o":
            command[index + 1] = str(output)
            found = True
        elif value.startswith("/Fo") or value.startswith("-Fo"):
            command[index] = "/Fo" + str(output)
            found = True
        elif value.startswith("/Fd") or value.startswith("-Fd"):
            command[index] = "/Fd" + str(output.with_suffix(".pdb"))
    if not found:
        raise RuntimeError("Compiler database contains no object output")
    return command


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--jobs", type=int, nargs="+", default=[2, 3, 4, 4, 3, 2])
    args = parser.parse_args()
    if any(count < 1 or count > 8 for count in args.jobs):
        parser.error("Benchmark parallelism must be between 1 and 8")
    args.output.mkdir(parents=True, exist_ok=True)
    require_space(args.output, "tools/ci/run.py cleanup --root <runner-root>")
    database = json.loads((args.build / "compile_commands.json").read_text(encoding="utf-8"))
    # Mix template-heavy engine and consumer units. No synthetic busy loop.
    suffixes = ["engine/runtime/src/engine.cpp", "engine/scene/src/world.cpp",
                "engine/scene/src/serialization.cpp", "engine/runtime/src/scene_rendering.cpp",
                "examples/courtyard/src/sandbox_game.cpp", "examples/courtyard/src/codecs.cpp",
                "engine/assets/src/model_loader.cpp", "engine/debug_ui/src/inspector.cpp"]
    entries = []
    for suffix in suffixes:
        matches = [entry for entry in database if entry["file"].replace("\\", "/").endswith(suffix)]
        if not matches:
            raise RuntimeError(f"Real benchmark unit missing: {suffix}")
        entries.append(matches[0])
    report = {"logical_cpus": os.cpu_count(), "units": suffixes,
              "scope": "real Debug units, compiler cache bypassed; original objects untouched", "samples": []}
    for trial, count in enumerate(args.jobs):
        destination = args.output / f"trial-{trial}-jobs-{count}"
        destination.mkdir(exist_ok=True)

        def compile_one(item):
            index, entry = item
            command = entry.get("arguments") or arguments(entry["command"])
            output = destination / (str(index) + (".obj" if os.name == "nt" else ".o"))
            start = time.monotonic()
            with (destination / f"{index}.log").open("w", encoding="utf-8") as log:
                subprocess.run(redirect(command, output.resolve()), cwd=entry["directory"],
                               check=True, stdout=log, stderr=subprocess.STDOUT)
            return {"unit": suffixes[index], "seconds": round(time.monotonic() - start, 3)}

        start = time.monotonic()
        with ThreadPoolExecutor(max_workers=count) as pool:
            units = list(pool.map(compile_one, enumerate(entries)))
        sample = {"jobs": count, "seconds": round(time.monotonic() - start, 3), "units": units}
        report["samples"].append(sample)
        print(json.dumps(sample), flush=True)
        (args.output / "parallelism.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
