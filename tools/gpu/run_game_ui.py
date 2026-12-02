"""Validate the real game/UI/renderer allocation path and retain paired composition timings.
Measurements are end-to-end wall time with common readback; they are not GPU timestamp zones.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
from compare import write_png
from run import native_validation_error

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan", "metal"], required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--scenario", type=Path, required=True)
    parser.add_argument("--min-quads", type=int, required=True)
    args = parser.parse_args()
    executable, output = args.executable.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    for name in ["measurement.json", "composed.rgba", "composed.png"]:
        (output / name).unlink(missing_ok=True)
    report = {"version": 1, "status": "échec", "backend": args.backend,
              "source_commit": os.getenv("GITHUB_SHA") or subprocess.check_output(
                  ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
              "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT, text=True).strip()),
              "binary_sha256": hashlib.sha256(executable.read_bytes()).hexdigest()}
    try:
        result = subprocess.run([str(executable), args.backend, str(executable.parent / "assets"),
                                 str(args.assets.resolve()), str(args.scenario.resolve()), str(output)], capture_output=True, timeout=180,
                                 env=dict(os.environ, SDL_ASSERT="abort", SDL_LOGGING="*=verbose"))
        text = (result.stdout + result.stderr).decode("utf-8", errors="replace")
        (output / "validation.log").write_text(text, encoding="utf-8")
        if result.returncode or native_validation_error(text) or "GAME_UI_PROOF_COMPLETE" not in text:
            print(text, flush=True)
            raise RuntimeError("Real game UI proof or native validation failed")
        measured = json.loads((output / "measurement.json").read_text(encoding="utf-8"))
        validation = ("Validation layers enabled" in text if args.backend != "metal" else
                      "Metal API Validation Enabled" in text and "Metal GPU Validation Enabled" in text)
        if not measured["debug"] or not validation:
            raise RuntimeError("Native validation was not enabled")
        if measured.get("allocation_scope") != "complete C++ new path":
            raise RuntimeError("Allocation proof requires the static Debug preset on Windows")
        if platform.system() == "Windows" and "6600M" not in measured["device"]:
            raise RuntimeError("Expected Radeon RX 6600M")
        if measured["steady_cpp_allocations"] != 0 or measured["steady_frames"] != 120 or measured["game_ui_quads"] < args.min_quads:
            raise RuntimeError("Game UI allocation/content contract differs")
        width, height = measured["width"], measured["height"]
        write_png(output / "composed.png", width, height, (output / "composed.rgba").read_bytes())
        report.update(status="validé", measurement=measured,
                      image_sha256=hashlib.sha256((output / "composed.png").read_bytes()).hexdigest())
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        report["reason"] = str(error)
    (output / "result.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "measurement"}, ensure_ascii=False))
    return 0 if report["status"] == "validé" else 1


if __name__ == "__main__":
    sys.exit(main())
