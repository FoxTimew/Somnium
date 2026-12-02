#!/usr/bin/env python3
"""Regression checks for destructive retention boundaries and CI trust guards.
These tests run without network, GitHub or a graphics device.
"""
import json
import hashlib
import os
import shutil
import socket
import sys
from pathlib import Path
import tempfile
import time
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch
import urllib.error

import run
import provision
import storage
import compilation_metrics
import benchmark_compilation
import msvc_cache
sys.path.insert(0, str(run.ROOT / "tools/gameplay"))
import tracy_proof


class CompilerDependencyTests(unittest.TestCase):
    def test_msvc_non_ascii_paths_preserve_native_dependency_output(self):
        self.assertTrue(msvc_cache.preserves_output(['cl', '/Iinclude', 'main.cpp'],
                                                   'C:/build', 'C:/project', {}))
        cases = [(['cl', '/Iinclude', 'main.cpp'], 'C:/build été', 'C:/project', {}),
                 (['cl', '/Iinclude', 'main.cpp'], 'C:/build', 'C:/Projet été', {}),
                 (['cl', '/IC:/Headers été', 'main.cpp'], 'C:/build', 'C:/project', {}),
                 (['cl', 'main.cpp'], 'C:/build', 'C:/project', {'INCLUDE': 'C:/SDK été'}),
                 (['cl', 'main.cpp'], 'C:/build', 'C:/project', {'EXTERNAL_INCLUDE': 'C:/SDK été'})]
        for arguments, build, cwd, environment in cases:
            self.assertFalse(msvc_cache.preserves_output(arguments, build, cwd, environment))

    def test_msvc_generated_includes_are_isolated_but_source_headers_share_cache(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            build = root / "build"
            self.assertTrue(msvc_cache.generated_includes(["/I" + str(build / "generated")], build))
            self.assertTrue(msvc_cache.generated_includes(["-external:I" + str(build / "revision")], build))
            self.assertTrue(msvc_cache.generated_includes(["/I", str(build / "with space")], build))
            self.assertTrue(msvc_cache.generated_includes(["@arguments.rsp"], build))
            self.assertFalse(msvc_cache.generated_includes(["/I" + str(root / "source"), "/Fo" + str(build / "obj")], build))
            self.assertFalse(msvc_cache.generated_includes(["-I" + str(root / "build-other")], build))

    def test_preset_cache_delta_distinguishes_empty_build_and_restart(self):
        def sample(hits, misses, requests):
            return {"stats": {"compile_requests": requests, "requests_not_cacheable": 0,
                "compile_fails": 0, "cache_hits": {"counts": {"C/C++": hits}},
                "cache_misses": {"counts": {"C/C++": misses}}}}
        before = sample(10, 5, 15)
        delta = compilation_metrics.difference(before, sample(13, 6, 19))
        self.assertEqual(delta["hits"], 3)
        self.assertEqual(delta["misses"], 1)
        self.assertEqual(delta["hit_percent"], 75)
        self.assertIsNone(compilation_metrics.difference(before, before)["hit_percent"])
        with self.assertRaisesRegex(RuntimeError, "restarted"):
            compilation_metrics.difference(before, sample(0, 0, 0))

    def test_benchmark_redirects_objects_and_debug_database_only(self):
        path = Path("isolated/object.obj")
        self.assertEqual(benchmark_compilation.redirect(["cl", "/Foold.obj", "/Fdold.pdb", "/Iinclude", "source.cpp"], path),
                         ["cl", "/Fo" + str(path), "/Fd" + str(path.with_suffix(".pdb")), "/Iinclude", "source.cpp"])
        self.assertEqual(benchmark_compilation.redirect(["clang++", "-o", "old.o", "-g", "source.cpp"], path),
                         ["clang++", "-o", str(path), "-g", "source.cpp"])
        with self.assertRaisesRegex(RuntimeError, "no object"):
            benchmark_compilation.redirect(["cl", "source.cpp"], path)

    def test_cached_header_must_belong_to_current_checkout(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "checkout"
            build = root / "build"
            source.mkdir()
            build.mkdir()
            report = "engine/scene/test.obj: #deps 1, deps mtime 42 (VALID)\n"
            local = report + "    ../checkout/engine/scene/include/somnium/scene/world.hpp\n"
            self.assertEqual(run.msvc_dependencies(local, build, source), 1)
            foreign = report + "    ../other/engine/scene/include/somnium/scene/world.hpp\n"
            with self.assertRaisesRegex(RuntimeError, "another checkout"):
                run.msvc_dependencies(foreign, build, source)
            with self.assertRaisesRegex(RuntimeError, "lost project header"):
                run.msvc_dependencies(report.replace("#deps 1", "#deps 0"), build, source)

    def test_headerless_object_requires_matching_current_source_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            build, source = root / 'build', root / 'checkout'
            build.mkdir()
            source.mkdir()
            cpp = source / 'fixture.cpp'
            cpp.write_text('// No includes: a deliberately incomplete native module.\nint unrelated() { return 17; }\n')
            report = 'engine/runtime/fixture.obj: #deps 0, deps mtime 42 (VALID)\n'
            database = build / 'compile_commands.json'
            entry = dict(file=str(cpp), directory=str(build), output='engine/runtime/fixture.obj')
            database.write_text(json.dumps([entry]))
            self.assertEqual(run.msvc_dependencies(report, build, source), 1)
            cpp.write_text('#include <limits>\nint unrelated() { return 17; }\n')
            with self.assertRaisesRegex(RuntimeError, 'lost project header'):
                run.msvc_dependencies(report, build, source)
            cpp.write_text('int unrelated() { return 17; }\n')
            entry['output'] = 'another.obj'
            database.write_text(json.dumps([entry]))
            with self.assertRaisesRegex(RuntimeError, 'lost project header'):
                run.msvc_dependencies(report, build, source)


class StorageTests(unittest.TestCase):
    @staticmethod
    def build(root, name, age=0, owner="somnium-ci"):
        directory = root / "runs" / name
        build = directory / "build" / "debug"
        build.mkdir(parents=True)
        (directory / "run.json").write_text(json.dumps({"owner": owner}))
        stamp = time.time() - age * 86400
        os.utime(directory / "run.json", (stamp, stamp))
        (build / "object.o").write_bytes(b"x" * 1000)
        (build / "Testing").mkdir()
        (build / "Testing/LastTest.log").write_text("retained test journal")
        (build / "iteration-benchmark.json").write_text('{"samples":200}')
        (directory / "capture.png").write_bytes(b"retained image")
        return directory

    def test_age_purges_builds_but_preserves_current_worktrees_and_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            current = self.build(root, "current", age=10)
            old = self.build(root, "old", age=3)
            recent = self.build(root, "recent")
            foreign = self.build(root, "foreign", age=10, owner="other")
            misplaced = self.build(root, "worktree", age=10)
            (misplaced / "build/debug/.git").write_text("gitdir: user-owned")
            checkout = root / "checkouts/work/build"
            checkout.mkdir(parents=True)
            storage.clean_builds(root, current, summary=lambda _: None)
            self.assertFalse((old / "build").exists())
            self.assertEqual((old / "capture.png").read_bytes(), b"retained image")
            archives = list((old / "logs/retired-builds").glob("build-*/debug"))
            self.assertEqual(len(archives), 1)
            archive = archives[0]
            self.assertEqual((archive / "Testing/LastTest.log").read_text(), "retained test journal")
            self.assertTrue((archive / "iteration-benchmark.json").is_file())
            for path in [current / "build", recent / "build", foreign / "build", misplaced / "build", checkout]:
                self.assertTrue(path.exists())
            self.assertEqual(storage.clean_builds(root, current, summary=lambda _: None), 0)
            os.utime(misplaced / "run.json", (0, 0))
            run.clean_runs(root, current, 14)
            self.assertTrue((misplaced / "build/debug/.git").is_file())

    def test_quota_removes_oldest_even_within_evidence_retention(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            old = self.build(root, "first", age=1)
            new = self.build(root, "second")
            storage.clean_builds(root, root / "runs/current", quota=1500, summary=lambda _: None)
            self.assertFalse((old / "build").exists())
            self.assertTrue((new / "build").is_dir())

    def test_free_space_pressure_and_failure_name_directory_and_cleanup(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            old = self.build(root, "old")
            usage = shutil.disk_usage(root)._replace(free=0)
            with patch.object(storage.shutil, "disk_usage", return_value=usage):
                storage.clean_builds(root, root / "runs/current", minimum_free=1, summary=lambda _: None)
                self.assertFalse((old / "build").exists())
                with self.assertRaisesRegex(RuntimeError, "cleanup --root") as error:
                    storage.require_space(root / "build/debug", f'cleanup --root "{root}"')
                self.assertIn(str((root / "build/debug").resolve()), str(error.exception))
                self.assertIn("12 GiB", str(error.exception))

    def test_busy_run_is_never_purged(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            busy = self.build(root, "busy", age=4)
            with storage.exclusive(busy / "active.lock"):
                storage.clean_builds(root, root / "runs/current", quota=0, summary=lambda _: None)
            self.assertTrue((busy / "build").is_dir())

    def test_archival_failure_preserves_build_and_evidence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            old = self.build(root, "old", age=4)
            with patch.object(storage.shutil, "copy2", side_effect=OSError("archive unavailable")):
                with self.assertRaisesRegex(OSError, "archive unavailable"):
                    storage.clean_builds(root, root / "runs/current", summary=lambda _: None)
            self.assertTrue((old / "build/debug/Testing/LastTest.log").is_file())

    def test_build_and_doctor_stop_before_any_process_on_low_space(self):
        runner = object.__new__(run.Runner)
        runner.build_dir = lambda preset: Path("ci/runs/current/build") / preset
        runner.check_space = lambda path: storage.require_space(path, "cleanup --root ci")
        with patch.object(storage.shutil, "disk_usage", return_value=shutil.disk_usage(Path.cwd())._replace(free=0)):
            with self.assertRaisesRegex(RuntimeError, "before build"):
                runner.build("debug")
            runner.run = Path("ci/runs/current")
            with self.assertRaisesRegex(RuntimeError, "before build"):
                runner.doctor()

    @unittest.skipIf(os.name == "nt", "Creating symlinks requires a privilege on Windows")
    def test_root_alias_is_normalized_but_build_links_never_escape(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder) / "physical"
            current = self.build(root, "current", age=4)
            alias = Path(folder) / "alias"
            alias.symlink_to(root, target_is_directory=True)
            outside = Path(folder) / "outside"
            outside.mkdir()
            (outside / "keep.log").write_text("untouched")
            old = self.build(root, "old", age=4)
            (old / "build/debug/nested").symlink_to(outside, target_is_directory=True)
            escaped = self.build(root, "escape", age=4)
            shutil.rmtree(escaped / "build")
            (escaped / "build").symlink_to(outside, target_is_directory=True)
            storage.clean_builds(alias, alias / "runs/current", quota=0, summary=lambda _: None)
            self.assertTrue((current / "build").is_dir())
            self.assertTrue((escaped / "build").is_symlink())
            self.assertEqual((outside / "keep.log").read_text(), "untouched")


class DownloadTests(unittest.TestCase):
    def test_lunarg_403_retries_and_reuses_verified_cache(self):
        payload = b"verified SDK archive"
        url = "https://sdk.lunarg.com/sdk/download/1.4/linux/sdk.tar.xz"
        pin = {"url": url, "sha256": hashlib.sha256(payload).hexdigest()}

        def curl(command, **kwargs):
            self.assertEqual(command[-1], url + "?Human=true")
            self.assertTrue(kwargs["check"])
            self.assertIn("--fail", command)
            Path(command[command.index("--output") + 1]).write_bytes(payload)

        with tempfile.TemporaryDirectory() as folder:
            error = urllib.error.HTTPError(url, 403, "Forbidden", {}, None)
            with patch.object(provision.urllib.request, "urlretrieve", side_effect=error) as request, \
                    patch.object(provision.shutil, "which", return_value="curl"), \
                    patch.object(provision.subprocess, "run", side_effect=curl) as retry:
                result = provision.download(pin, Path(folder))
                self.assertEqual(result.read_bytes(), payload)
                self.assertEqual(provision.download(pin, Path(folder)), result)
                self.assertEqual(request.call_count, 1)
                self.assertEqual(retry.call_count, 1)

    def test_other_hosts_and_http_errors_are_not_retried(self):
        for url, status in [("https://example.com/sdk/download/sdk.zip", 403),
                            ("https://sdk.lunarg.com/sdk/download/sdk.zip", 404)]:
            with self.subTest(url=url, status=status), tempfile.TemporaryDirectory() as folder:
                error = urllib.error.HTTPError(url, status, "Rejected", {}, None)
                with patch.object(provision.urllib.request, "urlretrieve", side_effect=error) as request:
                    with self.assertRaises(urllib.error.HTTPError):
                        provision.download({"url": url, "sha256": "unused"}, Path(folder))
                    self.assertEqual(request.call_count, 1)

    def test_corrupt_download_does_not_enter_cache(self):
        pin = {"url": "https://example.com/sdk.zip", "sha256": hashlib.sha256(b"expected").hexdigest()}

        def retrieve(address, destination):
            Path(destination).write_bytes(b"corrupt")

        with tempfile.TemporaryDirectory() as folder:
            with patch.object(provision.urllib.request, "urlretrieve", side_effect=retrieve):
                with self.assertRaisesRegex(RuntimeError, "Checksum mismatch"):
                    provision.download(pin, Path(folder))
            self.assertFalse((Path(folder) / (pin["sha256"] + "-sdk.zip")).exists())


class InfrastructureTests(unittest.TestCase):
    def assert_current_survives_alias(self, root, current):
        for name in ["current", "old"]:
            directory = root / "runs" / name
            directory.mkdir(parents=True)
            marker = directory / "run.json"
            marker.write_text('{"owner":"somnium-ci"}')
            os.utime(marker, (0, 0))
        run.clean_runs(root, current, 14)
        self.assertTrue((root / "runs/current/run.json").is_file())
        self.assertFalse((root / "runs/old").exists())

    def test_retention_normalizes_current_path(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            self.assert_current_survives_alias(root, root / "runs/../runs/current")

    @unittest.skipIf(os.name == "nt", "Creating symlinks requires a privilege on Windows")
    def test_retention_preserves_current_through_temporary_directory_alias(self):
        # Model macOS /var -> /private/var without depending on the host TMPDIR.
        with tempfile.TemporaryDirectory() as folder:
            physical = Path(folder).resolve() / "physical"
            physical.mkdir()
            alias = Path(folder) / "temporary-alias"
            alias.symlink_to(physical, target_is_directory=True)
            self.assert_current_survives_alias(alias, alias / "runs/current")

    def test_retention_preserves_current_unowned_recent_and_cache(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            current = root / "runs/current"
            for name in ["old", "current", "recent", "foreign"]:
                path = root / "runs" / name
                path.mkdir(parents=True)
                marker = path / "run.json"
                marker.write_text(json.dumps({"owner": "other" if name == "foreign" else "somnium-ci"}))
                if name != "recent":
                    os.utime(marker, (0, 0))
            cache = root / "cache/keep"
            cache.mkdir(parents=True)
            run.clean_runs(root, current, 14)
            self.assertFalse((root / "runs/old").exists())
            for path in [current, root / "runs/recent", root / "runs/foreign", cache]:
                self.assertTrue(path.exists())

    @unittest.skipIf(os.name == "nt", "Creating symlinks requires a privilege on Windows")
    def test_retention_does_not_follow_symlinks(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            outside = root / "outside"
            outside.mkdir()
            (outside / "run.json").write_text('{"owner":"somnium-ci"}')
            os.utime(outside / "run.json", (0, 0))
            (root / "runs").mkdir()
            (root / "runs/escape").symlink_to(outside, target_is_directory=True)
            run.clean_runs(root, root / "runs/current", 14)
            self.assertTrue((outside / "run.json").exists())

    def test_workflow_guards_and_storage_contract(self):
        files = sorted((run.ROOT / ".github/workflows").glob("*.yml"))
        self.assertEqual([p.name for p in files], ["ci.yml", "macos-manual.yml"])
        guard = "github.event_name != 'pull_request' || github.event.pull_request.head.repo.full_name == github.repository"
        for path in files:
            text = path.read_text(encoding="utf-8")
            self.assertNotIn("pull_request_target", text)
            for forbidden in ["actions/cache@", "actions/upload-artifact@", "actions/download-artifact@", "contents: write"]:
                self.assertNotIn(forbidden, text)
            self.assertIn("cancel-in-progress: true", text)
            self.assertIn("persist-credentials: false", text)
            self.assertEqual(text.count("runs-on:"), text.count(guard))
            self.assertEqual(text.count("runs-on:"), text.count("timeout-minutes:"))
        optional = files[1].read_text(encoding="utf-8")
        self.assertIn("  workflow_dispatch:", optional)
        self.assertNotIn("  push:", optional)
        self.assertNotIn("  pull_request:", optional)

    def test_windows_pipeline_requires_both_engine_captures(self):
        runner = object.__new__(run.Runner)
        for name in ["doctor", "format", "cache_server", "compiler_cache", "shader_toolchain",
                     "configure", "build", "test", "gpu", "call", "summary"]:
            setattr(runner, name, lambda *args, **kwargs: None)
        captures = []
        runner.captures = captures.append
        iteration = []
        runner.iteration_proof = iteration.append
        shaders = []
        runner.shader_reload_proof = shaders.append
        gameplay = []
        runner.gameplay_proof = gameplay.append
        presets = []
        runner.configure = presets.append
        runner.title_captures = Mock()
        runner.playable_authoring = Mock()
        runner.playable_captures = Mock()
        runner.project_spike = Mock()
        runner.project_facade = Mock()
        runner.project_copy = Mock()
        runner.engine_only = Mock()
        runner.iteration_profiling = lambda: self.fail("Profiling iteration must be manual")
        with patch.object(run, "SYSTEM", "Windows"):
            runner.pipeline()
        self.assertEqual(captures, ["direct3d12", "vulkan"])
        self.assertEqual(iteration, ["direct3d12", "vulkan"])
        self.assertEqual(shaders, ["direct3d12", "vulkan"])
        self.assertEqual(gameplay, ["direct3d12", "vulkan"])
        self.assertEqual(runner.title_captures.call_args_list, [
            unittest.mock.call("direct3d12", "iteration"), unittest.mock.call("vulkan", "iteration"),
            unittest.mock.call("direct3d12", "shipping"), unittest.mock.call("vulkan", "shipping")])
        self.assertEqual(presets, ["debug", "iteration", "release", "shipping"])
        self.assertEqual(runner.playable_authoring.call_args_list, [
            unittest.mock.call("direct3d12"), unittest.mock.call("vulkan")])
        self.assertEqual(runner.playable_captures.call_args_list, [
            unittest.mock.call("direct3d12"), unittest.mock.call("vulkan")])
        self.assertNotIn("iteration-profiling", presets)
        runner.project_spike.assert_called_once_with()
        runner.project_facade.assert_called_once_with()
        runner.project_copy.assert_called_once_with()
        runner.engine_only.assert_called_once_with()
        self.assertFalse(hasattr(run.Runner, "content_spikes"))
        self.assertFalse(hasattr(run.Runner, "ui_spike"))
        workflow = (run.ROOT / ".github/workflows/ci.yml").read_text(encoding="utf-8")
        self.assertNotIn("windows-presentation:", workflow)
        self.assertEqual(workflow.count("fetch-depth: 0"), 2)
        self.assertEqual(workflow.count("checkpoint-validation --jobs"), 2)

    def test_linux_pipeline_retains_gpu_and_sanitizers_with_changed_tidy(self):
        runner = object.__new__(run.Runner)
        for name in ["doctor", "format", "cache_server", "compiler_cache", "shader_toolchain",
                     "configure", "build", "test", "gpu", "call", "summary", "captures",
                     "iteration_proof", "shader_reload_proof", "gameplay_proof", "title_captures",
                     "playable_authoring", "playable_captures", "tidy", "sanitizers", "project_spike", "project_facade", "project_copy", "engine_only"]:
            setattr(runner, name, Mock())
        with patch.object(run, "SYSTEM", "Linux"):
            runner.pipeline()
        self.assertEqual(runner.configure.call_args_list, [unittest.mock.call(preset)
                         for preset in ["debug", "iteration", "release", "shipping"]])
        runner.tidy.assert_called_once_with("changed")
        runner.sanitizers.assert_called_once_with()
        runner.gpu.assert_called_once_with("vulkan")
        runner.playable_captures.assert_called_once_with("vulkan")
        runner.project_spike.assert_called_once_with()
        runner.project_facade.assert_called_once_with()
        runner.project_copy.assert_called_once_with()
        runner.engine_only.assert_called_once_with()

    def test_checkpoint_retains_static_and_shared_profiling_and_complete_tidy(self):
        for system in ["Windows", "Linux"]:
            runner = object.__new__(run.Runner)
            for name in ["iteration_profiling", "configure", "build", "test", "tidy", "summary"]:
                setattr(runner, name, Mock())
            with patch.object(run, "SYSTEM", system):
                runner.checkpoint_validation()
            runner.iteration_profiling.assert_called_once_with()
            for name in ["configure", "build", "test"]:
                getattr(runner, name).assert_called_once_with("profiling")
            if system == "Linux":
                runner.tidy.assert_called_once_with("full", "iteration-profiling")
            else:
                runner.tidy.assert_not_called()

    def test_tidy_cannot_report_success_from_selection_only(self):
        with tempfile.TemporaryDirectory() as folder:
            runner = object.__new__(run.Runner)
            runner.run = Path(folder)
            runner.args = SimpleNamespace(tidy_scope="changed", tidy_base="main", jobs=2)
            runner.tidy_tool = "clang-tidy-18"
            runner.summary = Mock()
            for status in ["selected", "validated"]:
                report = runner.run / "tidy-changed-selection.json"
                report.write_text(json.dumps({"status": status, "scope": "changed", "selected_count": 0,
                                             "source_count": 3, "base_commit": "base"}), encoding="utf-8")
                runner.py = Mock()
                if status == "selected":
                    with self.assertRaisesRegex(RuntimeError, "not analyzed"):
                        runner.tidy()
                else:
                    runner.tidy()
                arguments = runner.py.call_args.args
                self.assertEqual(arguments[arguments.index("--base-ref") + 1], "main")
                self.assertEqual(arguments[arguments.index("--scope") + 1], "changed")


class AudioLatencyTests(unittest.TestCase):
    def test_real_device_is_rejected_in_github_actions(self):
        runner = object.__new__(run.Runner)
        with patch.dict(os.environ, {"GITHUB_ACTIONS": "true"}):
            with self.assertRaisesRegex(RuntimeError, "local explicit"):
                runner.audio_latency()

    def test_integrated_target_uses_real_child_environment_and_hashes(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            runner = object.__new__(run.Runner)
            runner.args = SimpleNamespace(preset="debug", jobs=2)
            runner.run, runner.suffix, runner.cmake = root, ".exe", "cmake"
            runner.env = {"SDL_AUDIO_DRIVER": "dummy", "SDL_AUDIODRIVER": "dummy", "KEEP": "yes"}
            runner.doctor, runner.configure, runner.check_space, runner.summary = Mock(), Mock(), Mock(), Mock()
            runner.build_dir = lambda _: root / "build"
            binary = root / "build/bin/somnium_audio_output.exe"
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b"integrated audio program")
            calls = []

            def execute(label, command, **arguments):
                calls.append(label)
                if label.endswith("build"):
                    self.assertEqual(command[-2:], ["--target", "somnium_audio_output"])
                else:
                    self.assertEqual(command[:2], [binary, "real"])
                    self.assertEqual(arguments["env"], {"KEEP": "yes"})
                    command[2].write_text(json.dumps({"status": "validated", "mode": "real"}), encoding="utf-8")

            runner.call = execute
            with patch.dict(os.environ, {"GITHUB_ACTIONS": "false"}):
                runner.audio_latency()
            self.assertEqual(calls, ["audio-latency-build", "audio-latency"])
            runner.doctor.assert_called_once()
            runner.check_space.assert_called_once_with(root / "build")
            self.assertEqual(runner.env["SDL_AUDIO_DRIVER"], "dummy")
            provenance = json.loads((root / "audio-latency/provenance.json").read_text())
            self.assertEqual(provenance["binary_sha256"], hashlib.sha256(binary.read_bytes()).hexdigest())
            self.assertEqual(provenance["report_sha256"], hashlib.sha256((root / "audio-latency/result.json").read_bytes()).hexdigest())


class TracyProofTests(unittest.TestCase):
    def test_windows_and_wsl_have_distinct_explicit_ports(self):
        with patch.object(tracy_proof.platform, "system", return_value="Windows"):
            windows = tracy_proof.default_port()
        with patch.object(tracy_proof.platform, "system", return_value="Linux"):
            linux = tracy_proof.default_port()
        self.assertNotEqual(windows, linux)
        self.assertNotIn(8086, [windows, linux])

    def test_occupied_port_fails_before_starting_processes(self):
        with tempfile.TemporaryDirectory() as temporary, socket.socket() as listener:
            listener.bind(("127.0.0.1", 0))
            listener.listen(1)
            port = listener.getsockname()[1]
            root = Path(temporary)
            with patch.object(tracy_proof.subprocess, "Popen") as launch:
                with self.assertRaisesRegex(RuntimeError, "occupied"):
                    tracy_proof.prove(root, root, root, root, root, root, root, root, port)
                launch.assert_not_called()

    def test_collector_and_host_use_same_port_without_mutating_parent(self):
        with tempfile.TemporaryDirectory() as temporary, socket.socket() as reservation:
            reservation.bind(("127.0.0.1", 0))
            port = reservation.getsockname()[1]
            reservation.close()
            root = Path(temporary)
            collector = Mock(returncode=0)
            collector.poll.return_value = 0
            calls = []
            scenario = root / 'tracy-input.json'
            scenario.write_text(json.dumps(dict(scenario=dict(modules={}),
                zones=['fixture.update', 'fixture.reloaded.update'], retained_images=2)), encoding='utf-8')

            def execute(command, **arguments):
                calls.append((command, arguments))
                if command[0] == str(root / "host"):
                    self.assertEqual(arguments["env"]["TRACY_PORT"], str(port))
                    (root / "module.json").write_text(json.dumps(
                        {"tracy_connected": True, "exchanges": [
                            {"success": True, "retained_images": 2}]}), encoding="utf-8")
                    (root / "gameplay.tracy").write_bytes(b"trace")
                else:
                    arguments["stdout"].write("fixture.update\nfixture.reloaded.update\n")

            with patch.dict(os.environ, {"TRACY_PORT": "8086"}), \
                    patch.object(tracy_proof.subprocess, "Popen", return_value=collector) as launch, \
                    patch.object(tracy_proof.subprocess, "run", side_effect=execute):
                tracy_proof.prove(root / "capture", root / "export", root / "host", root,
                                  root, root, scenario, root, port)
                command = launch.call_args.args[0]
                self.assertEqual(command[command.index("-p") + 1], str(port))
                self.assertEqual(os.environ["TRACY_PORT"], "8086")
            self.assertEqual(len(calls), 2)
            self.assertEqual(json.loads((root / "result.json").read_text())["port"], port)


if __name__ == "__main__":
    unittest.main()
