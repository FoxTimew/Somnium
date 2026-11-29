"""Run the isolated phase 5 experiments with bounded execution and durable evidence.
GPU diagnostics are failures even when the process and pixel oracle succeed.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/gpu"))
from compare import write_png
from run import native_validation_error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=["palette", "audio"])
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan"])
    parser.add_argument("--mode", choices=["dummy", "real"], default="dummy")
    args = parser.parse_args()
    suffix = ".exe" if platform.system() == "Windows" else ""
    executable = args.build.resolve() / "bin" / ("spike_" + args.kind + suffix)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if (output / "result.json").exists():
        (output / "result.json").unlink()
    env = dict(os.environ)
    if args.kind == "palette":
        if not args.backend:
            parser.error("palette requires --backend")
        command = [executable, args.backend, executable.parent / "assets/shaders", output]
    else:
        if args.mode == "real":
            if os.getenv("GITHUB_ACTIONS") == "true":
                parser.error("Real-device latency is an explicit local measurement")
            env.pop("SDL_AUDIO_DRIVER", None)
        else:
            env["SDL_AUDIO_DRIVER"] = "dummy"
        command = [executable, args.mode, output]
    process = subprocess.run(list(map(str, command)), env=env, capture_output=True,
                             text=True, encoding="utf-8", errors="replace", timeout=60)
    log = process.stdout + process.stderr
    (output / "execution.log").write_text(log, encoding="utf-8")
    print(log)
    if process.returncode:
        raise SystemExit(f"Spike failed ({process.returncode}): {output}")
    result = json.loads((output / "result.json").read_text(encoding="utf-8"))
    if result.get("status") != "validated":
        raise SystemExit("Spike did not produce a successful report")
    if args.kind == "palette":
        if native_validation_error(log):
            raise SystemExit("Native GPU validation diagnostic")
        if platform.system() == "Windows" and "6600M" not in result["device"]:
            raise SystemExit("Required Windows palette proof must use Radeon RX 6600M")
        for entry in result["images"]:
            name = entry["name"]
            write_png(output / (name + ".png"), 64, 64, (output / (name + ".rgba")).read_bytes())
    evidence = {"version": 1, "source_commit": subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        "tracked_worktree_dirty": bool(subprocess.check_output(
            ["git", "diff", "--name-only", "HEAD"], cwd=ROOT, text=True).strip()),
        "platform": platform.platform(), "executable_sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
        "sources": {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                    for path in sorted(Path(__file__).parent.iterdir()) if path.is_file()},
        "files": {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
                  for path in sorted(output.iterdir()) if path.suffix in [".json", ".png", ".log"] and path.name != "provenance.json"}}
    (output / "provenance.json").write_text(json.dumps(evidence, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
