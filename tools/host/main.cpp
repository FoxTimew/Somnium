// Runs a project selected by its validated launch descriptor, without game-specific includes.
// The same replay/capture options exercise the shared development host and static player.
#include "project_description.hpp"
#include <filesystem>
#include <somnium/core/log.hpp>
#include <somnium/runtime/game_module.hpp>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include <somnium/runtime/reloadable_game.hpp>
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

#if !defined(SOMNIUM_ENABLE_ITERATION)
somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration);
#endif
namespace {
std::filesystem::path native(std::string_view value) {
    return std::filesystem::path(
        std::u8string_view(reinterpret_cast<const char8_t*>(value.data()), value.size()));
}
} // namespace
int main(int argc, char** argv) {
    std::string_view descriptor;
    for (int index = 1; index < argc; ++index) {
        if (std::string_view(argv[index]) == "--project") {
            if (!descriptor.empty() || index + 1 >= argc)
                return 2;
            descriptor = argv[++index];
        }
    }
    auto project = somnium::host::loadProject(descriptor);
    if (!project) {
        somnium::Log::write("host", somnium::Log::Level::Error, project.error().message);
        return 1;
    }
    somnium::runtime::RunOptions options;
    std::string captureOutput;
#if defined(SOMNIUM_ENABLE_ITERATION)
    std::string iterationOutput;
    std::string moduleRoot;
#endif
    somnium::runtime::EngineConfig config;
    std::vector<std::string_view> roots;
    for (const auto& root : project->dataRoots)
        roots.push_back(root);
    config.dataRoots = roots;
    config.title = project->name;
    config.scenePath = project->scene;
    config.inputPath = project->input;
#if defined(SOMNIUM_ENABLE_ITERATION)
    config.sourceRoot = project->sourceRoot;
    moduleRoot = project->moduleRoot;
#endif
    for (int index = 1; index < argc;) {
        const std::string_view key(argv[index++]);
        if (key == "--mute") {
            config.muted = true;
            continue;
        }
        if (index >= argc) {
            std::fputs("Usage: somnium-host [--project descriptor] [--frames N] [--backend "
                       "vulkan|direct3d12|metal] [--replay "
                       "path] [--scene path] [--input path] [--width N] [--height N] "
                       "[--capture-step N] [--capture-output prefix] [--gain 0..4] [--mute]\n",
                       stderr);
            return 2;
        }
        const char* argument = argv[index++];
        const std::string_view value(argument);
        if (key == "--project")
            continue;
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
        somnium::Log::write("host", somnium::Log::Level::Error, game.error().message);
        return 1;
    }
#else
    somnium::runtime::ModuleRegistration registration;
    auto registered = somnium::scene::registerBuiltinCodecs(registration.codecs);
    if (!registered) {
        somnium::Log::write("host", somnium::Log::Level::Error, registered.error().message);
        return 1;
    }
    auto created = createProject(registration);
    if (!created) {
        somnium::Log::write("host", somnium::Log::Level::Error, created.error().message);
        return 1;
    }
    if (!*created) {
        somnium::Log::write("host", somnium::Log::Level::Error,
                            "Project factory returned no gameplay instance");
        return 1;
    }
    std::unique_ptr<somnium::runtime::Gameplay> game(*created);
#endif
    auto engine = somnium::runtime::Engine::create(config);
    if (!engine) {
        somnium::Log::write("host", somnium::Log::Level::Error, engine.error().message);
        return 1;
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    auto result = (*engine)->run(**game, options);
#else
    auto result = (*engine)->run(*game, registration.codecs, options);
#endif
    if (!result) {
        somnium::Log::write("host", somnium::Log::Level::Error, result.error().message);
        return 1;
    }
    std::printf("frames=%llu fixed_steps=%llu alpha=%.6f dropped_seconds=%.6f\n",
                static_cast<unsigned long long>(result->frames),
                static_cast<unsigned long long>(result->fixedSteps), result->interpolationAlpha,
                result->droppedSeconds);
    const auto& capturedFrame = result->capture;
#if defined(SOMNIUM_ENABLE_ITERATION)
    if (options.iterationReport) {
        std::ofstream report(native(iterationOutput), std::ios::binary);
        report << result->editorReport;
        report.close();
        if (!report) {
            somnium::Log::write("host", somnium::Log::Level::Error,
                                "Could not write iteration report");
            return 1;
        }
    }
#endif
    if (capturedFrame) {
        const auto& capture = *capturedFrame;
        std::ofstream pixels(native(captureOutput + ".rgba"), std::ios::binary);
        pixels.write(reinterpret_cast<const char*>(capture.rgba.data()),
                     static_cast<std::streamsize>(capture.rgba.size()));
        pixels.close();
        std::ofstream metadata(native(captureOutput + ".json"));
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
            somnium::Log::write("host", somnium::Log::Level::Error,
                                "Could not write frame capture");
            return 1;
        }
    }
    somnium::Log::flush();
    return 0;
}
