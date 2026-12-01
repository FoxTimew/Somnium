"""Build and save the playable level through the actual editor command boundary.
Only an explicit publication writes the repository scene; CI verifies identical canonical bytes.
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
sys.path.insert(0, str(ROOT))
from tools.presentation.capture import convert_frame
from tools.gpu.run import native_validation_error


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan", "metal"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--verify", action="store_true")
    mode.add_argument("--confirm-publication", action="store_true")
    args = parser.parse_args()
    executable, output = args.executable.resolve(), args.output.resolve()
    source = output / "source"
    scene = source / "scenes/playable.json"
    scene.parent.mkdir(parents=True, exist_ok=True)
    baseline = ROOT / "assets/scenes/courtyard.json"
    scene.write_bytes(baseline.read_bytes())
    prefix = output / "authored-level"
    for suffix in [".rgba", ".json", ".png", ".editor.json"]:
        prefix.with_suffix(suffix).unlink(missing_ok=True)
    command = [str(executable), "--mode", "edit", "--backend", args.backend,
               "--source-root", str(source), "--scene", "scenes/playable.json",
               "--input", "input/playable.json", "--editor-replay", "replays/build-playable.json",
               "--replay", "replays/title.json", "--capture-step", "2", "--capture-output", str(prefix),
               "--iteration-report", str(prefix.with_suffix(".editor.json")),
               "--watch-gameplay", "off", "--watch-shaders", "off"]
    result = subprocess.run(command, cwd=output, env=dict(os.environ, SDL_ASSERT="abort",
                            SDL_LOGGING="*=verbose", SDL_AUDIO_DRIVER="dummy"),
                            capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=120)
    text = result.stdout + result.stderr
    prefix.with_suffix(".log").write_text(text, encoding="utf-8")
    if result.returncode or native_validation_error(text):
        raise RuntimeError(f"Editor authoring failed; see {prefix.with_suffix('.log')}")
    if args.backend != "metal" and "Validation layers enabled" not in text:
        raise RuntimeError("Editor authoring did not enable GPU validation")
    if platform.system() == "Windows" and "6600M" not in text:
        raise RuntimeError("Editor authoring did not use the required Radeon")
    trace = json.loads(prefix.with_suffix(".editor.json").read_text(encoding="utf-8"))
    commands_path = ROOT / "assets/replays/build-playable.json"
    commands = json.loads(commands_path.read_text(encoding="utf-8"))["commands"]
    if (trace["playing"] or trace["dirty"] or len(trace["events"]) != len(commands) or
            any(not event["accepted"] or event["command"] != entry["command"] or event["step"] != entry["step"]
                for event, entry in zip(trace["events"], commands))):
        raise RuntimeError("Authoring commands or saved editing state differ")
    canonical = trace["final"].encode("utf-8")
    if scene.read_bytes() != canonical:
        raise RuntimeError("Editor save differs from its canonical World")
    destination = ROOT / "assets/scenes/playable.json"
    if args.confirm_publication:
        destination.write_bytes(canonical)
    elif destination.read_bytes().replace(b"\r\n", b"\n") != canonical:
        raise RuntimeError("Committed playable scene differs from editor output; explicit publication required")
    metadata = convert_frame(prefix, 2)
    report = {"version": 1, "status": "validated", "backend": args.backend,
              "source_commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
              "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT, text=True).strip()),
              "binary_sha256": hashlib.sha256(executable.read_bytes()).hexdigest(),
              "commands_sha256": hashlib.sha256(commands_path.read_bytes().replace(b"\r\n", b"\n")).hexdigest(),
              "baseline_sha256": hashlib.sha256(baseline.read_bytes().replace(b"\r\n", b"\n")).hexdigest(),
              "canonical_sha256": hashlib.sha256(canonical).hexdigest(), "commands": len(commands),
              "capture": {"name": prefix.name + ".png", "metadata": metadata,
                          "sha256": hashlib.sha256(prefix.with_suffix(".png").read_bytes()).hexdigest()}}
    (output / "result.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report))


if __name__ == "__main__":
    main()
