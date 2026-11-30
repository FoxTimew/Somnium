// Renders an unmodified third-party skin through the real scene extraction path.
// This compatibility capture deliberately has no analytic image reference.
#include "scene_rendering.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <nlohmann/json.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/platform.hpp>

namespace {
using namespace somnium;
using Json = nlohmann::json;
// NOLINTBEGIN(bugprone-macro-parentheses)
#define SOMNIUM_TEST_TRY(name, expression)                                                         \
    auto name = (expression);                                                                      \
    if (!name)                                                                                     \
    return tl::unexpected(name.error())
// NOLINTEND(bugprone-macro-parentheses)
struct Files {
    std::filesystem::path config, output, shaders, fixtures;
};
Result<void> execute(gpu::Device& device, const Files& files) {
    std::ifstream input(files.config);
    const auto config = Json::parse(input, nullptr, false);
    if (!config.is_object())
        return tl::unexpected(Error{ErrorCode::Io, "Invalid third-party render configuration"});
    SOMNIUM_TEST_TRY(reader, platform::FileReader::create(files.fixtures.string()));
    SOMNIUM_TEST_TRY(shaders, platform::FileReader::create(files.shaders.parent_path().string()));
    assets::ModelLoader loader;
    assets::AssetManager<assets::Model> manager(*reader, loader);
    scene::AssetContext context{manager};
    scene::World world(&context);
    SOMNIUM_TEST_TRY(handle, world.requestModel(config.at("fixture").get<std::string>()));
    SOMNIUM_TEST_TRY(borrow, manager.get(*handle));
    const auto* model = &borrow->get();
    const auto clip =
        std::find_if(model->clips.begin(), model->clips.end(), [&](const auto& value) {
            return value.name == config.at("clip").get<std::string>();
        });
    if (clip == model->clips.end())
        return tl::unexpected(Error{ErrorCode::NotFound, "Third-party clip unavailable"});
    SOMNIUM_TEST_TRY(entity, world.create("third-party"));
    world.registry().emplace<MeshRenderer>(*entity, *handle);
    auto& player = world.registry().emplace<AnimationPlayer>(*entity);
    player.clip = static_cast<std::uint32_t>(clip - model->clips.begin());
    player.time = player.previousTime = clip->duration * config.at("time_fraction").get<double>();
    player.loop = false;
    SOMNIUM_TEST_TRY(camera, world.create("camera"));
    world.registry().emplace<Camera>(*camera, config.at("vertical_fov").get<float>(),
                                     config.at("near").get<float>(), config.at("far").get<float>());
    world.activeCamera = *camera;
    const auto eye = config.at("eye").get<std::array<float, 3>>();
    const auto target = config.at("target").get<std::array<float, 3>>();
    const glm::vec3 position{eye[0], eye[1], eye[2]};
    const glm::vec3 center{target[0], target[1], target[2]};
    SOMNIUM_TEST_TRY(
        cameraPose,
        world.teleport(*camera, {.position = position,
                                 .rotation = glm::quatLookAtRH(glm::normalize(center - position),
                                                               glm::vec3(0, 1, 0))}));
    world.settings.ambient = config.at("ambient").get<float>();
    SOMNIUM_TEST_TRY(light, world.create("light"));
    world.registry().emplace<DirectionalLight>(*light, glm::normalize(glm::vec3(1, 2, 3)));
    SOMNIUM_TEST_TRY(renderer, renderer::Renderer::create(device, *shaders));
    runtime::SceneRendering rendering(**renderer, manager);
    SOMNIUM_TEST_TRY(prepared, rendering.prepare(world));
    const gpu::FrameSize size{config.at("width").get<std::uint32_t>(),
                              config.at("height").get<std::uint32_t>()};
    SOMNIUM_TEST_TRY(color,
                     device.createTexture({gpu::TextureKind::ColorRgba8, size.width, size.height}));
    SOMNIUM_TEST_TRY(depth,
                     device.createTexture({gpu::TextureKind::Depth32, size.width, size.height}));
    SOMNIUM_TEST_TRY(extracted, rendering.extract(world, 1, size));
    SOMNIUM_TEST_TRY(begun, device.beginFrame());
    SOMNIUM_TEST_TRY(recorded, (*renderer)->record(
                                   {*color, *depth, config.at("clear").get<std::array<float, 4>>()},
                                   rendering.frame().uniforms, rendering.frame().draws));
    SOMNIUM_TEST_TRY(submitted, device.submitFrame());
    SOMNIUM_TEST_TRY(pixels, device.readback(*color));
    std::ofstream image(files.output / "actual.rgba", std::ios::binary);
    image.write(reinterpret_cast<const char*>(pixels->data()),
                static_cast<std::streamsize>(pixels->size()));
    if (!image)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write third-party capture"});
    Json clips = Json::array();
    for (const auto& value : model->clips)
        clips.push_back({{"name", value.name},
                         {"duration", value.duration},
                         {"channels", value.channels.size()}});
    std::ofstream metadata(files.output / "device.json");
    metadata << Json{{"backend", device.info().driver},
                     {"device", device.info().name},
                     {"driver_version", device.info().version},
                     {"debug", SOMNIUM_GPU_DEBUG != 0},
                     {"joints", model->skins.front().joints.size()},
                     {"topology_nodes", model->topology.size()},
                     {"clips", clips},
                     {"sampled_clip", clip->name},
                     {"sampled_time", player.time},
                     {"draws", rendering.frame().draws.size()},
                     {"palettes", rendering.frame().paletteCount}}
                    .dump(2)
             << '\n';
    if (!metadata)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write third-party metadata"});
    SOMNIUM_TEST_TRY(releasedDepth, device.destroy(*depth));
    SOMNIUM_TEST_TRY(releasedColor, device.destroy(*color));
    return {};
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 6)
        return 2;
    const std::string_view name(argv[1]);
    if (name != "vulkan" && name != "direct3d12")
        return 2;
    auto platform = platform::Platform::createHeadless();
    if (!platform) {
        std::cerr << platform.error().message << '\n';
        return 77;
    }
    auto device = gpu::Device::create(
        {name == "vulkan" ? gpu::Backend::Vulkan : gpu::Backend::D3D12, SOMNIUM_GPU_DEBUG != 0});
    if (!device) {
        std::cerr << device.error().message << '\n';
        return 77;
    }
    const auto result = execute(**device, {argv[2], argv[3], argv[4], argv[5]});
    device->reset();
    platform->reset();
    if (!result) {
        std::cerr << "THIRD_PARTY_FAILED: " << result.error().message << '\n';
        return 1;
    }
    std::cout << "THIRD_PARTY_CAPTURE_COMPLETE\n";
    return 0;
}
