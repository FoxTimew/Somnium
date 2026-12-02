# Verifies shipping's generated graph, options and compiled sources, not just dead stripping.
# Development iteration services and the standalone spike must never enter this build.
import argparse
import json
from pathlib import Path
import re
import subprocess
import platform
import tempfile

FORBIDDEN_TARGET = re.compile(
    r"\b(?:TracyClient|spike_\w+|somnium_(?:imgui|platform_imgui|gpu_imgui|debug_ui|iteration\w*|"
    r"editor\w*|file_watch\w*|shader_reload\w*|game_module\w*|game_v2\w*|game_bad_\w*|game_missing_\w*|module_loader\w*|engine_shared|font_bake))\b")
ITERATION_OPTIONS = ("SOMNIUM_ENABLE_ITERATION", "SOMNIUM_ENABLE_SHADER_RELOAD",
                     "SOMNIUM_ENABLE_GAMEPLAY_RELOAD")
FORBIDDEN_SOURCE = re.compile(
    r"(?:imgui|/debug_ui/|/integration/|inspector|/hot_reload_spike/|/content_spikes/|/ui_spike/|/fonts/bake\.cpp|"
    r"/(?:file_watch|module_loader|module_entry|module_abi|module_reload|gameplay_reload|shader_reload|edit_session|iteration_session|iteration_benchmark|source_files|editor_camera|scene_editor)[^/]*\.)")


def validate(targets, commands, cache):
    if FORBIDDEN_TARGET.search(targets):
        raise ValueError("Shipping contains a forbidden UI/iteration/spike target")
    options = dict(re.findall(r"^([^/#\n][^:\n]*):[^=\n]+=(.*)$", cache, re.MULTILINE))
    if options.get("SOMNIUM_DATA_MODE", "").strip() != "COOKED":
        raise ValueError("Shipping must use a single cooked data root")
    for name in ("SOMNIUM_ENABLE_DEBUG_UI", "SOMNIUM_ENABLE_PROFILING", *ITERATION_OPTIONS):
        if options.get(name, "OFF").strip().upper() not in ("OFF", "FALSE", "0", "NO", "N", ""):
            raise ValueError(f"Shipping enables {name}")
    for command in commands:
        source = command["file"].replace("\\", "/").lower()
        flags = command.get("command", " ".join(command.get("arguments", [])))
        if any(name in flags for name in ("SOMNIUM_DEVELOPMENT_ASSETS", "SOMNIUM_PROJECT_DEVELOPMENT")):
            raise ValueError("Shipping contains the development source root")
        for name in (*ITERATION_OPTIONS, "SOMNIUM_ENABLE_PROFILING"):
            if re.search(r"(?:-D|/D)\s*" + name + r"(?:\b|=)", flags):
                raise ValueError(f"Shipping compiles with development definition {name}")
        if FORBIDDEN_SOURCE.search(source):
            raise ValueError(f"Shipping compiles an optional UI/iteration source: {source}")


def validate_animation(commands, binary=None, installed=None):
    sources = {entry["file"].replace("\\", "/").lower() for entry in commands}
    for source in ["engine/assets/src/animation_import.cpp", "engine/scene/src/animation.cpp",
                   "engine/scene/src/animation_codec.cpp"]:
        if not any(path.endswith(source) for path in sources):
            raise ValueError(f"Shipping omits required animation source: {source}")
    if binary is not None and b"somnium.AnimationPlayer" not in binary:
        raise ValueError("Shipping binary omits the AnimationPlayer codec")
    if installed is not None and not any(path.endswith("modelSkinned.vsMain.vert.json") for path in installed):
        raise ValueError("Shipping omits the skinning shader manifest")


def validate_audio(commands, binary=None, installed=None):
    sources = {entry["file"].replace("\\", "/").lower() for entry in commands}
    for source in ["engine/assets/src/sound_loader.cpp", "engine/audio/src/device.cpp",
                   "engine/scene/src/audio_codec.cpp", "engine/runtime/src/scene_audio.cpp"]:
        if not any(path.endswith(source) for path in sources):
            raise ValueError(f"Shipping omits required audio source: {source}")
    if binary is not None:
        for codec in [b"somnium.AudioSource", b"somnium.AudioListener"]:
            if codec not in binary:
                raise ValueError(f"Shipping binary omits the audio codec: {codec!r}")
        if b"Application settings / not saved in scene" in binary:
            raise ValueError("Shipping binary contains the audio diagnostic panel")
    if installed is not None and any(re.search(r"somnium_audio_(?:output|lifecycle)", path) for path in installed):
        raise ValueError("Shipping installs an audio diagnostic executable")


