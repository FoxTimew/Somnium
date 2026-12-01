# Exercises shipping guards against injected targets, sources and enabled features.
# The production check additionally reads the real generated CMake/Ninja graph in every CI run.
import unittest
import json
from pathlib import Path
from check_shipping import validate, validate_animation, validate_audio, validate_fonts, validate_ui, validate_playable


class ShippingTests(unittest.TestCase):
    cache = "SOMNIUM_DATA_MODE:STRING=COOKED\nSOMNIUM_ENABLE_DEBUG_UI:BOOL=OFF\n"

    def test_playable_services_defaults_codecs_and_level_data_are_required(self):
        commands = [{"file": "/repo/" + name} for name in [
            "engine/runtime/src/play_session.cpp", "engine/runtime/src/game_commands.cpp",
            "game/src/objectives.cpp", "game/src/objective_codecs.cpp", "game/src/sound_cue.cpp"]]
        markers = [b"game.KeyPickup", b"game.LockedDoor", b"game.ExitTrigger",
                   b"scenes/playable.json", b"input/playable.json"]
        manifest = Path(__file__).resolve().parents[1] / "assets/playable_manifest.json"
        installed = ["bin/assets/" + name for name in json.loads(manifest.read_text(encoding="utf-8"))["files"]]
        validate_playable(commands, installed, b" ".join(markers))
        for index in range(len(commands)):
            with self.assertRaisesRegex(ValueError, "source"):
                validate_playable(commands[:index] + commands[index + 1:])
        for index in range(len(installed)):
            with self.assertRaisesRegex(ValueError, "level data"):
                validate_playable(commands, installed[:index] + installed[index + 1:])
        for marker in markers:
            with self.assertRaisesRegex(ValueError, "codec or default"):
                validate_playable(commands, binary=b" ".join(markers).replace(marker, b""))

    def test_game_ui_is_required_independently_of_debug_ui(self):
        commands = [{"file": "/repo/" + name} for name in ["engine/ui/src/context.cpp",
            "engine/ui/src/layout.cpp", "engine/ui/src/interaction.cpp", "engine/renderer/src/ui_renderer.cpp",
            "engine/runtime/src/ui_rendering.cpp", "game/src/interface.cpp", "game/src/interface_codec.cpp"]]
        products = ["bin/assets/shaders/" + name for name in ["uiVertex.vsMain.vert.json", "uiFragment.psMain.frag.json"]]
        validate("somnium_ui: phony", commands, self.cache)
        validate_ui(commands, products)
        validate_ui(commands, products, b"game.GameSession Explorez la cour")
        for marker in [b"game.GameSession", b"Explorez la cour"]:
            with self.assertRaisesRegex(ValueError, "binary"):
                validate_ui(commands, products, marker)
        for index in range(len(commands)):
            with self.assertRaisesRegex(ValueError, "source"):
                validate_ui(commands[:index] + commands[index + 1:])
        for index in range(len(products)):
            with self.assertRaisesRegex(ValueError, "shader"):
                validate_ui(commands, products[:index] + products[index + 1:])

    def test_fonts_ship_as_products_without_rasterizer_or_ttf(self):
        commands = [{"file": "/repo/engine/assets/src/" + name} for name in ["font.cpp", "font_loader.cpp"]]
        products = ["bin/assets/fonts/noto/" + name for name in
                    ["font.json", "OFL.txt", "atlas-1.r8", "atlas-2.r8", "atlas-3.r8", "atlas-4.r8"]]
        validate_fonts(commands, products)
        for removed in range(len(products)):
            with self.assertRaisesRegex(ValueError, "product"):
                validate_fonts(commands, products[:removed] + products[removed + 1:])
        with self.assertRaisesRegex(ValueError, "source"):
            validate_fonts(commands[:1])
        for forbidden in ["bin/assets/fonts/Noto.ttf", "bin/assets/other.OTF", "bin/somnium_font_bake.exe"]:
            with self.assertRaisesRegex(ValueError, "rasterizer"):
                validate_fonts(commands, products + [forbidden])

    def test_audio_is_required_without_its_diagnostics(self):
        commands = [{"file": "/repo/" + path} for path in [
            "engine/assets/src/sound_loader.cpp", "engine/audio/src/device.cpp",
            "engine/scene/src/audio_codec.cpp", "engine/runtime/src/scene_audio.cpp"]]
        binary = b"somnium.AudioSource somnium.AudioListener"
        validate_audio(commands, binary, ["bin/sandbox.exe"])
        for removed in range(len(commands)):
            with self.assertRaisesRegex(ValueError, "source"):
                validate_audio(commands[:removed] + commands[removed + 1:])
        for codec in [b"somnium.AudioSource", b"somnium.AudioListener"]:
            with self.assertRaisesRegex(ValueError, "codec"):
                validate_audio(commands, binary.replace(codec, b""))
        with self.assertRaisesRegex(ValueError, "panel"):
            validate_audio(commands, binary + b"Application settings / not saved in scene")
        for executable in ["bin/somnium_audio_output.exe", "bin/somnium_audio_lifecycle"]:
            with self.assertRaisesRegex(ValueError, "diagnostic executable"):
                validate_audio(commands, binary, [executable])

    def test_animation_is_required_in_graph_binary_and_installation(self):
        commands = [{"file": path} for path in ["C:\\repo\\engine\\assets\\src\\animation_import.cpp",
                    "/repo/engine/scene/src/animation.cpp", "/repo/engine/scene/src/animation_codec.cpp"]]
        installed = ["bin/assets/shaders/modelSkinned.vsMain.vert.json"]
        validate_animation(commands, b"somnium.AnimationPlayer", installed)
        for removed in range(len(commands)):
            with self.assertRaisesRegex(ValueError, "source"):
                validate_animation(commands[:removed] + commands[removed + 1:])
        with self.assertRaisesRegex(ValueError, "codec"):
            validate_animation(commands, b"other-component", installed)
        with self.assertRaisesRegex(ValueError, "shader"):
            validate_animation(commands, b"somnium.AnimationPlayer", [])

    def test_static_game_and_existing_build_tools_are_allowed(self):
        validate("somnium_game: phony\nsandbox_lambert_vert_shaders: phony",
                 [{"file": "game/src/sandbox_game.cpp", "command": "c++ -c game.cpp"}], self.cache)
        validate("somnium_scene: phony", [{"file": "engine/scene/src/serialization.cpp"}], self.cache)

    def test_each_optional_target_is_rejected(self):
        for target in ["TracyClient", "somnium_imgui", "somnium_platform_imgui", "somnium_gpu_imgui",
                       "somnium_debug_ui", "somnium_iteration", "somnium_editor_camera",
                       "somnium_file_watch", "somnium_shader_reload", "somnium_game_module",
                       "somnium_module_loader", "somnium_engine_shared", "somnium_game_v2",
                       "somnium_game_bad_abi", "somnium_game_missing_symbol", "spike_v1",
                       "spike_palette", "spike_audio", "spike_ui", "spike_font_bake", "spike_atlas", "somnium_font_bake"]:
            with self.subTest(target=target), self.assertRaisesRegex(ValueError, "target"):
                validate(target + ": phony", [], self.cache)

    def test_sources_are_rejected_on_both_path_styles(self):
        for source in ["engine/platform/src/file_watch.cpp", "engine/platform/src/module_loader.cpp",
                       "engine/renderer/src/shader_reload.cpp", "engine/runtime/src/shader_reload.cpp",
                       "engine/runtime/tests/shader_reload_offscreen.cpp", "engine/runtime/src/edit_session.cpp",
                       "engine/runtime/src/iteration_session.cpp", "engine/platform/src/source_files.cpp",
                       "engine/platform/src/source_files_atomic.cpp", "engine/runtime/src/scene_editor.cpp",
                       "game/tests/iteration_benchmark.cpp", "game/src/module_entry.cpp",
                       "game/tests/module_reload.cpp", "engine/runtime/src/module_abi.cpp",
                       "engine/runtime/src/gameplay_reload.cpp",
                       "engine/debug_ui/src/editor_camera.cpp", "tools/hot_reload_spike/module.cpp",
                       "tools/content_spikes/audio.cpp", "tools/content_spikes/palette.cpp",
                       "tools/ui_spike/render.cpp", "tools/ui_spike/font_bake.cpp", "tools/fonts/bake.cpp"]:
            for path in ["/repo/" + source, "C:\\repo\\" + source.replace("/", "\\")]:
                with self.subTest(path=path), self.assertRaisesRegex(ValueError, "source"):
                    validate("", [{"file": path}], self.cache)

    def test_enabled_options_are_rejected(self):
        for feature in ["ITERATION", "SHADER_RELOAD", "GAMEPLAY_RELOAD", "PROFILING"]:
            for value in ["ON", "TRUE", "1", "YES"]:
                with self.subTest(feature=feature, value=value), self.assertRaisesRegex(ValueError, "enables"):
                    validate("", [], self.cache + f"SOMNIUM_ENABLE_{feature}:BOOL={value}\n")

    def test_definitions_cannot_hide_in_an_otherwise_allowed_source(self):
        for definition in ["/DSOMNIUM_ENABLE_ITERATION", "-DSOMNIUM_ENABLE_PROFILING=0", "-DSOMNIUM_ENABLE_GAMEPLAY_RELOAD=1",
                           "-DSOMNIUM_ENABLE_SHADER_RELOAD=0"]:
            for flags in [{"command": "c++ " + definition}, {"arguments": ["c++", definition]}]:
                with self.subTest(flags=flags), self.assertRaisesRegex(ValueError, "definition"):
                    validate("", [{"file": "engine/runtime/src/engine.cpp", **flags}], self.cache)

    def test_development_root_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "cooked"):
            validate("", [], "SOMNIUM_DATA_MODE:STRING=DEVELOPMENT\n")
        with self.assertRaisesRegex(ValueError, "source root"):
            validate("", [{"file": "sandbox/main.cpp", "command": "c++ -DSOMNIUM_DEVELOPMENT_ASSETS=x"}], self.cache)


if __name__ == "__main__":
    unittest.main()
