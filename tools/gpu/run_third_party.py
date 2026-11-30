"""Capture the third-party rig without an analytic reference or importer fallback.
Retain its exact fixture, executable and shader identities with native validation.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

from compare import write_png
from run import ROOT, digest, native_validation_error, verify_shaders

CONFIG = ROOT / "engine/assets/tests/fixtures/third_party/compatibility.json"
FIXTURES = ROOT / "engine/assets/tests/fixtures"


def prove(args, report):
    config = json.loads(CONFIG.read_text(encoding="utf-8"))
    executable = args.executable.resolve()
    shaders = executable.parent / "assets/shaders"
    output = args.output.resolve()
    fixture = FIXTURES / config["fixture"]
    report.update(source_commit=os.environ.get("GITHUB_SHA") or subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        source_dirty=bool(subprocess.check_output(
            ["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, text=True).strip()),
        fixture_sha256=digest(fixture), binary_sha256=digest(executable),
        configuration=config, configuration_sha256=digest(CONFIG),
        shader_manifests=verify_shaders({"shaders": {"vertex": "modelSkinned.vsMain.vert.json",
            "fragment": "modelAmbient.psMain.frag.json"}}, shaders))
    for name in ["actual.rgba", "actual.png", "device.json"]:
        (output / name).unlink(missing_ok=True)
    process = subprocess.run([str(executable), args.backend, str(CONFIG), str(output),
                              str(shaders), str(FIXTURES)], capture_output=True, timeout=60,
                             env=dict(os.environ, SDL_LOGGING="*=verbose"))
    log = (process.stdout + process.stderr).decode("utf-8", errors="replace")
    (output / "validation.log").write_text(log, encoding="utf-8")
    print(log, flush=True)
    report["exit_code"] = process.returncode
    if process.returncode or "THIRD_PARTY_CAPTURE_COMPLETE" not in log or native_validation_error(log):
        raise RuntimeError("Third-party compatibility render or native validation failed")
    pixels = (output / "actual.rgba").read_bytes()
    if len(pixels) != config["width"] * config["height"] * 4:
        raise RuntimeError("Invalid third-party image dimensions")
    visible = sum(any(pixels[i:i+3]) for i in range(0, len(pixels), 4))
    write_png(output / "actual.png", config["width"], config["height"], pixels)
    report.update(device=json.loads((output / "device.json").read_text(encoding="utf-8")),
                  visible_pixels=visible, image_sha256=digest(output / "actual.png"),
                  validation_enabled="Validation layers enabled" in log)
    if not config["minimum_visible_pixels"] <= visible < config["width"] * config["height"]:
        raise RuntimeError("Third-party render is empty or covers the entire frame")
    if not report["validation_enabled"] or not report["device"]["debug"]:
        raise RuntimeError("Native GPU validation was not activated")
    if report["device"]["joints"] != 65 or len(report["device"]["clips"]) != 43:
        raise RuntimeError("Third-party rig identity changed")
    report["status"] = "validé"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["vulkan", "direct3d12"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = dict(test="third-party-rig", backend=args.backend, status="échec", analytic_reference=False)
    try:
        prove(args, report)
        code = 0
    except (ValueError, KeyError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        report["reason"] = str(error)
        code = 1
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2), flush=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
