"""Prove native-size UI composition against the independent half-precision oracle.
Keep every produced image, difference and native validation log on the runner.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from compare import read_png, write_png
from run import native_validation_error, verify_shaders
from ui_reference import ROOT, REFERENCE, SCENE, compare, digest, generate


def prove(args, report):
    executable, output = args.executable.resolve(), args.output.resolve()
    assets = executable.parent / "assets"
    generate(assets / "fonts/noto")
    spec = json.loads(SCENE.read_text(encoding="utf-8"))
    report.update(source_commit=os.getenv("GITHUB_SHA") or subprocess.check_output(
        ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        binary_sha256=digest(executable), scene_sha256=digest(SCENE),
        shader_manifests=verify_shaders({"shaders": {"vertex": "uiVertex.vsMain.vert.json",
            "fragment": "uiFragment.psMain.frag.json"}}, assets / "shaders"))
    for name in ["scene.json", "provenance.json"]:
        shutil.copyfile(REFERENCE / name, output / name)
    for extent in spec["extents"]:
        name = f"{extent[0]}x{extent[1]}"
        for suffix in [".rgba", ".png", "-diff.png"]:
            (output / (name + suffix)).unlink(missing_ok=True)
    (output / "device.json").unlink(missing_ok=True)
    process = subprocess.run([str(executable), args.backend, str(SCENE), str(output), str(assets)],
                             capture_output=True, timeout=120)
    log = (process.stdout + process.stderr).decode("utf-8", errors="replace")
    (output / "validation.log").write_text(log, encoding="utf-8")
    print(log, flush=True)
    report.update(exit_code=process.returncode, images={})
    for extent in spec["extents"]:
        name = f"{extent[0]}x{extent[1]}"
        raw = output / (name + ".rgba")
        if not raw.is_file():
            continue
        width, height, reference = read_png(REFERENCE / (name + ".png"))
        actual = raw.read_bytes()
        write_png(output / (name + ".png"), width, height, actual)
        shutil.copyfile(REFERENCE / (name + ".png"), output / (name + "-expected.png"))
        comparison, diff = compare(actual, reference, (REFERENCE / (name + ".mask.bin")).read_bytes())
        write_png(output / (name + "-diff.png"), width, height, diff)
        report["images"][name] = dict(comparison=comparison, image_sha256=digest(output / (name + ".png")))
    if (output / "device.json").is_file():
        report["device"] = json.loads((output / "device.json").read_text())
    report["validation_enabled"] = ("Validation layers enabled" in log if args.backend != "metal" else
        "Metal API Validation Enabled" in log and "Metal GPU Validation Enabled" in log)
    if process.returncode == 77:
        report["status"] = "non validé"
        raise RuntimeError("No GPU device; required UI proof is not validated")
    if process.returncode or native_validation_error(log) or "UI_CAPTURE_COMPLETE" not in log:
        raise RuntimeError("UI execution or native validation failed")
    if len(report["images"]) != len(spec["extents"]) or not all(item["comparison"]["passed"] for item in report["images"].values()):
        raise RuntimeError("UI native-scale analytic reference differs beyond its fractional mask")
    device = report.get("device", {})
    if not report["validation_enabled"] or not device.get("debug"):
        raise RuntimeError("Native validation activation is not proven")
    if device.get("steady_cpp_allocations") != 0 or device.get("generation_retirement") != "passed" or device.get("blend_probe") != "passed":
        raise RuntimeError("UI blend, identity or allocation contract differs")
    report.update(status="validé", reason="Native glyphs, real-extent anchors, linear composition and exact/fractional oracle passed")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["vulkan", "direct3d12", "metal"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = dict(test="ui", backend=args.backend, status="échec")
    try:
        prove(args, report)
        code = 0
    except (AssertionError, ValueError, KeyError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        report["reason"] = str(error)
        code = 1
    (args.output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2), flush=True)
    return code


if __name__ == "__main__":
    sys.exit(main())
