"""Keep the courtyard's game codecs, UI and level content in its shipping build.
Engine checks independently exclude development services and inspect native imports.
"""
import argparse
import json
from pathlib import Path


def validate(commands, binary, installed):
    sources = {entry["file"].replace("\\", "/") for entry in commands}
    for source in ["interface.cpp", "interface_codec.cpp", "objectives.cpp",
                   "objective_codecs.cpp", "sound_cue.cpp"]:
        if not any(path.endswith("/src/" + source) for path in sources):
            raise ValueError(f"Shipping omits courtyard source: {source}")
    for marker in [b"game.GameSession", b"Explorez la cour", b"game.KeyPickup",
                   b"game.LockedDoor", b"game.ExitTrigger"]:
        if marker not in binary:
            raise ValueError(f"Shipping omits courtyard interface/codec: {marker!r}")
    manifest = Path(__file__).resolve().parents[1] / "assets/playable_manifest.json"
    for name in json.loads(manifest.read_text(encoding="utf-8"))["files"]:
        if "bin/assets/" + name not in installed:
            raise ValueError(f"Shipping omits courtyard level data: {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    args = parser.parse_args()
    metadata = json.loads((args.build / "somnium-project.json").read_text(encoding="utf-8"))
    commands = json.loads((args.build / "compile_commands.json").read_text(encoding="utf-8"))
    installed = json.loads((args.build / "shipping-install-files.json").read_text(encoding="utf-8"))["files"]
    validate(commands, Path(metadata["host"]).read_bytes(), installed)
    print("Courtyard shipping: interface, codecs and complete level present")


if __name__ == "__main__":
    main()
