#!/usr/bin/env python3
"""Shared local/CI operations with persistent disk caches and per-run evidence.
Only summaries use GitHub environment variables; no operation requires GitHub.
"""
import argparse
import base64
import ctypes
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
import time
import uuid
from storage import clean_builds, exclusive, files, require_space, WorktreePresent, MIN_FREE_BYTES
import compilation_metrics

ROOT = Path(__file__).resolve().parents[2]
PINS = json.loads((ROOT / "tools/ci/toolchain.json").read_text(encoding="utf-8"))
SYSTEM = platform.system()
PRESETS = ["debug", "release", "shipping", "profiling", "asan-ubsan", "iteration", "iteration-profiling"]


def key(*files, context=""):
    digest = hashlib.sha256()
    for name in files:
        digest.update((ROOT / name).read_bytes().replace(b"\r\n", b"\n"))
    digest.update((SYSTEM + platform.machine()).encode())
    digest.update(context.encode())
    return digest.hexdigest()[:24]


def msvc_dependencies(text, build, source):
    """Reject cached /showIncludes paths from another checkout, even with nonzero counts."""
    source = source.resolve()
    objects = []
    current = None
    for line in text.splitlines():
        match = re.match(r"^(.+\.obj): #deps (\d+)", line)
        if match:
            name, count = match.groups()
            current = name if name.replace("\\", "/").startswith(("engine/", "game/", "sandbox/", "tools/", "examples/")) else None
            if current:
                objects.append((current, int(count)))
        elif current and line.startswith("    "):
            name = line.strip().replace("\\", "/")
            if "/include/somnium/" in name:
                header = (build / name).resolve()
                if not header.is_relative_to(source):
                    raise RuntimeError(f"Ninja cached a header from another checkout: {current}: {header}; rebuild this CI build directory")
    missing = [name for name, count in objects if count == 0]
    database = build / "compile_commands.json"
    if missing and database.is_file():
        # Headerless translation units legitimately have zero /showIncludes entries.
        # Prove this from this build's source file, never from an object-name exception.
        headerless = set()
        for entry in json.loads(database.read_text(encoding="utf-8")):
            path = (Path(entry["directory"]) / entry["file"]).resolve()
            if not entry.get("output") or not path.is_relative_to(source) or not path.is_file():
                continue
            code = path.read_text(encoding="utf-8-sig")
            code = re.sub(r"/\*.*?\*/|//[^\n]*", "", code, flags=re.S).replace("\\\n", "")
            if not re.search(r"^\s*#\s*(?:include(?:_next)?|import)\b", code, re.M):
                headerless.add((Path(entry["directory"]) / entry["output"]).resolve())
        missing = [name for name in missing if (build / name).resolve() not in headerless]
    if not objects or missing:
        raise RuntimeError(f"Ninja lost project header dependencies through MSVC/sccache: {missing or 'no objects found'}")
    return len(objects)


def clean_runs(root, current, days):
    runs = root.resolve() / "runs"
    # Compare physical paths on both sides, including macOS temporary aliases.
    current = current.resolve()
    if runs.is_symlink() or runs.is_junction() or not runs.is_dir():
        return
    cutoff = time.time() - days * 86400
    for path in runs.iterdir():
        # Never follow symlinks/junctions; only direct run directories with our marker.
        if path.is_symlink() or path.is_junction() or not path.is_dir():
            continue
        resolved = path.resolve()
        marker = resolved / "run.json"
        if (resolved == current or resolved.parent != runs or marker.is_symlink()
                or not marker.is_file()):
            continue
        try:
            data = json.loads(marker.read_text(encoding="utf-8"))
        except (ValueError, OSError):
            continue
        if data.get("owner") != "somnium-ci" or marker.stat().st_mtime >= cutoff:
            continue
        with exclusive(resolved / "active.lock"):
            try:
                for _ in files(resolved):
                    pass
            except WorktreePresent:
                continue
            # Validate again immediately before the recursive removal on Windows.
            if resolved.parent != runs or resolved.is_symlink() or resolved.is_junction():
                raise RuntimeError("Unsafe retention path")
        shutil.rmtree(resolved)


