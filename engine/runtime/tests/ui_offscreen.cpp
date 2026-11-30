// Exercises real font leases, neutral quads and the linear renderer without a window.
// The Python oracle defines every expected pixel; captures never become reference images.
#include "allocation_probe.hpp"
#include "ui_rendering.hpp"
#include <SDL3/SDL_log.h>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <glm/ext/matrix_clip_space.hpp>
#include <iostream>
#include <nlohmann/json.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/platform/platform.hpp>
#include <somnium/renderer/renderer.hpp>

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
enum class Kind : std::uint8_t { Panel, Label, Image, Button };
struct Widget {
    Kind kind;
    ui::Anchor anchor;
    core::PixelRect rect;
    core::UiColor color, foreground;
    std::string text;
};
core::PixelRect rect(const Json& value) {
    const auto v = value.get<std::array<std::int32_t, 4>>();
    return {v[0], v[1], v[2], v[3]};
}
Result<std::vector<Widget>> widgets(const Json& spec) {
    std::vector<Widget> result;
    for (const auto& value : spec.at("widgets")) {
        Widget widget;
        const auto kind = value.at("kind").get<std::string>();
        if (kind == "panel")
            widget.kind = Kind::Panel;
        else if (kind == "label")
            widget.kind = Kind::Label;
        else if (kind == "image")
            widget.kind = Kind::Image;
        else if (kind == "button")
            widget.kind = Kind::Button;
        else
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Unknown UI proof widget"});
        const auto anchor = value.at("anchor").get<std::string>();
        if (anchor == "topLeft")
            widget.anchor = ui::Anchor::TopLeft;
        else if (anchor == "topRight")
            widget.anchor = ui::Anchor::TopRight;
        else if (anchor == "bottomLeft")
            widget.anchor = ui::Anchor::BottomLeft;
        else if (anchor == "bottomRight")
            widget.anchor = ui::Anchor::BottomRight;
        else if (anchor == "center")
            widget.anchor = ui::Anchor::Center;
        else
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Unknown UI proof anchor"});
        widget.rect = rect(value.at("rect"));
        widget.color = value.at("color").get<core::UiColor>();
        widget.foreground =
            value.value("foreground", Json::array({1, 1, 1, 1})).get<core::UiColor>();
        widget.text = value.value("text", std::string{});
        result.push_back(std::move(widget));
    }
    return result;
}
Result<void> emit(std::span<const Widget> declarations, core::QuadList& list,
                  const ui::Resources& resources, assets::FontHandle font,
                  assets::AssetHandle<assets::Image> image) {
    list.quads.clear();
    ui::Context context(list, resources);
    for (const auto& widget : declarations) {
        SOMNIUM_TEST_TRY(bounds, context.layout().place(widget.anchor, widget.rect));
        Result<void> emitted;
        switch (widget.kind) {
        case Kind::Panel:
            emitted = context.panel(*bounds, widget.color);
            break;
        case Kind::Label:
            emitted = context.label(*bounds, font, widget.text, widget.color);
            break;
        case Kind::Image:
            emitted = context.image(*bounds, image, widget.color);
            break;
        case Kind::Button:
            emitted = context.button(*bounds, font, widget.text, {widget.color, widget.foreground});
            break;
        }
        if (!emitted)
            return emitted;
    }
    return {};
}
struct Targets {
    gpu::Device& device;
    gpu::Texture linear{}, depth{}, encoded{};
    ~Targets() {
        for (auto texture : {linear, depth, encoded})
            if (texture)
                (void)device.destroy(texture);
    }
};
struct ProofPaths {
    std::filesystem::path specification, output;
    std::string_view products;
};
Result<void> execute(gpu::Device& device, const ProofPaths& paths) {
    const auto& [specification, output, products] = paths;
    std::ifstream input(specification);
    const auto spec = Json::parse(input, nullptr, false);
    if (spec.is_discarded() || spec.value("version", 0) != 1)
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid UI proof specification"});
    const auto reference = specification.parent_path().string();
    const std::array<std::string_view, 2> roots{products, reference};
    SOMNIUM_TEST_TRY(reader, platform::FileReader::createOrdered(roots));
    assets::FontLoader fontLoader;
    assets::ImageLoader imageLoader;
    assets::ModelLoader modelLoader;
    assets::AssetManager<assets::Font> fonts(*reader, fontLoader);
    assets::AssetManager<assets::Image> images(*reader, imageLoader);
    assets::AssetManager<assets::Model> models(*reader, modelLoader);
    scene::AssetContext assets{models, nullptr, &fonts, &images};
    scene::World world(&assets);
    SOMNIUM_TEST_TRY(font, world.requestFont(spec.at("font").get<std::string>()));
    SOMNIUM_TEST_TRY(image, world.requestImage(spec.at("image").at("file").get<std::string>()));
    SOMNIUM_TEST_TRY(resources, runtime::UiRendering::create(device, fonts, images));
    SOMNIUM_TEST_TRY(prepared, (*resources)->prepare(world));
    SOMNIUM_TEST_TRY(uiRenderer, renderer::UiRenderer::create(device, *reader));
    SOMNIUM_TEST_TRY(sceneRenderer,
                     renderer::Renderer::create(device, *reader, gpu::ColorFormat::Rgba16Float));
    SOMNIUM_TEST_TRY(declarations, widgets(spec));
    const std::array white{std::byte{255}, std::byte{255}, std::byte{255}, std::byte{255}};
    SOMNIUM_TEST_TRY(sceneTexture, (*sceneRenderer)->createTexture({1, 1}, white));
    core::QuadList list;
    list.quads.reserve(core::kMaxUiQuads);
    std::size_t allocations = 0;
    for (const auto& dimensions : spec.at("extents")) {
        const auto extent = dimensions.get<std::array<std::uint32_t, 2>>();
        list.extent = {extent[0], extent[1]};
        Targets targets{device};
        SOMNIUM_TEST_TRY(linear,
                         device.createTexture({gpu::TextureKind::ColorRgba16Float, extent[0],
                                               extent[1], spec.at("clear").get<core::UiColor>()}));
        targets.linear = *linear;
        SOMNIUM_TEST_TRY(depth,
                         device.createTexture({gpu::TextureKind::Depth32, extent[0], extent[1]}));
        targets.depth = *depth;
        SOMNIUM_TEST_TRY(encoded, device.createTexture(
                                      {gpu::TextureKind::ColorRgba8Srgb, extent[0], extent[1]}));
        targets.encoded = *encoded;
        renderer::DrawList sceneDraws;
        for (const auto& surface : spec.at("scene_rectangles")) {
            SOMNIUM_TEST_TRY(
                bounds,
                ui::Layout(list.extent).place(ui::Anchor::TopLeft, rect(surface.at("rect"))));
            const auto x0 = static_cast<float>(bounds->x), y0 = static_cast<float>(bounds->y);
            const auto x1 = x0 + static_cast<float>(bounds->width),
                       y1 = y0 + static_cast<float>(bounds->height);
            const std::array<assets::Vertex, 4> vertices{{{{x0, y0, -.5F}, {0, 0, 1}, {0, 0}},
                                                          {{x0, y1, -.5F}, {0, 0, 1}, {0, 1}},
                                                          {{x1, y1, -.5F}, {0, 0, 1}, {1, 1}},
                                                          {{x1, y0, -.5F}, {0, 0, 1}, {1, 0}}}};
            constexpr std::array<std::uint16_t, 6> indices{0, 1, 2, 0, 2, 3};
            SOMNIUM_TEST_TRY(mesh, (*sceneRenderer)
                                       ->createMesh({std::as_bytes(std::span(vertices)),
                                                     std::as_bytes(std::span(indices)),
                                                     gpu::IndexFormat::Uint16}));
            SOMNIUM_TEST_TRY(
                material,
                (*sceneRenderer)
                    ->createMaterial({*sceneTexture, surface.at("factor").get<core::UiColor>()}));
            sceneDraws.push_back({*mesh, *material, glm::mat4(1)});
        }
        (*sceneRenderer)->reserveDraws(sceneDraws.size());
        renderer::FrameData frame;
        frame.projection = glm::orthoRH_ZO(0.F, static_cast<float>(extent[0]),
                                           static_cast<float>(extent[1]), 0.F, 0.F, 1.F);
        frame.ambient = spec.at("ambient").get<float>();
        const auto clear = spec.at("clear").get<core::UiColor>();
        const auto render = [&]() -> Result<void> {
            SOMNIUM_TEST_TRY(cache, (*resources)->prepare(world));
            SOMNIUM_TEST_TRY(emitted, emit(*declarations, list, **resources, *font, *image));
            SOMNIUM_TEST_TRY(begin, device.beginFrame());
            auto recorded =
                (*sceneRenderer)->record({targets.linear, targets.depth, clear}, frame, sceneDraws);
            if (recorded)
                recorded =
                    (*uiRenderer)
                        ->record({targets.linear, {}, {}, 1, true}, list, (*resources)->bindings());
            if (recorded)
                recorded =
                    device.resolveColor({.linear = targets.linear, .encoded = targets.encoded});
            if (!recorded) {
                (void)device.finishFrame();
                return recorded;
            }
            return device.submitFrame();
        };
        for (int warm = 0; warm < 4; ++warm) {
            SOMNIUM_TEST_TRY(rendered, render());
        }
        testing::beginAllocationProbe();
        auto rendered = render();
        allocations += testing::endAllocationProbe();
        if (!rendered)
            return rendered;
        SOMNIUM_TEST_TRY(pixels, device.readback(targets.encoded));
        const auto name = std::to_string(extent[0]) + "x" + std::to_string(extent[1]);
        std::ofstream capture(output / (name + ".rgba"), std::ios::binary);
        capture.write(reinterpret_cast<const char*>(pixels->data()),
                      static_cast<std::streamsize>(pixels->size()));
        capture.close();
        if (!capture)
            return tl::unexpected(Error{ErrorCode::Io, "Cannot write UI capture"});
        for (const auto& draw : sceneDraws) {
            SOMNIUM_TEST_TRY(meshReleased, (*sceneRenderer)->destroy(draw.mesh));
            SOMNIUM_TEST_TRY(materialReleased, (*sceneRenderer)->destroy(draw.material));
        }
    }
    const auto previous = (*resources)->font(*font, 1)->image;
    scene::World empty(&assets);
    SOMNIUM_TEST_TRY(retired, (*resources)->prepare(empty));
    const auto stale = (*uiRenderer)->record({{}, {}, {}}, list, (*resources)->bindings());
    if (stale || stale.error().code != ErrorCode::InvalidHandle)
        return tl::unexpected(Error{ErrorCode::InvalidState, "UI stale identity was not rejected"});
    SOMNIUM_TEST_TRY(restored, (*resources)->prepare(world));
    if ((*resources)->font(*font, 1)->image == previous || allocations != 0)
        return tl::unexpected(Error{ErrorCode::InvalidState,
                                    "UI identity generation or steady allocation contract failed"});
    std::ofstream report(output / "device.json");
    report << Json{{"backend", device.info().driver},   {"device", device.info().name},
                   {"debug", SOMNIUM_GPU_DEBUG != 0},   {"steady_cpp_allocations", allocations},
                   {"generation_retirement", "passed"}, {"blend_probe", "passed"},
                   {"extents", spec.at("extents")}}
                  .dump(2)
           << '\n';
    report.close();
    if (!report)
        return tl::unexpected(Error{ErrorCode::Io, "Cannot write UI device report"});
    return {};
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 5)
        return 2;
    const std::string_view backend(argv[1]);
    if (backend != "vulkan" && backend != "direct3d12" && backend != "metal")
        return 2;
    Logs logs;
    auto platform = platform::Platform::createHeadless();
    if (!platform) {
        std::cerr << platform.error().message << '\n';
        return 77;
    }
    auto device = gpu::Device::create({backend == "vulkan"       ? gpu::Backend::Vulkan
                                       : backend == "direct3d12" ? gpu::Backend::D3D12
                                                                 : gpu::Backend::Metal,
                                       SOMNIUM_GPU_DEBUG != 0});
    if (!device) {
        std::cerr << device.error().message << '\n';
        return 77;
    }
    auto result = execute(**device, {argv[2], argv[3], argv[4]});
    device->reset();
    platform->reset();
    if (!result) {
        std::cerr << result.error().message << '\n';
        return 1;
    }
    if (logs.errors) {
        std::cerr << "UI native validation errors: " << logs.errors << '\n';
        return 1;
    }
    std::cout << "UI_CAPTURE_COMPLETE\n";
    return 0;
}
