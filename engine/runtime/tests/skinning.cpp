// Exercises imported skins through World, interpolated extraction, renderer and SDL GPU.
// The independent oracle supplies all geometry, camera, timing and image expectations.
#include "allocation_probe.hpp"
#include "scene_rendering.hpp"
#include <SDL3/SDL_log.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/platform.hpp>
#include <somnium/scene/animation.hpp>

namespace {
using namespace somnium;
using Json = nlohmann::json;
struct Logs {
    std::atomic<unsigned> errors{0};
    SDL_LogOutputFunction previous = nullptr;
    void* previousData = nullptr;
    Logs() {
        SDL_GetLogOutputFunction(&previous, &previousData);
        SDL_SetLogPriorities(SDL_LOG_PRIORITY_VERBOSE);
        SDL_SetLogOutputFunction(callback, this);
    }
    ~Logs() {
        SDL_SetLogOutputFunction(previous, previousData);
    }
    static void SDLCALL callback(void* context, int category, SDL_LogPriority priority,
                                 const char* message) {
        auto& self = *static_cast<Logs*>(context);
        if (priority >= SDL_LOG_PRIORITY_ERROR)
            ++self.errors;
        if (self.previous)
            self.previous(self.previousData, category, priority, message);
    }
};
// NOLINTBEGIN(bugprone-macro-parentheses)
#define SOMNIUM_TEST_TRY(name, expression)                                                         \
    auto name = (expression);                                                                      \
    if (!name)                                                                                     \
    return tl::unexpected(name.error())
// NOLINTEND(bugprone-macro-parentheses)
struct Files {
    std::filesystem::path scene, output, shaders, fixtures;
};
Result<void> execute(gpu::Device& device, const Files& files) {
    std::ifstream source(files.scene);
    const auto config = Json::parse(source, nullptr, false);
    if (!config.is_object())
        return tl::unexpected(Error{ErrorCode::Io, "Invalid skinning configuration"});
    SOMNIUM_TEST_TRY(shaderReader,
                     platform::FileReader::create(files.shaders.parent_path().string()));
    SOMNIUM_TEST_TRY(fixtureReader, platform::FileReader::create(files.fixtures.string()));
    assets::ModelLoader loader;
    assets::AssetManager<assets::Model> manager(*fixtureReader, loader);
    scene::AssetContext context{manager};
    scene::World world(&context);
    SOMNIUM_TEST_TRY(model, world.requestModel(config.at("fixture").get<std::string>()));
    SOMNIUM_TEST_TRY(camera, world.create("camera"));
    const auto& lens = config.at("camera");
    world.registry().emplace<Camera>(*camera, lens.at("vertical_fov").get<float>(),
                                     lens.at("near").get<float>(), lens.at("far").get<float>());
    world.activeCamera = *camera;
    SOMNIUM_TEST_TRY(normal, world.create("normal"));
    SOMNIUM_TEST_TRY(mirror, world.create("mirror"));
    for (auto entity : {*normal, *mirror}) {
        world.registry().emplace<MeshRenderer>(entity, *model);
        world.registry().emplace<AnimationPlayer>(entity).loop = false;
    }
    std::array<entt::entity, core::kMaxFramePalettes - 2> stressEntities{};
    for (std::size_t index = 0; index < stressEntities.size(); ++index) {
        SOMNIUM_TEST_TRY(entity, world.create("allocation-stress-" + std::to_string(index)));
        stressEntities[index] = *entity;
        world.registry().emplace<MeshRenderer>(*entity, *model);
        world.registry().emplace<AnimationPlayer>(*entity);
    }
    const auto offset = config.at("mirror_translation").get<std::array<float, 3>>();
    SOMNIUM_TEST_TRY(mirrored,
                     world.teleport(*mirror, {.position = {offset[0], offset[1], offset[2]},
                                              .scale = {-1, 1, 1}}));
    const auto light = config.at("light").get<std::array<float, 3>>();
    SOMNIUM_TEST_TRY(lightEntity, world.create("light"));
    world.registry().emplace<DirectionalLight>(*lightEntity,
                                               glm::vec3(light[0], light[1], light[2]));
    SOMNIUM_TEST_TRY(renderer, renderer::Renderer::create(device, *shaderReader));
    runtime::SceneRendering rendering(**renderer, manager);
    const gpu::FrameSize size{config.at("width").get<std::uint32_t>(),
                              config.at("height").get<std::uint32_t>()};
    SOMNIUM_TEST_TRY(color,
                     device.createTexture({gpu::TextureKind::ColorRgba8, size.width, size.height}));
    SOMNIUM_TEST_TRY(depth,
                     device.createTexture({gpu::TextureKind::Depth32, size.width, size.height}));
    const gpu::RenderPass pass{*color, *depth, config.at("clear").get<std::array<float, 4>>()};
    SOMNIUM_TEST_TRY(prepared, rendering.prepare(world));
    const auto frame = [&]() -> Result<void> {
        SOMNIUM_TEST_TRY(extracted, rendering.extract(world, 1, size));
        SOMNIUM_TEST_TRY(begun, device.beginFrame());
        SOMNIUM_TEST_TRY(recorded, (*renderer)->record(pass, rendering.frame().uniforms,
                                                       rendering.frame().draws));
        return device.submitFrame();
    };
    SOMNIUM_TEST_TRY(
        cameraInitial,
        world.teleport(*camera, {.position = {0, 0, lens.at("translation_depth").get<float>()}}));
    for (unsigned i = 0; i < 32; ++i) {
        SOMNIUM_TEST_TRY(warmed, frame());
    }
    testing::beginAllocationProbe();
    auto* allocationWitness = ::operator new(16);
    const auto witnessed = testing::endAllocationProbe();
    ::operator delete(allocationWitness);
    if (witnessed == 0)
        return tl::unexpected(Error{ErrorCode::InvalidState, "Allocation probe is inactive"});
    std::size_t allocationCount = 0;
    for (unsigned i = 0; i < 128; ++i) {
        testing::beginAllocationProbe();
        world.beginStep();
        auto advanced = scene::advanceAnimations(world, core::kFixedStepSeconds);
        auto resources = rendering.prepare(world);
        auto rendered = advanced && resources
                            ? frame()
                            : Result<void>(tl::unexpected(
                                  Error{ErrorCode::InvalidState, "Animation step failed"}));
        allocationCount += testing::endAllocationProbe();
        if (!rendered)
            return rendered;
    }
    if (allocationCount)
        return tl::unexpected(
            Error{ErrorCode::InvalidState,
                  "Steady animation allocated " + std::to_string(allocationCount) + " times"});
    if (rendering.frame().paletteCount != core::kMaxFramePalettes)
        return tl::unexpected(
            Error{ErrorCode::InvalidState, "Allocation proof did not fill palettes"});
    for (auto entity : stressEntities) {
        SOMNIUM_TEST_TRY(retired, world.destroy(entity));
    }
    SOMNIUM_TEST_TRY(reduced, rendering.prepare(world));
    for (const auto& pose : config.at("poses")) {
        const auto clip = pose.at("clip").get<std::uint32_t>();
        for (auto entity : {*normal, *mirror}) {
            auto& player = world.registry().get<AnimationPlayer>(entity);
            player.clip = clip;
            player.time = player.previousTime = pose.at("time").get<double>();
        }
        const auto distance =
            lens.at(clip == 1 ? "singular_depth" : "translation_depth").get<float>();
        SOMNIUM_TEST_TRY(cameraPose, world.teleport(*camera, {.position = {0, 0, distance}}));
        SOMNIUM_TEST_TRY(rendered, frame());
        if (rendering.frame().paletteCount != 2 ||
            rendering.frame().draws[0].palette.size() != core::kMaxSkinJoints)
            return tl::unexpected(
                Error{ErrorCode::InvalidState, "Last-joint palette contract differs"});
        SOMNIUM_TEST_TRY(pixels, device.readback(*color));
        std::ofstream output(files.output / (pose.at("name").get<std::string>() + ".rgba"),
                             std::ios::binary);
        output.write(reinterpret_cast<const char*>(pixels->data()),
                     static_cast<std::streamsize>(pixels->size()));
        if (!output)
            return tl::unexpected(Error{ErrorCode::Io, "Cannot write skinning capture"});
    }
    // Renderer rejects an oversized draw palette before SDL records it.
    auto invalid = rendering.frame().draws.front();
    std::array<renderer::SkinMatrix, core::kMaxSkinJoints + 1> oversized{};
    invalid.palette = oversized;
    SOMNIUM_TEST_TRY(begun, device.beginFrame());
    if ((*renderer)->record(pass, rendering.frame().uniforms, std::span(&invalid, 1)))
        return tl::unexpected(Error{ErrorCode::InvalidState, "86-joint renderer palette accepted"});
    SOMNIUM_TEST_TRY(submitted, device.submitFrame());
    std::ofstream metadata(files.output / "device.json");
    metadata << Json{{"backend", device.info().driver},
                     {"device", device.info().name},
                     {"driver_version", device.info().version},
                     {"debug", SOMNIUM_GPU_DEBUG != 0},
                     {"joint_count", core::kMaxSkinJoints},
                     {"affine_bytes", sizeof(renderer::SkinMatrix) * core::kMaxSkinJoints},
                     {"warmed_frames", 32},
                     {"measured_frames", 128},
                     {"measured_palettes", core::kMaxFramePalettes},
                     {"steady_cpp_allocations", allocationCount},
                     {"output_encoding", "shader sRGB into RGBA8 UNORM"}}
                    .dump(2)
             << '\n';
    if (!metadata)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write skinning metadata"});
    SOMNIUM_TEST_TRY(retiredDepth, device.destroy(*depth));
    SOMNIUM_TEST_TRY(retiredColor, device.destroy(*color));
    return {};
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 6)
        return 2;
    const std::string_view name(argv[1]);
    const auto backend = name == "vulkan"       ? gpu::Backend::Vulkan
                         : name == "direct3d12" ? gpu::Backend::D3D12
                                                : gpu::Backend::Metal;
    if (name != "vulkan" && name != "direct3d12" && name != "metal")
        return 2;
    Logs logs;
    auto platform = platform::Platform::createHeadless();
    if (!platform) {
        std::cerr << "DEVICE_UNAVAILABLE: " << platform.error().message << '\n';
        return 77;
    }
    auto device = gpu::Device::create({backend, SOMNIUM_GPU_DEBUG != 0});
    if (!device) {
        std::cerr << "DEVICE_UNAVAILABLE: " << device.error().message << '\n';
        return 77;
    }
    auto result = execute(**device, {argv[2], argv[3], argv[4], argv[5]});
    device->reset();
    platform->reset();
    if (!result) {
        std::cerr << "SKINNING_FAILED: " << result.error().message << '\n';
        return 1;
    }
    if (logs.errors) {
        std::cerr << "VALIDATION_ERRORS: " << logs.errors << '\n';
        return 1;
    }
    std::cout << "SKINNING_CAPTURE_COMPLETE\n";
    return 0;
}
