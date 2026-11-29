"""Validate the imported skinning proof and retain images, device identity and native logs.
References are analytic and backend-independent; device absence is a required-job failure.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from compare import compare, read_png, write_png
from run import native_validation_error, verify_shaders
from skinning_reference import ROOT, SCENE, REFERENCE, digest, expected, generate


def prove(args, report):
    generate(True)
    config = json.loads(SCENE.read_text())
    output = args.output.resolve()
    executable = args.executable.resolve()
    shaders = executable.parent / "assets/shaders"
    layout = json.loads((shaders / "modelSkinned.vsMain.vert.layout.json").read_text())
    skin = next(block for block in layout["ubos"] if block["binding"] == 2 and block["set"] == 1)
    member, = skin["type"]["members"]
    if (skin["block_size"] != config["joint_count"] * 48 or member.get("array") != [config["joint_count"]] or
            member.get("array_stride") != 48 or member.get("offset") != 0 or
            member["type"]["members"] != [{"offset": offset, "type": "vec4"} for offset in [0, 16, 32]]):
        raise RuntimeError("Reflected affine palette layout differs from checked C++ transfer")
    report["palette_layout"] = skin
    report.update(source_commit=os.getenv("GITHUB_SHA") or subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                  binary_sha256=digest(executable), scene_sha256=digest(SCENE),
                  shader_manifests=verify_shaders({"shaders": {"vertex": "modelSkinned.vsMain.vert.json",
                      "fragment": "modelFragment.psMain.frag.json"}}, shaders))
    shutil.copyfile(SCENE, output / SCENE.name)
    shutil.copyfile(REFERENCE / "provenance.json", output / "provenance.json")
    for pose in config["poses"]:
        for suffix in [".rgba", ".png", "-diff.png"]:
            (output / (pose["name"] + suffix)).unlink(missing_ok=True)
    (output / "device.json").unlink(missing_ok=True)
    process = subprocess.run([str(executable), args.backend, str(SCENE), str(output), str(shaders),
                              str(ROOT / "engine/assets/tests/fixtures")], capture_output=True, timeout=120)
    log = (process.stdout + process.stderr).decode("utf-8", errors="replace")
    (output / "validation.log").write_text(log, encoding="utf-8")
    print(log, flush=True)
    report["exit_code"] = process.returncode
    report["poses"] = {}
    for pose in config["poses"]:
        name = pose["name"]
        raw = output / (name + ".rgba")
        if not raw.is_file():
            continue
        rgba = raw.read_bytes()
        _, probes, _ = expected(config, pose)
        width, height, reference = read_png(REFERENCE / (name + ".png"))
        write_png(output / (name + ".png"), width, height, rgba)
        shutil.copyfile(REFERENCE / (name + ".png"), output / (name + "-expected.png"))
        comparison, diff = compare({**config, "probes": probes}, rgba, reference)
        write_png(output / (name + "-diff.png"), width, height, diff)
        report["poses"][name] = dict(comparison=comparison, image_sha256=digest(output / (name + ".png")))
    if (output / "device.json").is_file():
        report["device"] = json.loads((output / "device.json").read_text())
    report["validation_enabled"] = ("Validation layers enabled" in log if args.backend != "metal" else
                                     "Metal API Validation Enabled" in log and "Metal GPU Validation Enabled" in log)
    if process.returncode == 77:
        report["status"] = "non validé"
        raise RuntimeError("No GPU device; required proof is not validated")
    if process.returncode or native_validation_error(log) or "SKINNING_CAPTURE_COMPLETE" not in log:
        raise RuntimeError("Skinning execution or native validation failed")
    if len(report["poses"]) != len(config["poses"]) or not all(p["comparison"]["passed"] for p in report["poses"].values()):
        raise RuntimeError("Skinning analytic image/exact witness comparison failed")
    if not report["validation_enabled"] or not report["device"].get("debug"):
        raise RuntimeError("Native validation activation is not proven")
    if report["device"].get("steady_cpp_allocations") != 0 or report["device"].get("joint_count") != 85:
        raise RuntimeError("Skinning bounds/allocation contract differs")
    report.update(status="validé", reason="85 affine joints, mirror, normal/singular paths, exact witnesses and warmed allocation proof passed")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["vulkan", "direct3d12", "metal"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    report = dict(test="skinning", backend=args.backend, status="échec")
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