def validate_fonts(commands, installed=None, fonts=()):
    sources = {entry["file"].replace("\\", "/").lower() for entry in commands}
    for source in ["engine/assets/src/font.cpp", "engine/assets/src/font_loader.cpp"]:
        if not any(path.endswith(source) for path in sources):
            raise ValueError(f"Shipping omits required font source: {source}")
    if installed is not None:
        expected = ["font.json", "OFL.txt", *[f"atlas-{scale}.r8" for scale in range(1, 5)]]
        for font in fonts:
            for product in expected:
                if f"bin/assets/fonts/{font}/{product}" not in installed:
                    raise ValueError(f"Shipping omits a baked font product: {font}/{product}")
        if any(path.lower().endswith((".ttf", ".otf")) or "somnium_font_bake" in path for path in installed):
            raise ValueError("Shipping installs a font source or rasterizer")


def validate_ui(commands, installed=None, binary=None):
    sources = {entry["file"].replace("\\", "/").lower() for entry in commands}
    for source in ["engine/ui/src/context.cpp", "engine/ui/src/layout.cpp", "engine/ui/src/interaction.cpp",
                   "engine/renderer/src/ui_renderer.cpp", "engine/runtime/src/ui_rendering.cpp"]:
        if not any(path.endswith(source) for path in sources):
            raise ValueError(f"Shipping omits required game UI source: {source}")
    if installed is not None:
        for manifest in ["uiVertex.vsMain.vert.json", "uiFragment.psMain.frag.json"]:
            if f"bin/assets/shaders/{manifest}" not in installed:
                raise ValueError(f"Shipping omits a game UI shader: {manifest}")


def validate_playable(commands, installed=None, binary=None):
    sources = {entry["file"].replace("\\", "/").lower() for entry in commands}
    for source in ["engine/runtime/src/play_session.cpp", "engine/runtime/src/game_commands.cpp"]:
        if not any(path.endswith(source) for path in sources):
            raise ValueError(f"Shipping omits a required playable source: {source}")


def validate_project(project, descriptor, installed):
    for name in ("scene", "input"):
        if descriptor[name] != project[name]:
            raise ValueError(f"Shipping project default differs from manifest: {name}")
    if descriptor["data_roots"] or descriptor["source_root"] or descriptor["module_root"]:
        raise ValueError("Shipping project descriptor contains a development root")
    for name in project["export"]["assets"]:
        if "bin/assets/" + name not in installed:
            raise ValueError(f"Shipping omits declared level data: {name}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("--verify-binary", action="store_true")
    args = parser.parse_args()
    args.build = args.build.resolve()
    targets = subprocess.run(["cmake", "--build", str(args.build), "--target", "help"],
                             check=True, capture_output=True, text=True).stdout
    commands = json.loads((args.build / "compile_commands.json").read_text(encoding="utf-8"))
    cache = (args.build / "CMakeCache.txt").read_text(encoding="utf-8")
    try:
        validate(targets, commands, cache)
        validate_animation(commands)
        validate_audio(commands)
        validate_fonts(commands)
        validate_ui(commands)
        validate_playable(commands)
    except ValueError as error:
        raise SystemExit(str(error)) from error
    if args.verify_binary:
        metadata = json.loads((args.build / "somnium-project.json").read_text(encoding="utf-8"))
        project = json.loads(Path(metadata["manifest"]).read_text(encoding="utf-8"))
        binary = Path(metadata["host"])
        if platform.system() == "Windows":
            command = ["dumpbin", "/DEPENDENTS", str(binary)]
        elif platform.system() == "Darwin":
            command = ["otool", "-L", str(binary)]
        else:
            command = ["readelf", "-d", str(binary)]
        imports = subprocess.check_output(command, text=True, encoding="utf-8", errors="replace")
        forbidden = re.compile(r"somnium_engine_shared|somnium_game_module|shadercross|dxcompiler|tracy", re.I)
        if forbidden.search(imports):
            raise SystemExit("Shipping binary imports a development service/tool")
        # A fresh owned stage avoids accepting or rejecting stale files from an earlier install.
        with tempfile.TemporaryDirectory(prefix="shipping-install-check-", dir=args.build) as temporary:
            installation = Path(temporary).resolve()
            if installation.parent != args.build:
                raise SystemExit("Shipping staging directory escaped its build")
            subprocess.run(["cmake", "--install", str(args.build), "--prefix", str(installation)], check=True)
            files = sorted(path.relative_to(installation).as_posix()
                           for path in installation.rglob("*") if path.is_file())
            validate_animation(commands, binary.read_bytes(), files)
            validate_audio(commands, binary.read_bytes(), files)
            validate_fonts(commands, files, [font["id"] for font in project["fonts"]])
            validate_ui(commands, files, binary.read_bytes())
            validate_playable(commands)
            descriptor = json.loads((installation / "bin/assets/project.json").read_text(encoding="utf-8"))
            validate_project(project, descriptor, files)
            for path in files:
                if forbidden.search(Path(path).name):
                    raise SystemExit(f"Shipping installs a development binary: {path}")
            (args.build / "shipping-install-files.json").write_text(json.dumps(
                {"version": 1, "status": "validated", "files": files}, indent=2) + "\n", encoding="utf-8")
        print("Shipping binary imports and installed files: no shared engine, game module or tool")
    print("Shipping graph: no debug UI, inspector, iteration services, shared engine/game module or spike; cooked root only")


if __name__ == "__main__":
    main()
