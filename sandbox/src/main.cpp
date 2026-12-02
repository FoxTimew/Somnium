// Assembles the concrete game and engine without exposing SDL to the launcher.
// Bounded runs exercise the ordinary event-driven shutdown path for CI.
#include <somnium/core/log.hpp>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include <somnium/runtime/reloadable_game.hpp>
#else
#include <somnium/game/codecs.hpp>
#include <somnium/game/sandbox_game.hpp>
#endif
#include <somnium/runtime/engine.hpp>

#include <array>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

int main(int argc, char** argv) {
    somnium::runtime::RunOptions options;
    std::string captureOutput;
#if defined(SOMNIUM_ENABLE_ITERATION)
    std::string iterationOutput;
    std::string moduleRoot;
#endif
    somnium::runtime::EngineConfig config;
#if defined(SOMNIUM_DEVELOPMENT_ASSETS)
    const std::array<std::string_view, 1> roots{SOMNIUM_DEVELOPMENT_ASSETS};
    config.dataRoots = roots;
#if defined(SOMNIUM_ENABLE_ITERATION)
    config.sourceRoot = roots.front();
#endif
#endif
    config.scenePath = "scenes/playable.json";
    config.inputPath = "input/playable.json";
    for (int index = 1; index < argc;) {
        const std::string_view key(argv[index++]);
        if (key == "--mute") {
            config.muted = true;
            continue;
        }
        if (index >= argc) {
            std::fputs("Usage: sandbox [--frames N] [--backend vulkan|direct3d12|metal] [--replay "
                       "path] [--scene path] [--input path] [--width N] [--height N] "
                       "[--capture-step N] [--capture-output prefix] [--gain 0..4] [--mute]\n",
                       stderr);
            return 2;
        }
        const char* argument = argv[index++];
        const std::string_view value(argument);
        if (key == "--backend")
            config.backend = value;
        else if (key == "--gain") {
            char* end = nullptr;
            errno = 0;
            const float gain = std::strtof(argument, &end);
            if (errno != 0 || end == argument || end != argument + value.size() ||
                !std::isfinite(gain) || gain < 0 || gain > somnium::core::kMaxAudioGain) {
                std::fputs("--gain requires a finite number in [0,4]\n", stderr);
                return 2;
            }
            config.gain = gain;
        }
#if defined(SOMNIUM_ENABLE_ITERATION)
        else if (key == "--mode") {
            if (value != "edit" && value != "play")
                return 2;
            options.startEditing = value == "edit";
        } else if (key == "--watch-shaders") {
            if (value != "on" && value != "off")
                return 2;
            options.watchShaders = value == "on";
        } else if (key == "--watch-gameplay") {
            if (value != "on" && value != "off")
                return 2;
            options.watchGameplay = value == "on";
        } else if (key == "--module-root") {
            moduleRoot = value;
        } else if (key == "--source-root")
            config.sourceRoot = value;
        else if (key == "--editor-replay")
            config.editorReplayPath = value;
        else if (key == "--iteration-report") {
            iterationOutput = value;
            options.iterationReport = true;
        }
#endif
        else if (key == "--scene")
            config.scenePath = value;
        else if (key == "--input")
            config.inputPath = value;
        else if (key == "--width" || key == "--height") {
            auto& extent = key == "--width" ? config.width : config.height;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), extent);
            const auto minimum = key == "--width" ? somnium::core::kUiReferenceWidth
                                                  : somnium::core::kUiReferenceHeight;
            if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() ||
                extent < static_cast<int>(minimum) || extent > 16384)
                return 2;
        } else if (key == "--replay")
            config.replayPath = value;
        else if (key == "--capture-output") {
            captureOutput = value;
            options.captureFrame = true;
        } else if (key == "--frames" || key == "--capture-step") {
            auto& count = key == "--frames" ? options.frameLimit : options.captureSteps;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), count);
            if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || count == 0)
                return 2;
        } else
            return 2;
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    auto game = somnium::runtime::ReloadableGame::create({moduleRoot});
    if (!game) {
        somnium::Log::write("sandbox", somnium::Log::Level::Error, game.error().message);
        return 1;
    }
#else
    somnium::game::SandboxGame game;
#endif
    auto engine = somnium::runtime::Engine::create(config);
    if (!engine) {
        somnium::Log::write("sandbox", somnium::Log::Level::Error, engine.error().message);
        return 1;
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    auto result = (*engine)->run(**game, options);
#else
    somnium::scene::CodecRegistry codecs;
    auto registered = somnium::scene::registerBuiltinCodecs(codecs);
    if (!registered) {
        somnium::Log::write("sandbox", somnium::Log::Level::Error, registered.error().message);
        return 1;
    }
    registered = somnium::game::registerCodecs(codecs);
    if (!registered) {
        somnium::Log::write("sandbox", somnium::Log::Level::Error, registered.error().message);
        return 1;
    }
    auto result = (*engine)->run(game, codecs, options);
#endif
    if (!result) {
        somnium::Log::write("sandbox", somnium::Log::Level::Error, result.error().message);
        return 1;
    }
    std::printf("frames=%llu fixed_steps=%llu alpha=%.6f dropped_seconds=%.6f\n",
                static_cast<unsigned long long>(result->frames),
                static_cast<unsigned long long>(result->fixedSteps), result->interpolationAlpha,
                result->droppedSeconds);
    const auto& capturedFrame = result->capture;
#if defined(SOMNIUM_ENABLE_ITERATION)
    if (options.iterationReport) {
        std::ofstream report(iterationOutput, std::ios::binary);
        report << result->editorReport;
        report.close();
        if (!report) {
            somnium::Log::write("sandbox", somnium::Log::Level::Error,
                                "Could not write iteration report");
            return 1;
        }
    }
#endif
    if (capturedFrame) {
        const auto& capture = *capturedFrame;
        std::ofstream pixels(captureOutput + ".rgba", std::ios::binary);
        pixels.write(reinterpret_cast<const char*>(capture.rgba.data()),
                     static_cast<std::streamsize>(capture.rgba.size()));
        pixels.close();
        std::ofstream metadata(captureOutput + ".json");
        const somnium::scene::Json description = {{"version", 1},
                                                  {"width", capture.width},
                                                  {"height", capture.height},
                                                  {"format", "RGBA8"},
                                                  {"encoding", "sRGB"},
                                                  {"steps", result->fixedSteps},
                                                  {"debug_ui", capture.debugUi},
                                                  {"game_ui_quads", capture.gameUiQuads},
                                                  {"source", "engine-composed-frame"}};
        metadata << description.dump(2) << '\n';
        metadata.close();
        if (!pixels || !metadata) {
            somnium::Log::write("sandbox", somnium::Log::Level::Error,
                                "Could not write frame capture");
            return 1;
        }
    }
    somnium::Log::flush();
    return 0;
}
