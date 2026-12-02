// Qualifies the real game's UI extraction, resource cache and renderer after warm-up.
// Paired wall-time measurements include identical blocking readback, never GPU timestamps.
#include "allocation_probe.hpp"
#include "play_session.hpp"
#include "scene_rendering.hpp"
#include "test_audio.hpp"
#include "ui_rendering.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/platform.hpp>
#include <somnium/runtime/game_module.hpp>
#include <somnium/scene/animation.hpp>

somnium::Result<somnium::runtime::Gameplay*>
createProject(somnium::runtime::ModuleRegistration& registration);

namespace {
using namespace somnium;
// NOLINTBEGIN(bugprone-macro-parentheses)
#define SOMNIUM_TEST_TRY(name, expression)                                                         \
    auto name = (expression);                                                                      \
    if (!name)                                                                                     \
    return tl::unexpected(name.error())
// NOLINTEND(bugprone-macro-parentheses)
struct Paths {
    std::string_view products, sources;
    std::filesystem::path output;
    scene::Json configuration;
};
struct Targets {
    gpu::Device& device;
    gpu::Texture linear{}, depth{}, encoded{};
    ~Targets() {
        for (auto texture : {linear, depth, encoded})
            if (texture)
                (void)device.destroy(texture);
    }
};
scene::Json distribution(std::vector<double> samples) {
    std::sort(samples.begin(), samples.end());
    return {{"minimum_ms", samples.front()},
            {"median_ms", samples[samples.size() / 2]},
            {"p95_ms", samples[(samples.size() * 95 + 99) / 100 - 1]},
            {"maximum_ms", samples.back()}};
}
Result<void> execute(gpu::Device& device, const Paths& paths) {
    const std::array roots{paths.products, paths.sources};
    SOMNIUM_TEST_TRY(reader, platform::FileReader::createOrdered(roots));
    assets::ModelLoader modelLoader;
    assets::SoundLoader soundLoader;
    assets::FontLoader fontLoader;
    assets::ImageLoader imageLoader;
    assets::AssetManager<assets::Model> models(*reader, modelLoader);
    assets::AssetManager<assets::Sound> sounds(*reader, soundLoader);
    assets::AssetManager<assets::Font> fonts(*reader, fontLoader);
    assets::AssetManager<assets::Image> images(*reader, imageLoader);
    scene::AssetContext assets{models, &sounds, &fonts, &images};
    runtime::ModuleRegistration registration;
    auto& codecs = registration.codecs;
    SOMNIUM_TEST_TRY(builtin, scene::registerBuiltinCodecs(codecs));
    SOMNIUM_TEST_TRY(created, createProject(registration));
    if (!*created)
        return tl::unexpected(Error{ErrorCode::InvalidState, "Project factory returned null"});
    std::unique_ptr<runtime::Gameplay> owned(*created);
    auto& game = *owned;
    SOMNIUM_TEST_TRY(scenePath, scene::readString(paths.configuration, "scene"));
    SOMNIUM_TEST_TRY(inputPath, scene::readString(paths.configuration, "input"));
    SOMNIUM_TEST_TRY(fontPath, scene::readString(paths.configuration, "font"));
    SOMNIUM_TEST_TRY(prefix, scene::readString(paths.configuration, "counter_prefix"));
    SOMNIUM_TEST_TRY(separator, scene::readString(paths.configuration, "counter_separator"));
    if (prefix->size() + separator->size() > 48)
        return tl::unexpected(Error{ErrorCode::CapacityExceeded, "Counter labels exceed 48 bytes"});
    SOMNIUM_TEST_TRY(world, scene::load(*reader, *scenePath, codecs, &assets));
    SOMNIUM_TEST_TRY(mapping, input::Configuration::load(*reader, *inputPath));
    input::Input input(std::move(*mapping));
    host::Decisions audio(sounds);
    SOMNIUM_TEST_TRY(started, game.start(**world, {input.configuration(), 0, &audio}));
    struct StopGame {
        runtime::Gameplay& game;
        std::unique_ptr<scene::World>& world;
        runtime::ModuleRegistration& registration;
        ~StopGame() {
            game.stop(*world);
            if (registration.detach)
                registration.detach(*world);
        }
    } stop{game, *world, registration};
    runtime::PlaySession play(*world, game, codecs, input, &assets, &audio);
    SOMNIUM_TEST_TRY(services, play.reset(0));
    SOMNIUM_TEST_TRY(propagated, (*world)->propagate());
    SOMNIUM_TEST_TRY(linearRenderer,
                     renderer::Renderer::create(device, *reader, gpu::ColorFormat::Rgba16Float));
    SOMNIUM_TEST_TRY(directRenderer,
                     renderer::Renderer::create(device, *reader, gpu::ColorFormat::Rgba8Srgb));
    runtime::SceneRendering linearScene(**linearRenderer, models),
        directScene(**directRenderer, models);
    SOMNIUM_TEST_TRY(preparedLinear, linearScene.prepare(**world));
    SOMNIUM_TEST_TRY(preparedDirect, directScene.prepare(**world));
    SOMNIUM_TEST_TRY(resources, runtime::UiRendering::create(device, fonts, images));
    SOMNIUM_TEST_TRY(preparedUi, (*resources)->prepare(**world));
    SOMNIUM_TEST_TRY(uiRenderer, renderer::UiRenderer::create(device, *reader));
    constexpr core::Extent2D extent{1280, 720};
    Targets targets{device};
    SOMNIUM_TEST_TRY(linear, device.createTexture({gpu::TextureKind::ColorRgba16Float, extent.width,
                                                   extent.height, (*world)->settings.clearColor}));
    targets.linear = *linear;
    SOMNIUM_TEST_TRY(
        depth, device.createTexture({gpu::TextureKind::Depth32, extent.width, extent.height}));
    targets.depth = *depth;
    SOMNIUM_TEST_TRY(encoded, device.createTexture({gpu::TextureKind::ColorRgba8Srgb, extent.width,
                                                    extent.height, (*world)->settings.clearColor}));
    targets.encoded = *encoded;
    assets::FontHandle font;
    for (auto handle : (*world)->requestedFonts()) {
        SOMNIUM_TEST_TRY(path, (*world)->fontPath(handle));
        if (*path == *fontPath)
            font = handle;
    }
    if (!font)
        return tl::unexpected(
            Error{ErrorCode::NotFound, "Counter font was not requested by the project"});
    core::QuadList list;
    list.extent = extent;
    list.quads.reserve(core::kMaxUiQuads);
    std::uint64_t tick = 0;
    const auto emit = [&]() -> Result<void> {
        list.quads.clear();
        ui::Context context(list, **resources);
        SOMNIUM_TEST_TRY(emitted, game.emitInterface(**world, context));
        // Variable time/counter text exercises the same immediate emission path in this test.
        std::array<char, 96> label{};
        auto* cursor = std::copy(prefix->begin(), prefix->end(), label.data());
        auto time = std::to_chars(cursor, label.data() + label.size(), tick / 60);
        if (time.ec != std::errc{})
            return tl::unexpected(Error{ErrorCode::CapacityExceeded, "Counter text overflow"});
        cursor = std::copy(separator->begin(), separator->end(), time.ptr);
        auto steps = std::to_chars(cursor, label.data() + label.size(), tick);
        if (steps.ec != std::errc{})
            return tl::unexpected(Error{ErrorCode::CapacityExceeded, "Counter text overflow"});
        return context.label(
            {24, 24, 700, 48}, font,
            std::string_view(label.data(), static_cast<std::size_t>(steps.ptr - label.data())));
    };
    const auto advance = [&]() -> Result<void> {
        SOMNIUM_TEST_TRY(state, input.advance(tick));
        audio.step = tick;
        audio.collecting = true;
        SOMNIUM_TEST_TRY(updated,
                         play.step({core::kFixedStepSeconds, tick, *state, &audio, extent}));
        audio.collecting = false;
        SOMNIUM_TEST_TRY(transformed, (*world)->propagate());
        ++tick;
        return {};
    };
    const auto render = [&](unsigned mode) -> Result<void> {
        auto& scene = mode == 0 ? directScene : linearScene;
        auto& renderer = mode == 0 ? **directRenderer : **linearRenderer;
        SOMNIUM_TEST_TRY(prepared, scene.prepare(**world));
        SOMNIUM_TEST_TRY(bound, (*resources)->prepare(**world));
        SOMNIUM_TEST_TRY(extracted, scene.extract(**world, 1, {extent.width, extent.height}));
        if (mode == 2) {
            SOMNIUM_TEST_TRY(emitted, emit());
        }
        const auto& frame = scene.frame();
        SOMNIUM_TEST_TRY(begun, device.beginFrame());
        auto status = renderer.record(
            {mode == 0 ? targets.encoded : targets.linear, targets.depth, frame.clearColor},
            frame.uniforms, frame.draws);
        if (status && mode == 2)
            status =
                (*uiRenderer)
                    ->record({targets.linear, {}, {}, 1, true}, list, (*resources)->bindings());
        if (status && mode != 0)
            status = device.resolveColor({.linear = targets.linear, .encoded = targets.encoded});
        if (!status) {
            (void)device.finishFrame();
            return status;
        }
        return device.submitFrame();
    };
    for (unsigned warm = 0; warm < 6; ++warm) {
        SOMNIUM_TEST_TRY(updated, advance());
        for (unsigned mode = 0; mode < 3; ++mode) {
            SOMNIUM_TEST_TRY(rendered, render(mode));
        }
    }
    std::size_t allocations = 0;
    for (unsigned sample = 0; sample < 120; ++sample) {
        testing::beginAllocationProbe();
        auto updated = advance();
        auto rendered = updated ? render(2) : updated;
        allocations += testing::endAllocationProbe();
        if (!rendered)
            return rendered;
    }
    if (allocations != 0)
        return tl::unexpected(
            Error{ErrorCode::InvalidState, "Steady game/UI/resource/renderer path allocated " +
                                               std::to_string(allocations) + " times"});
    SOMNIUM_TEST_TRY(pixels, device.readback(targets.encoded));
    std::ofstream capture(paths.output / "composed.rgba", std::ios::binary);
    capture.write(reinterpret_cast<const char*>(pixels->data()),
                  static_cast<std::streamsize>(pixels->size()));
    capture.close();
    if (!capture)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write composed proof"});
    std::array<std::vector<double>, 3> samples;
    for (auto& values : samples)
        values.reserve(60);
    // Alternate ordering and amortize the common readback over eight complete frames.
    // This measures end-to-end throughput, not latency inferred from driver timestamps.
    constexpr unsigned batchFrames = 8;
    for (unsigned sample = 0; sample < 60; ++sample)
        for (unsigned order = 0; order < 3; ++order) {
            const auto mode = sample % 2 == 0 ? order : 2 - order;
            const auto before = std::chrono::steady_clock::now();
            for (unsigned frame = 0; frame < batchFrames; ++frame) {
                SOMNIUM_TEST_TRY(rendered, render(mode));
            }
            SOMNIUM_TEST_TRY(completed, device.readback(targets.encoded));
            samples[mode].push_back(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before)
                    .count() /
                batchFrames);
        }
    std::vector<double> compositionDelta, uiDelta;
    for (std::size_t index = 0; index < samples[0].size(); ++index) {
        compositionDelta.push_back(samples[1][index] - samples[0][index]);
        uiDelta.push_back(samples[2][index] - samples[0][index]);
    }
    std::ofstream report(paths.output / "measurement.json");
#if defined(_WIN32) && defined(SOMNIUM_ENGINE_SHARED)
    constexpr auto allocationScope = "executable only; static Debug required for the shared engine";
#else
    constexpr auto allocationScope = "complete C++ new path";
#endif
    report << scene::Json{{"backend", device.info().driver},
                          {"device", device.info().name},
                          {"debug", SOMNIUM_GPU_DEBUG != 0},
                          {"width", extent.width},
                          {"height", extent.height},
                          {"steady_cpp_allocations", allocations},
                          {"allocation_scope", allocationScope},
                          {"steady_frames", 120},
                          {"timing_batch_frames", batchFrames},
                          {"game_ui_quads", list.quads.size()},
                          {"method", "alternating real-game paths, eight frames per batch; wall "
                                     "time per frame includes one eighth of common blocking "
                                     "readback; no GPU timestamps"},
                          {"direct_scene", distribution(samples[0])},
                          {"linear_scene_resolve", distribution(samples[1])},
                          {"linear_scene_ui_resolve", distribution(samples[2])},
                          {"paired_composition_delta", distribution(compositionDelta)},
                          {"paired_full_ui_delta", distribution(uiDelta)},
                          {"samples_ms", samples}}
                  .dump(2)
           << '\n';
    report.close();
    if (!report)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write composition measurement"});
    return {};
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 6)
        return 2;
    const std::string_view backend(argv[1]);
    if (backend != "direct3d12" && backend != "vulkan" && backend != "metal")
        return 2;
    auto platform = platform::Platform::createHeadless();
    if (!platform) {
        std::cerr << platform.error().message << '\n';
        return 77;
    }
    auto device = gpu::Device::create({backend == "vulkan"  ? gpu::Backend::Vulkan
                                       : backend == "metal" ? gpu::Backend::Metal
                                                            : gpu::Backend::D3D12,
                                       SOMNIUM_GPU_DEBUG != 0});
    if (!device) {
        std::cerr << device.error().message << '\n';
        return 77;
    }
    std::ifstream specification(
        std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(argv[4]))),
        std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(specification), {}};
    const auto configuration = scene::Json::parse(source, nullptr, false);
    if (!configuration.is_object()) {
        std::cerr << "Invalid composition scenario JSON\n";
        return 2;
    }
    auto result = execute(
        **device,
        {argv[2], argv[3],
         std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(argv[5]))),
         configuration});
    if (!result) {
        std::cerr << result.error().message << '\n';
        return 1;
    }
    std::cout << "GAME_UI_PROOF_COMPLETE\n";
    return 0;
}
