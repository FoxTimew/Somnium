#!/usr/bin/env python3
"""Measure fresh preset builds without running the unrelated rendering proofs.
The engine checkout stays untouched; raw cache counters live in the owned CI run.
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import subprocess
import time

import run
from storage import clean_builds, exclusive


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--run-id", required=True)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--pch", choices=["on", "off"], required=True)
    parser.add_argument("--presets", nargs="+", choices=run.PRESETS,
                        default=["debug", "iteration", "release", "shipping"])
    args = parser.parse_args()
    if not run.re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,79}", args.run_id) or args.jobs < 1:
        parser.error("Invalid run id or job count")
    run.ROOT = args.source.resolve()
    if not (run.ROOT / "CMakeLists.txt").is_file():
        parser.error("Source checkout missing")
    args.window_mode = "interactive"
    runner = run.Runner(args)
    original_call = runner.call

    def execute(label, command, **options):
        if label.startswith("configure-"):
            command = [item for item in command if not str(item).startswith("-DCMAKE_DISABLE_PRECOMPILE_HEADERS=")]
            command.append("-DCMAKE_DISABLE_PRECOMPILE_HEADERS=" + ("OFF" if args.pch == "on" else "ON"))
        return original_call(label, command, **options)

    runner.call = execute
    source = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=run.ROOT, text=True).strip()
    marker = runner.run / "run.json"
    if marker.exists():
        parser.error("Use a new run id: existing measurements must not be overwritten")
    started, status = time.monotonic(), "failure"
    with exclusive(runner.root / "operation.lock"), exclusive(runner.run / "active.lock"):
        marker.write_text(json.dumps({"owner": "somnium-ci", "status": "running",
                                     "operation": "measure-compilation"}), encoding="utf-8")
        try:
            clean_builds(runner.root, runner.run, summary=runner.summary)
            runner.doctor()
            runner.cache_server()
            runner.compiler_cache()
            runner.shader_toolchain()
            for preset in args.presets:
                runner.configure(preset)
                runner.build(preset)
            status = "success"
        finally:
            report = {"owner": "somnium-ci", "status": status, "operation": "measure-compilation",
                      "source": source, "os": run.SYSTEM, "pch": args.pch, "jobs": args.jobs,
                      "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"],
                                           cwd=run.ROOT, text=True).strip()),
                      "elapsed_seconds": round(time.monotonic() - started, 3), "records": runner.records,
                      "finished": datetime.now(timezone.utc).isoformat()}
            marker.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
            runner.summary(f"{status}: compilation measurement, PCH {args.pch}, {args.jobs} jobs")


if __name__ == "__main__":
    main()
