"""Prove the shipped default level with neutral keyboard/mouse and gamepad recordings.
Only engine readback is captured; the desktop, focus and operating-system inputs are untouched.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys
from proof_support import convert_frame, native_validation_error, read_png
from title import witnesses

ROOT = Path(__file__).resolve().parents[2]


def stage(source, output):
    package = output / "package/bin"
    package.mkdir(parents=True, exist_ok=True)
    executable = package / source.name
    shutil.copy2(source, executable)
    shutil.copytree(source.parent / "assets", package / "assets", dirs_exist_ok=True)
    for kind in ["keyboard", "gamepad"]:
        replay = package / f"assets/replays/playable-{kind}.json"
        replay.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / "assets/replays" / replay.name, replay)
    # Staging uses built shipping data only. It cannot hide a missing source manifest entry.
    manifest = json.loads((ROOT / "assets/playable_manifest.json").read_text(encoding="utf-8"))
    for name in manifest["files"]:
        if (package / "assets" / name).read_bytes() != (ROOT / "assets" / name).read_bytes():
            raise RuntimeError(f"Shipping data differs or is missing: {name}")
    return executable


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan", "metal"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    source = args.executable.resolve()
    executable = stage(source, output)
    scenario = json.loads(Path(__file__).with_name("playable.json").read_text(encoding="utf-8"))
    report = {"version": 1, "status": "failure", "backend": args.backend, "preset": "shipping",
              "source_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
              "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT, text=True).strip()),
              "binary_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
              "capture_source": "engine-composed-frame after encoding; no desktop pixels or OS input",
              "default_scene_and_mapping": True, "captures": [], "completed_replays": []}
    environment = dict(os.environ, SDL_ASSERT="abort", SDL_LOGGING="*=verbose", SDL_AUDIO_DRIVER="dummy")
    try:
        for run in scenario["runs"]:
            width, height = run["extent"]
            base = [str(executable), "--backend", args.backend, "--width", str(width), "--height", str(height),
                    "--replay", f"replays/playable-{run['input']}.json"]
            for case in run["cases"] + [{"name": "quit", "screen": "title", "key": False}]:
                prefix = output / f"{run['input']}-{width}x{height}-{case['name']}"
                for suffix in [".rgba", ".json", ".png"]:
                    prefix.with_suffix(suffix).unlink(missing_ok=True)
                steps = case.get("steps")
                command = base + (["--capture-step", str(steps), "--capture-output", str(prefix)]
                                  if steps else [])
                result = subprocess.run(command, cwd=output, env=environment, capture_output=True,
                                        text=True, encoding="utf-8", errors="replace", timeout=120)
                text = result.stdout + result.stderr
                prefix.with_suffix(".log").write_text(text, encoding="utf-8")
                if result.returncode or native_validation_error(text):
                    raise RuntimeError(f"Process/native validation failure: {prefix.name}")
                if platform.system() == "Windows" and "6600M" not in text:
                    raise RuntimeError("Playable proof did not use Radeon RX 6600M")
                states = re.findall(r"GAMEPLAY_SESSION screen=(\w+) elapsed_steps=(\d+) key=(true|false)", text)
                if not states or states[-1][0] != case["screen"] or (states[-1][2] == "true") != case["key"]:
                    raise RuntimeError(f"Unexpected final game state: {prefix.name}: {states[-1:]}")
                if steps:
                    metadata = convert_frame(prefix, steps, debug_ui=False)
                    if (metadata["width"], metadata["height"]) != (width, height) or metadata["game_ui_quads"] < 25:
                        raise RuntimeError(f"Missing interface/extent: {prefix.name}")
                    _, _, rgba = read_png(prefix.with_suffix(".png"))
                    probes = witnesses(width, height, rgba) if case["screen"] == "title" else {}
                    report["captures"].append({"name": prefix.name + ".png", "steps": steps,
                        "state": states[-1], "metadata": metadata, "witnesses": probes,
                        "sha256": hashlib.sha256(prefix.with_suffix(".png").read_bytes()).hexdigest()})
                else:
                    if "fixed_steps=1122 " not in text:
                        raise RuntimeError("The complete recording did not quit at its expected boundary")
                    report["completed_replays"].append({"input": run["input"], "extent": run["extent"],
                                                        "steps": 1122, "state": states[-1]})
        report["status"] = "validated"
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        report["reason"] = str(error)
    (output / "result.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False))
    return 0 if report["status"] == "validated" else 1


if __name__ == "__main__":
    sys.exit(main())