class Runner:
    def __init__(self, args):
        self.args = args
        self.root = args.root.resolve()
        if SYSTEM == "Linux" and (str(self.root).startswith("/mnt/") or str(ROOT).startswith("/mnt/")):
            raise RuntimeError("WSL checkout and CI root must be on the Linux filesystem, never /mnt/c")
        self.run = self.root / "runs" / args.run_id
        self.run.mkdir(parents=True, exist_ok=True)
        self.logs = self.run / "logs"
        self.logs.mkdir(exist_ok=True)
        self.records = []
        self.env = dict(os.environ)
        # Cached MSVC stdout contains the localized /showIncludes prefix. Objects
        # from the old French cache must never enter an English Ninja build.
        tool_key = key("tools/ci/toolchain.json", context=f"VSLANG=1033;checkout={ROOT.resolve()}" if SYSTEM == "Windows" else "")
        # CPM already hashes each package's repository/revision/download arguments.
        # A target/option edit must not relocate every source and invalidate MSVC's
        # absolute /showIncludes entries (or download all unchanged packages again).
        self.env["CPM_SOURCE_CACHE"] = str(self.root / "cache/cpm" / key("cmake/CPM.cmake"))
        self.env["SCCACHE_DIR"] = str(self.root / "cache/sccache" / tool_key)
        self.env["SCCACHE_CACHE_SIZE"] = "20G"
        # GPU/replay proofs can exceed sccache's idle timeout between builds.
        # Keep this job's server/counters alive; cache_server rebinds under the root lock.
        self.env["SCCACHE_IDLE_TIMEOUT"] = "0"
        # Clang's direct mode hashes fresh SDL generated-header paths. Its normal
        # preprocessing shares objects while regenerating the current Ninja depfile.
        if SYSTEM != "Windows":
            self.env["SCCACHE_DIRECT"] = "false"
        self.env["SCCACHE_SERVER_PORT"] = {"Windows": "43260", "Linux": "43261", "Darwin": "43262"}[SYSTEM]
        self.env["PYTHONUTF8"] = "1"
        # Stable /showIncludes language is required by Ninja and sccache on French Windows.
        self.env["VSLANG"] = "1033"
        self.env["SDL_ASSERT"] = "abort"
        self.env["SDL_AUDIO_DRIVER"] = "dummy"
        self.env["SDL_LOGGING"] = "*=verbose"
        if SYSTEM == "Linux":
            self.env.update(CC="clang-18", CXX="clang++-18")
        self.shader_cache = self.root / "cache/shaders" / key("tools/shader_toolchain/lock.json", "tools/shader_toolchain/build.py", "tools/shader_toolchain/CMakeLists.txt", "tools/ci/toolchain.json")
        self.provider = "source" if SYSTEM == "Darwin" else "official"
        self.suffix = ".exe" if SYSTEM == "Windows" else ""
        self.compiler = self.shader_cache / "install" / self.provider / "bin" / ("shadercross" + self.suffix)
        self.cmake = shutil.which("cmake")
        if not self.cmake:
            raise RuntimeError("Native CMake missing; run provisioning")
        self.ctest = Path(self.cmake).with_name("ctest" + self.suffix)
        self.tidy_tool = "clang-tidy-18" if SYSTEM == "Linux" else "clang-tidy"

    def call(self, label, command, *, env=None, window=False):
        if window and SYSTEM == "Linux":
            command = ["xvfb-run", "-a", "-s", "-screen 0 1600x1000x24", *command]
        command = list(map(str, command))
        print(f"[{label}] {' '.join(command)}", flush=True)
        start = time.monotonic()
        logfile = self.logs / (label + ".log")
        status = -1
        try:
            with logfile.open("w", encoding="utf-8") as log:
                process = subprocess.Popen(command, cwd=ROOT, env=env or self.env,
                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
                for line in process.stdout:
                    print(line, end="", flush=True)
                    log.write(line)
                status = process.wait()
            if status:
                raise RuntimeError(f"{label} failed ({status}); log: {logfile}")
        finally:
            record = {"step": label, "seconds": round(time.monotonic() - start, 3), "exit_code": status, "log": str(logfile)}
            self.records.append(record)
            self.summary(f"{label}: {'OK' if status == 0 else 'FAILED'} — {record['seconds']} s — `{logfile}`")

    def summary(self, message):
        print(message, flush=True)
        with (self.run / "SUMMARY.md").open("a", encoding="utf-8") as stream:
            stream.write(message + "\n\n")
        if os.getenv("GITHUB_STEP_SUMMARY"):
            with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as stream:
                stream.write(message + "\n\n")

    def py(self, label, script, *arguments, **kwargs):
        self.call(label, [sys.executable, ROOT / script, *arguments], **kwargs)

    def build_dir(self, preset):
        return self.run / "build" / preset

    def check_space(self, directory):
        # Cheap at every configure/build; scan again only under disk pressure.
        if shutil.disk_usage(self.root).free < MIN_FREE_BYTES:
            clean_builds(self.root, self.run, minimum_free=MIN_FREE_BYTES, summary=self.summary)
        wrapper = "./tools/ci/windows.ps1" if SYSTEM == "Windows" else "bash tools/ci/linux.sh"
        command = f'{wrapper} cleanup --root "{self.root}"'
        free = require_space(directory, command)
        self.summary(f"Free space before build in `{directory}`: {free / 1024**3:.2f} GiB (minimum 12 GiB)")

    def doctor(self):
        self.check_space(self.run / "build")
        if platform.python_version() != PINS["python"]:
            raise RuntimeError(f"Python {PINS['python']} required, got {platform.python_version()}")
        checks = [("cmake", [self.cmake, "--version"], PINS["cmake"]),
                  ("ninja", ["ninja", "--version"], PINS["ninja"]),
                  ("format", ["clang-format", "--version"], PINS["clang_format"]),
                  ("sccache", ["sccache", "--version"], PINS["sccache"]),
                  ("lfs", ["git-lfs", "version"], PINS["git_lfs"])]
        if SYSTEM == "Linux":
            if os.geteuid() == 0:
                raise RuntimeError("Run CI as the unprivileged Linux user, never root")
            checks += [("clang", ["clang-18", "--version"], PINS["clang_linux"]),
                       ("tidy", [self.tidy_tool, "--version"], PINS["clang_linux"])]
        if SYSTEM == "Windows":
            if ctypes.windll.shell32.IsUserAnAdmin():
                raise RuntimeError("Run CI without elevation")
            compiler = Path(shutil.which("cl"))
            if not (compiler.parent / "1033/clui.dll").is_file():
                raise RuntimeError("MSVC English resources required for reliable sccache/Ninja dependencies; repeat provision_windows.ps1 -Machine")
            if not os.environ.get("VCToolsVersion", "").strip("/\\").startswith(PINS["msvc"]):
                raise RuntimeError("Pinned MSVC environment missing")
            session = ctypes.c_uint()
            if not ctypes.windll.kernel32.ProcessIdToSessionId(os.getpid(), ctypes.byref(session)):
                raise RuntimeError("Cannot inspect Windows session")
            self.summary(f"Windows session: {session.value}; window mode: {self.args.window_mode}")
            if self.args.window_mode == "interactive" and session.value == 0:
                raise RuntimeError("Session 0 cannot prove presentation; use the interactive scheduled task")
        for name, command, expected in checks:
            self.call("version-" + name, command)
            if expected not in (self.logs / ("version-" + name + ".log")).read_text(encoding="utf-8"):
                raise RuntimeError(f"Pinned {name} {expected} required")
        if SYSTEM == "Linux":
            self.call("platform-packages", ["dpkg-query", "-W", "clang-18", "clang-tidy-18", "libstdc++-13-dev", "mesa-vulkan-drivers", "xvfb"])
        self.summary(f"Host: {platform.platform()}; free disk: {shutil.disk_usage(self.root).free // (1024**3)} GiB")
        self.summary(f"Run evidence: `{self.run}`; shader cache: `{self.shader_cache}`")

    def cache_server(self):
        # A server retains its initial SCCACHE_DIR. Rebind under the root lock so
        # a changed tool hash cannot silently reuse the previous hash directory.
        stopped = subprocess.run(["sccache", "--stop-server"], env=self.env, capture_output=True)
        self.summary(f"sccache previous server stop status: {stopped.returncode}")
        self.call("sccache-start", ["sccache", "--start-server"])

    def format(self):
        self.py("format", "tools/format.py", "--check")
        self.py("architecture", "tools/check_architecture.py", ROOT)
        self.py("architecture-rules", "tools/test_architecture.py")
        self.py("shipping-rules", "tools/test_shipping.py")
        self.py("ci-contract", "tools/ci/test_ci.py")
        self.py("project-spike-contract", "tools/project_spike/test_spike.py")
        self.py("project-contract", "tools/projects/test_contract.py")
        for project_test in ["api", "commands", "configure"]:
            self.py("project-" + project_test, f"tools/projects/test_{project_test}.py")
        self.py("engine-only-contract", "tools/test_engine_only.py")
        self.py("tidy-selection-contract", "tools/test_clang_tidy.py")
        self.py("capture-replay-contract", "tools/presentation/test_capture.py")
        self.py("character-source", "examples/courtyard/tools/assets/generate_character.py", "--verify")
        self.py("courtyard-migration", "tools/projects/check_migration.py", "--engine", ROOT,
                "--project", ROOT / "examples/courtyard", "--output", self.run / "migration.json")
        self.py("skin-fixture-source", "tools/assets/generate_skin_fixture.py", "--verify")

    def compiler_cache(self):
        self.check_space(self.run)
        self.py("compiler-cache-dependencies", "tools/ci/test_compiler_cache.py", "--cmake", self.cmake, "--work", self.run)

    def shader_toolchain(self):
        self.check_space(self.shader_cache)
        self.py("shader-toolchain", "tools/shader_toolchain/build.py", "--provider", self.provider,
                "--jobs", self.args.jobs, "--cache-root", self.shader_cache,
                "--report-dir", self.run / "shader-toolchain")

    def project(self, preset):
        metadata = json.loads((self.build_dir(preset) / "somnium-project.json").read_text(encoding="utf-8"))
        if metadata["schema"] != 1 or metadata["id"] != "courtyard":
            raise RuntimeError("The CI example manifest was not configured")
        return metadata

    def project_script(self, name, script, *arguments, **options):
        self.py(name, "tools/projects/proof_script.py",
                ROOT / "examples/courtyard/tests" / script, *arguments, **options)

    def configure(self, preset, *, examples=True):
        self.check_space(self.build_dir(preset))
        if not self.compiler.is_file():
            raise RuntimeError("Shader CLI missing; run the shader-toolchain command first")
        command = [self.cmake, "--preset", preset, "-B", self.build_dir(preset),
                   "-DSOMNIUM_BUILD_EXAMPLES=" + ("ON" if examples else "OFF"),
                   "-DSOMNIUM_WARNINGS_AS_ERRORS=ON", "-DSDL_WAYLAND=OFF",
                   # Clang's SDL PCH changes with the run directory. MSVC cannot
                   # share generated-header dependencies across runs, so keeps PCH.
                   "-DCMAKE_DISABLE_PRECOMPILE_HEADERS=" + ("OFF" if SYSTEM == "Windows" else "ON"),
                   f"-DSOMNIUM_SHADERCROSS_EXECUTABLE={self.compiler}",
                   f"-DPython3_EXECUTABLE={sys.executable}",
                   "-DCMAKE_C_COMPILER_LAUNCHER=sccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=sccache"]
        if SYSTEM == "Windows":
            launcher = f"{sys.executable};{Path(__file__).with_name('msvc_cache.py').resolve()};{self.build_dir(preset)}"
            command += [f"-DCMAKE_C_COMPILER_LAUNCHER={launcher}", f"-DCMAKE_CXX_COMPILER_LAUNCHER={launcher}"]
        if SYSTEM == "Linux":
            command += ["-DCMAKE_C_COMPILER=clang-18", "-DCMAKE_CXX_COMPILER=clang++-18"]
        if SYSTEM == "Windows":
            command += ["-DCMAKE_POLICY_DEFAULT_CMP0141=NEW", "-DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded"]
        if preset == "asan-ubsan":
            command += ["-DSDL_X11_SHARED=OFF", "-DSOMNIUM_ENABLE_ITERATION=ON"]
        self.call("configure-" + (preset if examples else "engine-only"), command)
        if preset == "shipping":
            self.py("shipping-graph", "tools/check_shipping.py", self.build_dir(preset))

    def build(self, preset, *, report_name=None):
        self.check_space(self.build_dir(preset))
        before = compilation_metrics.snapshot(self.env)
        report_name = report_name or preset
        self.call("build-" + report_name, [self.cmake, "--build", self.build_dir(preset), "--parallel", self.args.jobs])
        metrics = compilation_metrics.write_report(self.run / "compilation" / (report_name + ".json"),
            before, compilation_metrics.snapshot(self.env), preset=preset, jobs=self.args.jobs,
            seconds=self.records[-1]["seconds"])
        self.summary(f"Compilation {preset}: {metrics['delta']}; jobs={self.args.jobs}; "
                     f"logical CPUs={metrics['logical_cpus']}; `{self.run / 'compilation' / (report_name + '.json')}`")
        if preset == "shipping":
            self.py("shipping-binary", "tools/check_shipping.py", self.build_dir(preset), "--verify-binary")
            self.project_script("courtyard-shipping", "shipping.py", "--build", self.build_dir(preset))
        if SYSTEM == "Windows":
            dependencies = subprocess.check_output(["ninja", "-C", self.build_dir(preset), "-t", "deps"],
                env=self.env, text=True, encoding="utf-8", errors="replace")
            count = msvc_dependencies(dependencies, self.build_dir(preset), ROOT)
            self.summary(f"{preset}: Ninja header dependencies belong to this checkout for {count} project objects")

    def ctest_batches(self, label, preset):
        command = [self.ctest, "--test-dir", self.build_dir(preset), "--output-on-failure", "--no-tests=error"]
        # Offline build contracts own separate temporary trees and do not use SDL devices.
        # Run only this pair concurrently; audio, snapshots and window timings stay serial.
        self.call(label + "-tools", command + ["-L", "^(fonts|shaders)$",
                  "--parallel", str(min(2, self.args.jobs))])
        excluded = ["fonts", "shaders"]
        if SYSTEM == "Windows" and self.args.window_mode == "service":
            excluded.append("window")
            self.summary("Window tests: **non validé** (session 0/service); manual proof required")
        self.call(label, command + ["-LE", "^(" + "|".join(excluded) + ")$"], window=True)

    def test(self, preset):
        self.ctest_batches("test-" + preset, preset)
        audio_path = self.build_dir(preset) / "audio-output.json"
        audio = json.loads(audio_path.read_text(encoding="utf-8"))
        self.summary(f"Audio {preset}: {audio['device_mix_exact_samples']} exact mixed samples, "
                     f"{audio['max_voices']} active voices, allocations C++/SDL "
                     f"{audio['steady_cpp_allocations']}/{audio['steady_sdl_allocations']}, "
                     f"injected underruns {audio['injected_underruns']}; `{audio_path}`")
        if preset == "shipping":
            project = self.project(preset)
            self.project_script("courtyard-package", "package.py", "--executable", project["host"],
                "--scene", Path(project["assets"]) / "scenes/courtyard.json",
                "--input", Path(project["assets"]) / "input/courtyard.json", window=True)
        if preset in ["iteration", "iteration-profiling"]:
            project = self.project(preset)
            lifecycle_path = self.run / ("courtyard-audio-lifecycle-" + preset + ".json")
            self.call("courtyard-audio-lifecycle-" + preset,
                [self.build_dir(preset) / "bin" / ("somnium_audio_lifecycle" + self.suffix),
                 project["modules"], project["assets"], lifecycle_path,
                 "scenes/courtyard.json", "input/courtyard.json"],
                env=dict(self.env, SDL_AUDIO_DRIVER="dummy"))
            lifecycle = json.loads(lifecycle_path.read_text(encoding="utf-8"))
            if lifecycle["status"] != "validated":
                raise RuntimeError("Audio lifecycle proof did not validate")
            for operation in lifecycle["operations"]:
                self.summary(f"Audio {preset} {operation['name']}: {operation['milliseconds']:.3f} ms, "
                             f"prefill {operation['prefill_frames']} frames, "
                             f"underruns {operation['underruns']}, silent frames {operation['silent_frames']}; `{lifecycle_path}`")
            exchange = lifecycle["module_exchange"]
            self.summary(f"Module exchange {preset}: {len(exchange['samples'])} real-game samples, "
                         f"p95 {exchange['p95_milliseconds']:.3f} ms, "
                         f"maximum {exchange['max_milliseconds']:.3f} ms, "
                         f"prefill {exchange['prefill_frames']} frames, "
                         f"{exchange['preserved_snapshots']} retained snapshots; `{lifecycle_path}`")
            measurement = json.loads((Path(project["reports"]) /
                "scenarios/snapshot-benchmark-report.json").read_text(encoding="utf-8"))["benchmark"]
            self.summary(f"Snapshot {preset}: 200 samples, p95 {measurement['p95_ms']:.3f} ms, "
                         f"restore p95 {measurement['restore_p95_ms']:.3f} ms, "
                         f"16 retained states {measurement['retained_16_bytes']} bytes; "
                         f"undo memory budget met: {measurement['undo_memory_budget_met']}")

    def tidy(self, scope=None, preset="iteration"):
        scope = scope or self.args.tidy_scope
        report = self.run / ("tidy-" + scope + "-selection.json")
        self.py("tidy-" + scope, "tools/run_clang_tidy.py", "--build", self.build_dir(preset),
                "--tool", self.tidy_tool, "--jobs", self.args.jobs, "--scope", scope,
                "--base-ref", self.args.tidy_base, "--report", report)
        result = json.loads(report.read_text(encoding="utf-8"))
        if result["status"] != "validated":
            raise RuntimeError("clang-tidy selection was not analyzed")
        self.summary(f"clang-tidy {result['scope']}: {result['selected_count']}/{result['source_count']} sources; "
                     f"base {result.get('base_commit', 'full checkpoint')}; reason {result.get('reason')}; `{report}`")

    def sanitizers(self):
        if SYSTEM != "Linux":
            raise RuntimeError("The required sanitizer job runs on Linux")
        self.configure("asan-ubsan")
        self.build("asan-ubsan")
        env = dict(self.env, ASAN_OPTIONS="detect_leaks=1:halt_on_error=1", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
        self.py("sanitizers", "tools/run_sanitizers.py", "--build-dir", self.build_dir("asan-ubsan"), env=env)

    def gpu_environment(self, backend):
        env = dict(self.env)
        if backend == "vulkan":
            sdk = self.root / "tools/vulkan" / PINS["vulkan_sdk"]
            layers = list(sdk.rglob("VkLayer_khronos_validation.json"))
            if len(layers) != 1:
                raise RuntimeError(f"Pinned SDK validation layer missing or ambiguous: {sdk}")
            env.update(VK_LAYER_PATH=str(layers[0].parent), VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation",
                       VK_KHRONOS_VALIDATION_VALIDATE_SYNC="1", VK_LOADER_DEBUG="layer")
            if SYSTEM == "Linux":
                icds = list(Path("/usr/share/vulkan/icd.d").glob("lvp_icd*.json"))
                if len(icds) != 1:
                    raise RuntimeError("Exactly one lavapipe ICD required")
                env["VK_DRIVER_FILES"] = str(icds[0])
                env["LD_LIBRARY_PATH"] = str(sdk / "x86_64/lib") + os.pathsep + env.get("LD_LIBRARY_PATH", "")
        return env

    def gpu(self, backend, preset="debug"):
        env = self.gpu_environment(backend)
        for test, executable in [("d5", "somnium_gpu_offscreen"), ("cube", "somnium_renderer_offscreen"), ("scene", "somnium_scene_offscreen")]:
            output = self.run / (test + "-" + backend)
            arguments = ["--test", test, "--executable", self.build_dir(preset) / "bin" / (executable + self.suffix),
                         "--backend", backend, "--output", output]
            if SYSTEM == "Darwin":
                arguments += ["--allow-unavailable"]
            self.py(test + "-" + backend, "tools/gpu/run.py", *arguments, env=env, window=True)
            report = json.loads((output / "result.json").read_text(encoding="utf-8"))
            if SYSTEM == "Windows" and "6600M" not in report.get("device", {}).get("device", ""):
                raise RuntimeError("Windows GPU proof did not use Radeon RX 6600M")
            self.summary(f"{test} {backend}: **{report['status']}** — `{output}`")
            # Hosted macOS disks disappear after the job. Preserve only the three
            # small scene images in ordinary logs, without an artifact service.
            if SYSTEM == "Darwin" and test == "scene":
                for name in ["previous", "actual", "current"]:
                    path = output / (name + ".png")
                    if path.exists():
                        data = path.read_bytes()
                        if len(data) > 1024 * 1024:
                            raise RuntimeError("Scene log capture exceeds 1 MiB")
                        print("SOMNIUM_SCENE_IMAGE " + json.dumps({"name": path.name,
                              "sha256": hashlib.sha256(data).hexdigest(),
                              "base64": base64.b64encode(data).decode("ascii")}), flush=True)
        if SYSTEM in ["Windows", "Linux"]:
            output = self.run / ("ui-" + backend)
            self.py("ui-" + backend, "tools/gpu/run_ui.py", "--executable",
                    self.build_dir(preset) / "bin" / ("somnium_ui_offscreen" + self.suffix),
                    "--backend", backend, "--output", output, env=env, window=True)
            report = json.loads((output / "result.json").read_text(encoding="utf-8"))
            if SYSTEM == "Windows" and "6600M" not in report.get("device", {}).get("device", ""):
                raise RuntimeError("UI proof did not use Radeon RX 6600M")
            self.summary(f"UI {backend}: **{report['status']}** — `{output}`")
            output = self.run / ("game-ui-" + backend)
            self.py("game-ui-" + backend, "tools/gpu/run_game_ui.py", "--executable",
                    self.project(preset)["composition_host"],
                    "--backend", backend, "--output", output, "--assets", self.project(preset)["assets"],
                    "--scenario", ROOT / "examples/courtyard/tests/composition.json", "--min-quads", "25", env=env, window=True)
            self.summary(f"Real game UI {backend}: **validé** — zero steady C++ allocations; paired composition timings — `{output}`")
            output = self.run / ("skinning-" + backend)
            self.py("skinning-" + backend, "tools/gpu/run_skinning.py", "--executable",
                    self.build_dir(preset) / "bin" / ("somnium_skinning_offscreen" + self.suffix),
                    "--backend", backend, "--output", output, env=env, window=True)
            report = json.loads((output / "result.json").read_text(encoding="utf-8"))
            if SYSTEM == "Windows" and "6600M" not in report.get("device", {}).get("device", ""):
                raise RuntimeError("Skinning proof did not use Radeon RX 6600M")
            self.summary(f"skinning {backend}: **{report['status']}** — `{output}`")
            output = self.run / ("third-party-" + backend)
            self.py("third-party-" + backend, "tools/gpu/run_third_party.py", "--executable",
                    self.build_dir(preset) / "bin" / ("somnium_third_party_offscreen" + self.suffix),
                    "--backend", backend, "--output", output, env=env, window=True)
            report = json.loads((output / "result.json").read_text(encoding="utf-8"))
            if SYSTEM == "Windows" and "6600M" not in report.get("device", {}).get("device", ""):
                raise RuntimeError("Third-party proof did not use Radeon RX 6600M")
            self.summary(f"third-party {backend}: **{report['status']}** — `{output}`")
        self.call("composition-" + backend, [self.build_dir(preset) / "bin" / ("somnium_gpu_capabilities" + self.suffix), backend,
                  self.run / ("composition-" + backend + ".json")], env=env, window=True)
        log = (self.logs / ("composition-" + backend + ".log")).read_text(encoding="utf-8")
        sys.path.insert(0, str(ROOT / "tools/gpu"))
        sys.path.insert(0, str(ROOT))
        from tools.gpu.run import native_validation_error
        if native_validation_error(log) or "COMPOSITION_PROBE_COMPLETE" not in log:
            raise RuntimeError("Composition probe missing or native validation diagnostic")

    def captures(self, backend, preset="debug"):
        if preset == "shipping":
            self.title_captures(backend, preset)
            return
        output = self.run / ("presentation-" + backend)
        if SYSTEM == "Windows" and self.args.window_mode == "service":
            output.mkdir(exist_ok=True)
            (output / "result.json").write_text(json.dumps({"status": "non validé", "reason": "Session 0/service; manual proof required"}), encoding="utf-8")
            self.summary("Presentation: **non validé** (service mode)")
            return
        arguments = ["--executable", self.project(preset)["host"],
                     "--output", output, "--backend", backend, "--assets", self.project(preset)["assets"],
                     "--scenario", ROOT / "examples/courtyard/tests/presentation/courtyard.json",
                     "--scene", "scenes/courtyard.json", "--input", "input/courtyard.json"]
        try:
            self.py("capture-" + backend, "tools/presentation/capture.py", *arguments, env=self.gpu_environment(backend), window=True)
            if SYSTEM in ["Windows", "Linux"]:
                self.py("animation-capture-" + backend, "tools/presentation/capture.py",
                        "--executable", self.project(preset)["host"],
                        "--output", self.run / ("animation-" + backend), "--backend", backend,
                        "--scenario", ROOT / "examples/courtyard/tests/presentation/animation.json",
                        "--assets", self.project(preset)["assets"], "--scene", "scenes/courtyard.json",
                        "--input", "input/courtyard.json",
                        env=self.gpu_environment(backend), window=True)
                self.title_captures(backend, preset)
        finally:
            # Hosted disks are ephemeral. Retain produced frames even if comparison fails.
            if SYSTEM == "Darwin":
                for path in sorted(output.glob("*.png")):
                    data = path.read_bytes()
                    if len(data) > 2 * 1024 * 1024:
                        raise RuntimeError("Presentation log capture exceeds 2 MiB")
                    print("SOMNIUM_PRESENTATION_IMAGE " + json.dumps({"name": path.name,
                          "sha256": hashlib.sha256(data).hexdigest(),
                          "base64": base64.b64encode(data).decode("ascii")}), flush=True)

    def title_captures(self, backend, preset="shipping"):
        if SYSTEM == "Windows" and self.args.window_mode == "service":
            self.summary("Title captures: **non validé** (session 0/service)")
            return
        output = self.run / ("title-" + preset + "-" + backend)
        arguments = ["--executable", self.project(preset)["host"],
                     "--output", output, "--backend", backend]
        arguments += ["--shipping"] if preset == "shipping" else ["--single-size"]
        arguments += ["--gpu-debug", "on" if preset in ["debug", "iteration"] else "off"]
        self.project_script("title-" + preset + "-" + backend, "presentation/title.py", *arguments,
                env=self.gpu_environment(backend), window=True)
        self.summary(f"Title {preset} {backend}: **validé** — engine capture after encoding — `{output}`")

    def iteration_proof(self, backend=None):
        backend = backend or self.args.backend
        output = self.run / ("iteration-" + backend)
        if SYSTEM == "Windows" and self.args.window_mode == "service":
            output.mkdir(exist_ok=True)
            (output / "result.json").write_text(json.dumps(
                {"status": "non validé", "reason": "Session 0/service; interactive proof required"}), encoding="utf-8")
            self.summary("Iteration captures: **non validé** (service mode)")
            return
        self.project_script("iteration-" + backend, "iteration/prove.py",
                "--executable", self.project("iteration")["host"],
                "--backend", backend, "--output", output,
                env=self.gpu_environment(backend), window=True)
        self.summary(f"Edition, atomic save, Stop and process restart {backend}: **validé** — {output}")

    def playable_authoring(self, backend=None):
        backend = backend or self.args.backend
        output = self.run / ("playable-authoring-" + backend)
        self.project_script("playable-authoring-" + backend, "iteration/author_playable.py",
                "--executable", self.project("iteration")["host"],
                "--backend", backend, "--output", output, "--verify",
                env=self.gpu_environment(backend), window=True)
        self.summary(f"Playable level authored and saved by editor: **validated** {backend} — `{output}`")

    def playable_captures(self, backend=None):
        backend = backend or self.args.backend
        output = self.run / ("playable-shipping-" + backend)
        self.project_script("playable-shipping-" + backend, "presentation/playable.py",
                "--executable", self.project("shipping")["host"],
                "--backend", backend, "--output", output,
                env=self.gpu_environment(backend), window=True)
        self.summary(f"Shipping default playable, keyboard/mouse + gamepad, 720p/1080p: **validated** {backend} — `{output}`")

    def shader_reload_proof(self, backend=None):
        backend = backend or self.args.backend
        output = self.run / ("shader-reload-" + backend)
        self.py("shader-reload-" + backend, "tools/shaders/prove_reload.py",
                "--executable", self.build_dir("iteration") / "bin" / ("somnium_shader_reload_offscreen" + self.suffix),
                "--backend", backend, "--output", output, env=self.gpu_environment(backend), window=True)
        report = json.loads((output / "result.json").read_text(encoding="utf-8"))
        if SYSTEM == "Windows" and any("6600M" not in value.get("device", "") for value in report["formats"].values()):
            raise RuntimeError("Windows shader reload proof did not use Radeon RX 6600M")
        self.summary(f"Shader reload {backend}: **validé** — 96 exact images, static/skinned, lighting/winding and UNORM/sRGB, invalid/layout/palette rollback and recovery — `{output}`")
        if SYSTEM in ["Windows", "Linux"]:
            output = self.run / ("ui-shader-reload-" + backend)
            self.py("ui-shader-reload-" + backend, "tools/shaders/prove_ui_reload.py",
                    "--executable", self.build_dir("iteration") / "bin" / ("somnium_shader_reload_offscreen" + self.suffix),
                    "--backend", backend, "--output", output, env=self.gpu_environment(backend), window=True)
            report = json.loads((output / "result.json").read_text(encoding="utf-8"))
            if SYSTEM == "Windows" and "6600M" not in report.get("device", ""):
                raise RuntimeError("UI shader reload did not use Radeon RX 6600M")
            self.summary(f"UI shader reload {backend}: **validé** — linear composition, invalid/layout rollback and recovery — `{output}`")

    def pipeline(self):
        # One job per OS: cheap checks first; profiling belongs to checkpoint_validation.
        self.doctor()
        self.format()
        self.cache_server()
        self.compiler_cache()
        # The actual game-module CPU proof now replaces the isolated spike here.
        self.shader_toolchain()
        self.configure("debug")
        self.build("debug")
        self.test("debug")
        backends = {"Windows": ["direct3d12", "vulkan"], "Linux": ["vulkan"], "Darwin": ["metal"]}[SYSTEM]
        if SYSTEM == "Darwin" and os.getenv("SOMNIUM_MACOS_RUNNER") != "macos-15":
            backends = []
            self.summary("Metal: **non validé** on this build-only host; the independent macos-15 job probes Metal")
        for backend in backends:
            self.gpu(backend)
            # Engine readback is independent of desktop overlap/focus and injects no OS input.
            # A usable window/swapchain is still required, as for the existing window tests.
            self.captures(backend)
        self.engine_only()
        self.configure("iteration")
        self.build("iteration")
        self.test("iteration")
        for backend in backends:
            self.shader_reload_proof(backend)
            self.iteration_proof(backend)
            if SYSTEM in ["Windows", "Linux"]:
                self.gameplay_proof(backend)
                self.title_captures(backend, "iteration")
                self.playable_authoring(backend)
        if SYSTEM == "Linux":
            self.tidy("changed")
        for preset in ["release", "shipping"]:
            self.configure(preset)
            self.build(preset)
            self.test(preset)
            if preset == "shipping" and SYSTEM in ["Windows", "Linux"]:
                for backend in backends:
                    self.title_captures(backend, preset)
                    self.playable_captures(backend)
        if SYSTEM == "Linux":
            self.sanitizers()
        if SYSTEM in ["Windows", "Linux"]:
            self.project_spike()
            self.project_facade()
            self.project_copy()
        self.call("sccache-statistics", ["sccache", "--show-stats"])

    def engine_only(self):
        if self.args.operation == "engine-only":
            self.doctor()
            self.cache_server()
            self.shader_toolchain()
        # Reuse engine objects afterwards, but first generate/build/test a graph
        # with no example targets at all. The example build is a separate step.
        self.configure("iteration", examples=False)
        self.build("iteration", report_name="engine-only")
        self.py("engine-only-graph", "tools/check_engine_only.py", self.build_dir("iteration"))
        self.ctest_batches("test-engine-only", "iteration")
        self.summary("Engine-only iteration: graph, build and all autonomous CTest fixtures validated without examples")

    def project_spike(self):
        if self.args.operation == "project-spike":
            self.doctor()
            self.cache_server()
            self.shader_toolchain()
        self.check_space(self.build_dir("project-spike"))
        source = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        output = self.run / "project-spike"
        extra = ["--no-compiler-cache"] if getattr(self.args, "spike_no_compiler_cache", False) else []
        self.py("project-spike", "tools/project_spike/run.py", "--engine", ROOT,
                "--sha", source, "--work", self.build_dir("project-spike"),
                "--output", output, "--cmake", self.cmake,
                "--shadercross", self.compiler, "--jobs", self.args.jobs,
                "--ci-root", self.root, "--ci-run", self.run, *extra)
        result = json.loads((output / "result.json").read_text(encoding="utf-8"))
        if result["status"] != "success" or len(result["cases"]) != 4:
            raise RuntimeError("External project comparison was not validated")
        for case in result["cases"]:
            self.summary(f"Project spike {case['preset']}/{case['provider']}: "
                         f"{json.dumps(case['steps'])}")
        self.summary(f"Pinned sources and relocated installed engine: four external project cases validated; `{output}`")

    def project_facade(self):
        if self.args.operation == "project-facade":
            self.doctor()
            self.cache_server()
            self.shader_toolchain()
        self.check_space(self.build_dir("project-facade"))
        backend = "direct3d12" if SYSTEM == "Windows" else "vulkan"
        output = self.run / "project-facade"
        self.py("project-facade", "tools/projects/prove.py", "--engine", ROOT,
                "--work", self.build_dir("project-facade"), "--output", output,
                "--cmake", self.cmake, "--shadercross", self.compiler,
                "--compiler-launcher", "sccache", "--jobs", self.args.jobs,
                "--backend", backend, env=self.gpu_environment(backend), window=True)
        result = json.loads((output / "result.json").read_text(encoding="utf-8"))
        if result["status"] != "validated":
            raise RuntimeError("Public project facade proof was not validated")
        self.summary(f"Public project facade: create/build/test/open and IDE presets validated outside the engine; `{output}`")

    def project_copy(self):
        if self.args.operation == "project-copy":
            self.doctor()
            self.cache_server()
            self.shader_toolchain()
        self.check_space(self.build_dir("project-copy"))
        output = self.run / "project-copy"
        self.py("project-copy", "tools/projects/prove_copy.py", "--engine", ROOT,
                "--project", ROOT / "examples/courtyard", "--work", self.build_dir("project-copy"),
                "--output", output, "--cmake", self.cmake, "--shadercross", self.compiler,
                "--compiler-launcher", "sccache", "--jobs", self.args.jobs)
        result = json.loads((output / "result.json").read_text(encoding="utf-8"))
        if result["status"] != "validated":
            raise RuntimeError("The copied courtyard did not pass its external CPU proof")
        self.summary(f"Copied courtyard outside engine: iteration/shipping and all CPU tests validated; `{output}`")

    def audio_latency(self):
        if os.getenv("GITHUB_ACTIONS") == "true":
            raise RuntimeError("Real-device latency is a local explicit operation")
        self.doctor()
        preset = self.args.preset
        self.configure(preset)
        directory = self.build_dir(preset)
        self.check_space(directory)
        self.call("audio-latency-build", [self.cmake, "--build", directory, "--parallel",
                  self.args.jobs, "--target", "somnium_audio_output"])
        output = self.run / "audio-latency"
        output.mkdir(exist_ok=True)
        executable = directory / "bin" / ("somnium_audio_output" + self.suffix)
        environment = dict(self.env)
        environment.pop("SDL_AUDIO_DRIVER", None)
        environment.pop("SDL_AUDIODRIVER", None)
        result = output / "result.json"
        self.call("audio-latency", [executable, "real", result], env=environment)
        report = json.loads(result.read_text(encoding="utf-8"))
        if report.get("status") != "validated" or report.get("mode") != "real":
            raise RuntimeError("Integrated real-device audio proof was not validated")
        provenance = {"version": 1, "preset": preset,
            "binary_sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
            "report_sha256": hashlib.sha256(result.read_bytes()).hexdigest(),
            "scope": "play/refill to SDL postmix; not acoustic output"}
        (output / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n", encoding="utf-8")
        self.summary(f"Integrated real-device audio latency: **validated** (software only) — `{output}`")

    def iteration_profiling(self):
        self.doctor()
        self.cache_server()
        self.compiler_cache()
        self.shader_toolchain()
        self.configure("iteration-profiling")
        self.build("iteration-profiling")
        self.test("iteration-profiling")
        self.tracy_module_proof()
        self.summary("Iteration + Tracy: CPU contracts, Play/Edit windows and connected real module exchange; GPU validation remains in the required Debug jobs")

    def checkpoint_validation(self):
        # The existing shared-engine proof remains usable on its own. This checkpoint
        # also covers the static profiling configuration and complete Linux analysis.
        self.iteration_profiling()
        self.configure("profiling")
        self.build("profiling")
        self.test("profiling")
        if SYSTEM == "Linux":
            self.tidy("full", "iteration-profiling")
        self.summary("Checkpoint: static/shared profiling and complete Linux clang-tidy validated")

    def gameplay_proof(self, backend):
        if SYSTEM == "Windows" and self.args.window_mode == "service":
            self.summary("Gameplay presentation: **non validé** in session 0; interactive proof required")
            return
        output = self.run / ("gameplay-" + backend)
        self.project_script("gameplay-" + backend, "gameplay/prove.py",
                "--executable", self.project("iteration")["host"],
                "--backend", backend, "--output", output, env=self.gpu_environment(backend), window=True)
        self.summary(f"Gameplay exchange in one sandbox process: **validated** {backend} — `{output}`")

    def tracy_module_proof(self):
        build = self.build_dir("iteration-profiling")
        cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
        source = re.search(r"^Tracy_SOURCE_DIR:[^=]+=(.+)$", cache, re.MULTILINE)
        if not source:
            raise RuntimeError("Pinned Tracy source missing from configured build")
        install = self.root / "cache/tracy-tools" / key("cmake/Dependencies.cmake",
            "tools/tracy/CMakeLists.txt", "tools/ci/toolchain.json")
        capture = install / "bin" / ("tracy-capture" + self.suffix)
        exporter = install / "bin" / ("tracy-csvexport" + self.suffix)
        if not capture.is_file() or not exporter.is_file():
            tools_build = self.run / "build/tracy-tools"
            self.check_space(tools_build)
            command = [self.cmake, "-S", ROOT / "tools/tracy", "-B", tools_build, "-G", "Ninja",
                f"-DSOMNIUM_TRACY_SOURCE={source.group(1).strip()}", f"-DCMAKE_INSTALL_PREFIX={install}",
                "-DCMAKE_C_COMPILER_LAUNCHER=sccache", "-DCMAKE_CXX_COMPILER_LAUNCHER=sccache"]
            if SYSTEM == "Linux":
                command += ["-DCMAKE_C_COMPILER=clang-18", "-DCMAKE_CXX_COMPILER=clang++-18"]
            self.call("tracy-tools-configure", command)
            self.call("tracy-tools-build", [self.cmake, "--build", tools_build, "--parallel", self.args.jobs])
            self.call("tracy-tools-install", [self.cmake, "--install", tools_build])
        output = self.run / "gameplay-tracy"
        self.py("gameplay-tracy", "tools/gameplay/tracy_proof.py", "--capture", capture,
                "--exporter", exporter, "--host", self.project("iteration-profiling")["cpu_host"],
                "--modules", self.project("iteration-profiling")["modules"],
                "--assets", self.project("iteration-profiling")["assets"],
                "--products", self.project("iteration-profiling")["products"],
                "--scenario", ROOT / "examples/courtyard/tests/tracy.json", "--output", output)
        self.summary(f"Tracy connected: both real game generations validated — `{output}`; "
                     "the engine module transaction test covers the 64-image capacity")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=["doctor", "format", "compiler-cache", "shader-toolchain", "audio-latency", "configure", "build", "test", "tidy", "sanitizers", "gpu", "captures", "title-captures", "playable-authoring", "playable-captures", "iteration-proof", "shader-reload-proof", "gameplay-proof", "engine-only", "project-spike", "project-facade", "project-copy", "pipeline", "iteration-profiling", "checkpoint-validation", "cleanup"])
    parser.add_argument("--root", type=Path, default=Path(os.environ.get("SOMNIUM_CI_ROOT", "C:/SomniumCI" if SYSTEM == "Windows" else str(Path.home() / "somnium-ci"))))
    parser.add_argument("--run-id", default=os.getenv("GITHUB_RUN_ID", "local-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S") + "-" + uuid.uuid4().hex[:6]) + "-" + os.getenv("GITHUB_RUN_ATTEMPT", "1"))
    parser.add_argument("--preset", choices=PRESETS, default="debug")
    parser.add_argument("--backend", choices=["vulkan", "direct3d12", "metal"], default="direct3d12" if SYSTEM == "Windows" else "metal" if SYSTEM == "Darwin" else "vulkan")
    parser.add_argument("--window-mode", choices=["interactive", "service"], default="interactive")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--tidy-scope", choices=["changed", "full"], default="changed")
    parser.add_argument("--tidy-base", default="origin/main")
    parser.add_argument("--spike-no-compiler-cache", action="store_true",
                        help="Measure project spike builds without CMake compiler launchers")
    args = parser.parse_args()
    if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,79}", args.run_id) or args.jobs < 1:
        parser.error("Unsafe run id or invalid job count")
    runner = Runner(args)
    started = time.monotonic()
    status = "failure"
    with exclusive(runner.root / "operation.lock"), exclusive(runner.run / "active.lock"):
        try:
            clean_runs(runner.root, runner.run, PINS["retention_days"])
            clean_builds(runner.root, runner.run,
                         minimum_free=MIN_FREE_BYTES if args.operation == "cleanup" else 0,
                         summary=runner.summary)
            (runner.run / "run.json").write_text(json.dumps({"owner": "somnium-ci", "status": "running", "operation": args.operation}), encoding="utf-8")
            if args.operation in ["build", "sanitizers", "compiler-cache", "audio-latency"]:
                runner.cache_server()
            if args.operation in ["configure", "build", "test"]:
                getattr(runner, args.operation)(args.preset)
            elif args.operation in ["gpu", "captures", "title-captures"]:
                getattr(runner, args.operation.replace("-", "_"))(args.backend, args.preset)
            elif args.operation in ["gameplay-proof", "playable-authoring", "playable-captures"]:
                getattr(runner, args.operation.replace("-", "_"))(args.backend)
            elif args.operation != "cleanup":
                getattr(runner, args.operation.replace("-", "_"))()
            status = "success"
        finally:
            data = {"owner": "somnium-ci", "operation": args.operation, "status": status,
                    "source": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                    "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT, text=True).strip()),
                    "os": SYSTEM, "records": runner.records, "elapsed_seconds": round(time.monotonic() - started, 3),
                    "finished": datetime.now(timezone.utc).isoformat()}
            (runner.run / "run.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
            runner.summary(f"**{status}**: {args.operation}. Evidence retained locally: `{runner.run}`")
            runner.summary(f"Total: {data['elapsed_seconds']:.3f} seconds; required warm per-push objective: < 3000 seconds per runner")


if __name__ == "__main__":
    main()
