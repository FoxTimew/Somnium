"""Capture the real title at integer-scale and non-multiple extents, using engine readback.
Shipping is staged explicitly with one data root; no desktop or OS input is consulted.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
from proof_support import convert_frame, read_png, native_validation_error

ROOT = Path(__file__).resolve().parents[2]


def stage(executable, output):
    package = output / "package/bin"
    package.mkdir(parents=True, exist_ok=True)
    staged = package / executable.name
    shutil.copy2(executable, staged)
    for folder in ["fonts", "shaders"]:
        shutil.copytree(executable.parent / "assets" / folder, package / "assets" / folder,
                        dirs_exist_ok=True)
    shutil.copy2(executable.parent / "assets/project.json", package / "assets/project.json")
    # This explicit proof package is not an implicit copy of development sources by CMake.
    document = json.loads((ROOT / "assets/scenes/title.json").read_text(encoding="utf-8"))
    paths = set()
    for entity in document["entities"]:
        components = entity["components"]
        if "somnium.MeshRenderer" in components:
            paths.add(components["somnium.MeshRenderer"]["data"]["model"])
        for component, field in [("somnium.AudioSource", None), ("game.Character", "footstep"),
                                 ("game.Door", "openingSound")]:
            if component in components:
                value = components[component]["data"]
                value = value[field] if field else value
                if value.get("sound"):
                    paths.add(value["sound"])
    for name in sorted(paths):
        source = (ROOT / "assets" / name).resolve()
        if not source.is_relative_to((ROOT / "assets").resolve()):
            raise ValueError("Scene asset escaped the explicit source root")
        destination = package / "assets" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)
    for name in ["scenes/title.json", "input/title.json", "replays/title.json"]:
        destination = package / "assets" / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / "assets" / name, destination)
    return staged


def witnesses(width, height, rgba):
    scale = min(4, max(1, min(width // 960, height // 540)))
    center_x, center_y = width // 2, height // 2
    # Witnesses are deliberately separated from analytic UI proof pixels: this checks content.
    title = sum(all(rgba[4 * (y * width + x) + c] > 170 for c in range(3))
                for y in range(center_y - 100 * scale, center_y - 50 * scale)
                for x in range(center_x - 120 * scale, center_x + 120 * scale))
    button_x, button_y = center_x - 120 * scale, center_y + 80 * scale
    button = rgba[4 * (button_y * width + button_x):4 * (button_y * width + button_x) + 4]
    if title < 100 * scale or not (button[0] > 200 and 150 < button[1] < button[0] and
                                   70 < button[2] < button[1] and button[3] == 255):
        raise ValueError("Missing title text or selected Play button witness")
    return {"title_pixels": title, "button_rgba": list(button), "scale": scale}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--backend", choices=["direct3d12", "vulkan", "metal"], required=True)
    parser.add_argument("--shipping", action="store_true")
    parser.add_argument("--single-size", action="store_true")
    parser.add_argument("--gpu-debug", choices=["on", "off"], default="on")
    args = parser.parse_args()
    source, output = args.executable.resolve(), args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    executable = stage(source, output) if args.shipping else source
    report = {"version": 1, "status": "échec", "backend": args.backend, "shipping": args.shipping,
              "source_commit": os.getenv("GITHUB_SHA") or subprocess.check_output(
                  ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
              "binary_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
              "source_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"],
                                   cwd=ROOT, text=True).strip()),
              "source_assets": {name: hashlib.sha256((ROOT / "assets" / name).read_bytes().replace(b"\r\n", b"\n")).hexdigest()
                                for name in ["scenes/title.json", "input/title.json", "replays/title.json"]},
              "font_manifest_sha256": hashlib.sha256((source.parent / "assets/fonts/noto/font.json").read_bytes()).hexdigest(),
              "capture_source": "engine-composed-frame after encoding", "captures": []}
    extents = [(960, 540)] if args.single_size else [(960, 540), (1280, 720), (1920, 1080)]
    environment = dict(os.environ, SDL_ASSERT="abort", SDL_LOGGING="*=verbose", SDL_AUDIO_DRIVER="dummy")
    try:
        for width, height in extents:
            prefix = output / f"title-{width}x{height}"
            for suffix in [".rgba", ".json", ".png"]:
                prefix.with_suffix(suffix).unlink(missing_ok=True)
            command = [str(executable), "--backend", args.backend, "--scene", "scenes/title.json",
                       "--input", "input/title.json", "--replay", "replays/title.json", "--mute",
                       "--width", str(width), "--height", str(height), "--capture-step", "1",
                       "--capture-output", str(prefix)]
            result = subprocess.run(command, cwd=output, env=environment, capture_output=True,
                                    text=True, encoding="utf-8", errors="replace", timeout=60)
            text = result.stdout + result.stderr
            prefix.with_suffix(".log").write_text(text, encoding="utf-8")
            if result.returncode or native_validation_error(text):
                raise ValueError(f"Title process or native validation failed: {prefix.name}")
            if platform.system() == "Windows" and "6600M" not in text:
                raise ValueError("Title did not run on the required Radeon RX 6600M")
            validation = "Validation layers enabled" in text
            if not args.shipping and args.gpu_debug == "on" and not validation and args.backend != "metal":
                raise ValueError("Debug title did not enable native validation")
            metadata = convert_frame(prefix, 1, debug_ui=not args.shipping)
            if (metadata["width"], metadata["height"]) != (width, height) or metadata.get("game_ui_quads", 0) < 25:
                raise ValueError("Title capture extent or game-interface quad count is invalid")
            _, _, rgba = read_png(prefix.with_suffix(".png"))
            probes = witnesses(width, height, rgba) if args.shipping else {"game_ui_quads": metadata["game_ui_quads"]}
            report["captures"].append({"name": prefix.name + ".png", "metadata": metadata,
                                       "witnesses": probes, "validation_enabled": validation,
                                       "sha256": hashlib.sha256(prefix.with_suffix(".png").read_bytes()).hexdigest()})
        report["status"] = "validé"
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        report["reason"] = str(error)
    (output / "result.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False))
    return 0 if report["status"] == "validé" else 1


if __name__ == "__main__":
    sys.exit(main())
