#!/usr/bin/env python3
"""Compare a pinned source provider and a relocated CMake installation.
All products and the identical consumer live outside the engine checkout.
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
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import check_game_module
sys.path.insert(0, str(HERE.parent / "ci"))
from storage import clean_builds, require_space, MIN_FREE_BYTES


def hashes(directory, paths=None):
    paths = paths if paths is not None else sorted(path.relative_to(directory) for path in directory.rglob("*") if path.is_file())
    return {str(path).replace("\\", "/"): hashlib.sha256((directory / path).read_bytes()).hexdigest()
            for path in paths}


def execute(command, log, *, cwd, environment):
    started = time.monotonic()
    print(subprocess.list2cmdline(list(map(str, command))), flush=True)
    with log.open("w", encoding="utf-8") as stream:
        result = subprocess.run(list(map(str, command)), cwd=cwd, env=environment,
                                stdout=stream, stderr=subprocess.STDOUT)
    seconds = round(time.monotonic() - started, 3)
    if result.returncode:
        print(log.read_text(encoding="utf-8", errors="replace")[-16000:], flush=True)
        raise RuntimeError(f"Command failed ({result.returncode}): {log}")
    return seconds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--engine", type=Path, required=True)
    parser.add_argument("--sha", required=True)
    parser.add_argument("--work", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--shadercross", type=Path, required=True)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--no-compiler-cache", action="store_true")
    parser.add_argument("--ci-root", type=Path)
    parser.add_argument("--ci-run", type=Path)
    args = parser.parse_args()
    engine, work, output = args.engine.resolve(), args.work.resolve(), args.output.resolve()
    if work.is_relative_to(engine) or engine.is_relative_to(work):
        parser.error("The spike work directory must be outside the engine checkout")
    if args.jobs < 1 or len(args.sha) != 40:
        parser.error("Positive job count and full engine SHA required")
    if bool(args.ci_root) != bool(args.ci_run):
        parser.error("--ci-root and --ci-run must be supplied together under the CI lock")
    if args.ci_run and (not work.is_relative_to(args.ci_run.resolve() / "build") or
                       args.ci_run.resolve().parent != args.ci_root.resolve() / "runs"):
        parser.error("Invalid owned CI build path")
    actual = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=engine, text=True).strip()
    if actual != args.sha:
        parser.error("Engine pin does not match the checkout")
    if work.exists():
        parser.error("Use a new work directory; existing evidence is never overwritten")
    tracked = subprocess.check_output(["git", "ls-files", "-z", "engine", "game", "sandbox", "cmake",
                                       "CMakeLists.txt", "CMakePresets.json"], cwd=engine).decode().split("\0")
    tracked = [path for path in tracked if path]
    before = hashes(engine, tracked)
    output.mkdir(parents=True, exist_ok=True)
    work.mkdir(parents=True)
    cache_launcher = work / "msvc_cache.py"
    shutil.copyfile(HERE.parent / "ci/msvc_cache.py", cache_launcher)
    project = work / "External project with spaces"
    shutil.copytree(HERE / "project", project)
    project_hashes = hashes(project)
    environment = dict(os.environ)
    environment["PYTHONUTF8"] = "1"
    environment["SDL_AUDIO_DRIVER"] = "dummy"
    environment["SDL_ASSERT"] = "abort"
    records, results = [], []
    report = {"version": 1, "status": "running", "engine_sha": actual,
              "engine_hashes_before": before, "project_hashes": project_hashes,
              "system": platform.platform(), "jobs": args.jobs,
              "cache": ("compiler cache disabled; pinned dependencies/tools already installed"
                        if args.no_compiler_cache else
                        "persistent runner cache; fresh build directories, not a bare machine"),
              "cases": records}

    def call(case, name, command, *, cwd=project, env=None):
        if name in {"configure", "build", "sdk-build"}:
            if args.ci_root and shutil.disk_usage(work).free < MIN_FREE_BYTES:
                clean_builds(args.ci_root, args.ci_run, minimum_free=MIN_FREE_BYTES)
            cleanup = f"tools/ci/run.py cleanup --root {args.ci_root}" if args.ci_root else "free space outside the source checkout"
            require_space(work, cleanup)
        log = output / f"{case}-{name}.log"
        seconds = execute(command, log, cwd=cwd, environment=env or environment)
        return {"seconds": seconds, "log": log.name}

    try:
        for preset in ["shipping", "iteration"]:
            iteration = preset == "iteration"
            prefix = work / (preset + "-installation")
            moved = work / (preset + "-relocated-sdk")
            source_build = work / (preset + "-source-build")
            for provider in ["source", "installed"]:
                case = f"{preset}-{provider}"
                build = source_build if provider == "source" else work / (preset + "-installed-build")
                record = {"preset": preset, "provider": provider, "steps": {}}
                records.append(record)
                # Installed MSVC headers change absolute paths too. Isolate that
                # consumer; source units retain the normal launcher's cache policy.
                if os.name == "nt" and provider == "installed":
                    environment["SCCACHE_C_CUSTOM_CACHE_BUSTER"] = "project-spike:" + str(build)
                else:
                    environment.pop("SCCACHE_C_CUSTOM_CACHE_BUSTER", None)
                config = HERE / "source" if provider == "source" else moved / "lib/cmake/Somnium"
                command = [args.cmake, "-S", project, "-B", build, "-G", "Ninja",
                    f"-DSomnium_DIR={config}", f"-DCMAKE_BUILD_TYPE={'Debug' if iteration else 'Release'}",
                    f"-DSOMNIUM_ENABLE_ITERATION={'ON' if iteration else 'OFF'}",
                    f"-DPython3_EXECUTABLE={sys.executable}",
                    f"-DCMAKE_C_COMPILER_LAUNCHER={'' if args.no_compiler_cache else 'sccache'}",
                    f"-DCMAKE_CXX_COMPILER_LAUNCHER={'' if args.no_compiler_cache else 'sccache'}"]
                if os.name == "nt":
                    crt = "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL" if iteration else "MultiThreaded"
                    launcher = f"{sys.executable};{cache_launcher};{build}"
                    if args.no_compiler_cache:
                        launcher = ""
                    command += [f"-DCMAKE_MSVC_RUNTIME_LIBRARY={crt}",
                                "-DCMAKE_POLICY_DEFAULT_CMP0141=NEW",
                                "-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded",
                                f"-DCMAKE_C_COMPILER_LAUNCHER={launcher}",
                                f"-DCMAKE_CXX_COMPILER_LAUNCHER={launcher}"]
                if provider == "source":
                    command += [f"-DSPIKE_ENGINE={engine}", f"-DSPIKE_ENGINE_SHA={args.sha}",
                                "-DSPIKE_PREPARE_INSTALL=ON", f"-DCMAKE_INSTALL_PREFIX={prefix}",
                                f"-DSOMNIUM_ENABLE_DEBUG_UI={'ON' if iteration else 'OFF'}",
                                f"-DSOMNIUM_DATA_MODE={'DEVELOPMENT' if iteration else 'COOKED'}",
                                "-DSOMNIUM_WARNINGS_AS_ERRORS=ON", "-DSDL_WAYLAND=OFF",
                                f"-DCMAKE_DISABLE_PRECOMPILE_HEADERS={'OFF' if os.name == 'nt' else 'ON'}",
                                f"-DSOMNIUM_SHADERCROSS_EXECUTABLE={args.shadercross}"]
                record["steps"]["configure"] = call(case, "configure", command)
                record["steps"]["build"] = call(case, "build", [args.cmake, "--build", build,
                                                    "--target", "counter_proof", "--parallel", args.jobs])
                if platform.system() == "Linux" and provider == "source":
                    units = [project / "game.cpp", HERE / "provider/host.cpp"]
                    if iteration:
                        units.append(HERE / "provider/module.cpp")
                    record["steps"]["tidy"] = call(case, "tidy", ["clang-tidy-18",
                        "--config-file=" + str(engine / ".clang-tidy"), "-p", build, *units])
                artifacts = json.loads((build / "spike-artifacts.json").read_text())
                host, module = Path(artifacts["host"]), Path(artifacts["game"])
                if iteration:
                    reply = build / ".cmake/api/v1/reply"
                    index = json.loads(max(reply.glob("index-*.json"), key=lambda path: path.stat().st_mtime).read_text())
                    model = json.loads((reply / index["reply"]["codemodel-v2"]["jsonFile"]).read_text())
                    target = next(item for item in model["configurations"][0]["targets"] if item["name"] == "counter_game")
                    check_game_module.validate(json.loads((reply / target["jsonFile"]).read_text()))
                imports = ["dumpbin", "/DEPENDENTS", host] if os.name == "nt" else ["readelf", "-d", host]
                record["steps"]["imports"] = call(case, "imports", imports)
                if iteration:
                    imports[-1] = module
                    record["steps"]["module-imports"] = call(case, "module-imports", imports)
                    if "somnium_engine_shared" not in (output / f"{case}-module-imports.log").read_text():
                        raise RuntimeError("Module has no real shared engine import")
                if provider == "installed":
                    dependencies = subprocess.check_output(["ninja", "-C", str(build), "-t", "deps"], text=True)
                    commands = subprocess.check_output(["ninja", "-C", str(build), "-t", "commands", "counter_proof"], text=True)
                    text = dependencies + commands
                    (output / f"{case}-dependencies.log").write_text(text, encoding="utf-8")
                    for forbidden in [engine, source_build, prefix, Path(environment["CPM_SOURCE_CACHE"]), HERE]:
                        if str(forbidden).replace("\\", "/").lower() in text.replace("\\", "/").lower():
                            raise RuntimeError(f"Installed consumer still uses {forbidden}")
                    record["relocated_dependencies"] = "verified: no source/build/CPM paths"
                launch = [host, build / "publication"] if iteration else [host]
                record["steps"]["run"] = call(case, "run", launch, cwd=work)
                result = json.loads((output / f"{case}-run.log").read_text().splitlines()[-1])
                results.append(result)
                record["result"] = result
                if provider == "source":
                    record["steps"]["sdk-build"] = call(case, "sdk-build", [args.cmake, "--build", build,
                        "--target", "spike_sdk", "--parallel", args.jobs])
                    record["steps"]["install"] = call(case, "install", [args.cmake, "--install", build,
                                                                            "--component", "project-spike"])
                    prefix.rename(moved)
            if hashes(project) != project_hashes:
                raise RuntimeError("Consumer source changed between providers")
        if len(results) != 4 or any(result != results[0] for result in results):
            raise RuntimeError("Providers/configurations produced different behavior")
        report["status"] = "success"
    except Exception as error:
        report["status"] = "failure"
        report["error"] = str(error)
        raise
    finally:
        report["engine_hashes_after"] = hashes(engine, tracked)
        if report["engine_hashes_after"] != before:
            report["status"] = "failure: engine modified"
        (output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        if report["engine_hashes_after"] != before:
            raise RuntimeError("Spike modified engine production files")
    print(f"Four identical external project cases validated: {output / 'result.json'}", flush=True)


if __name__ == "__main__":
    main()
