// Uses one immutable unit quad and bounded per-draw uniforms instead of per-frame uploads.
// Every binding is validated before recording; all colors remain linear until resolveColor.
#include <algorithm>
#include <cmath>
#include <somnium/core/profile.hpp>
#include <somnium/renderer/ui_renderer.hpp>
#if defined(SOMNIUM_ENABLE_ITERATION)
#include "shader_reload.hpp"
#endif

namespace somnium::renderer {
namespace {
struct alignas(16) QuadUniform {
    std::array<float, 4> destination, source, dimensions;
};
struct alignas(16) PaintUniform {
    core::UiColor tint;
    std::array<float, 4> mode;
};
static_assert(sizeof(QuadUniform) == 48 && offsetof(QuadUniform, source) == 16 &&
              offsetof(QuadUniform, dimensions) == 32 && sizeof(PaintUniform) == 32 &&
              offsetof(PaintUniform, mode) == 16);
struct Scratch {
    QuadUniform quad;
    PaintUniform paint;
    std::array<gpu::TextureBinding, 1> textures;
    std::array<gpu::UniformData, 1> vertex, fragment;
};
template <typename T> gpu::UniformData bytes(const T& value) {
    return std::as_bytes(std::span(&value, 1));
}
std::array<float, 4> coordinates(core::PixelRect value) {
    return {static_cast<float>(value.x), static_cast<float>(value.y),
            static_cast<float>(value.width), static_cast<float>(value.height)};
}
Result<gpu::Pipeline> createPipeline(gpu::Device& device, const core::ByteReader& reader,
                                     const std::array<std::string_view, 2>& stages) {
    auto vertex = device.loadShader(reader, stages[0]);
    if (!vertex)
        return tl::unexpected(vertex.error());
    auto fragment = device.loadShader(reader, stages[1]);
    if (!fragment) {
        (void)device.destroy(*vertex);
        return tl::unexpected(fragment.error());
    }
    constexpr std::array attributes{gpu::VertexAttribute{0, gpu::VertexFormat::Float2, 0}};
    gpu::PipelineDescription description{*vertex, *fragment};
    description.color = gpu::ColorFormat::Rgba16Float;
    description.depth = gpu::DepthFormat::None;
    description.vertexStride = sizeof(float) * 2;
    description.attributes = attributes;
    description.culling = gpu::CullMode::None;
    description.depthTest = description.depthWrite = false;
    description.blend = gpu::BlendMode::PremultipliedAlpha;
    auto result = device.createPipeline(description);
    (void)device.destroy(*fragment);
    (void)device.destroy(*vertex);
    return result;
}
#if defined(SOMNIUM_ENABLE_ITERATION)
constexpr std::array kRoles{detail::ShaderRole{"vertex", true},
                            detail::ShaderRole{"fragment", false}};
#endif
} // namespace
struct UiRenderer::Impl {
    gpu::Device& device;
    gpu::Buffer vertices{};
    gpu::Sampler sampler{};
    gpu::Pipeline pipeline{};
    std::vector<Scratch> scratch;
    std::vector<gpu::Draw> draws;
#if defined(SOMNIUM_ENABLE_ITERATION)
    std::string generation, layout;
#endif
    explicit Impl(gpu::Device& owner)
        : device(owner), scratch(core::kMaxUiQuads), draws(core::kMaxUiQuads) {}
    ~Impl() {
        if (pipeline)
            (void)device.destroy(pipeline);
        if (sampler)
            (void)device.destroy(sampler);
        if (vertices)
            (void)device.destroy(vertices);
    }
};
UiRenderer::UiRenderer(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
UiRenderer::~UiRenderer() = default;
Result<std::unique_ptr<UiRenderer>> UiRenderer::create(gpu::Device& device,
                                                       const core::ByteReader& reader) {
    auto impl = std::make_unique<Impl>(device);
#if defined(SOMNIUM_ENABLE_ITERATION)
    auto document = reader.read("shaders/ui.program.json");
    if (!document)
        return tl::unexpected(document.error());
    auto program =
        detail::readProgram(reader, "shaders/ui.program.json", *document, {"ui", kRoles});
    if (!program)
        return tl::unexpected(program.error());
    auto pipeline = createPipeline(device, *program, {program->stages[0], program->stages[1]});
    impl->generation = program->generation;
    impl->layout = program->layout;
#else
    auto pipeline = createPipeline(
        device, reader,
        {"shaders/uiVertex.vsMain.vert.json", "shaders/uiFragment.psMain.frag.json"});
#endif
    if (!pipeline)
        return tl::unexpected(pipeline.error());
    impl->pipeline = *pipeline;
    constexpr std::array<std::array<float, 2>, 6> corners{
        {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}};
    auto buffer = device.createVertexBuffer(sizeof(corners));
    if (!buffer)
        return tl::unexpected(buffer.error());
    impl->vertices = *buffer;
    auto uploaded = device.upload(*buffer, std::as_bytes(std::span(corners)));
    if (!uploaded)
        return tl::unexpected(uploaded.error());
    auto sampler = device.createSampler({gpu::Filter::Nearest, gpu::Filter::Nearest,
                                         gpu::AddressMode::Clamp, gpu::AddressMode::Clamp});
    if (!sampler)
        return tl::unexpected(sampler.error());
    impl->sampler = *sampler;
    auto result = std::unique_ptr<UiRenderer>(new UiRenderer(std::move(impl)));
    auto supported = result->verifyBlend();
    if (!supported)
        return tl::unexpected(Error{ErrorCode::Gpu, "RGBA16F color blending is required: " +
                                                        supported.error().message});
    return result;
}
Result<void> UiRenderer::record(const gpu::RenderPass& pass, const core::QuadList& list,
                                std::span<const UiImageBinding> bindings) {
    SOMNIUM_PROFILE_SCOPE("renderer.ui");
    if (!core::validScreenExtent(list.extent) || pass.depth)
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "UI requires a drawable extent and no depth"});
    if (list.quads.size() > core::kMaxUiQuads || bindings.size() > core::kMaxUiImages)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "UI draw or image capacity exceeded"});
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        const auto& binding = bindings[i];
        if (!binding.image || !binding.texture || !core::validScreenExtent(binding.extent) ||
            binding.kind > UiImageKind::Color)
            return tl::unexpected(Error{ErrorCode::InvalidArgument, "Invalid UI image binding"});
        for (std::size_t j = 0; j < i; ++j)
            if (binding.image == bindings[j].image)
                return tl::unexpected(
                    Error{ErrorCode::InvalidArgument, "Duplicate UI image binding"});
    }
    std::size_t count = 0;
    for (const auto& quad : list.quads) {
        const auto binding = std::ranges::find(bindings, quad.image, &UiImageBinding::image);
        if (binding == bindings.end())
            return tl::unexpected(
                Error{ErrorCode::InvalidHandle, "Missing or stale UI image identity"});
        if (!core::validPixelRect(quad.destination) || !core::validPixelRect(quad.source) ||
            !core::validUiColor(quad.color) || quad.source.x < 0 || quad.source.y < 0 ||
            quad.source.width <= 0 || quad.source.height <= 0 ||
            static_cast<std::int64_t>(quad.source.x) + quad.source.width > binding->extent.width ||
            static_cast<std::int64_t>(quad.source.y) + quad.source.height > binding->extent.height)
            return tl::unexpected(
                Error{ErrorCode::InvalidArgument, "UI source rectangle or paint is invalid"});
        if (quad.destination.width == 0 || quad.destination.height == 0)
            continue;
        auto& item = m_impl->scratch[count];
        item.quad = {coordinates(quad.destination),
                     coordinates(quad.source),
                     {static_cast<float>(list.extent.width), static_cast<float>(list.extent.height),
                      static_cast<float>(binding->extent.width),
                      static_cast<float>(binding->extent.height)}};
        item.paint = {quad.color, {binding->kind == UiImageKind::Coverage ? 1.F : 0.F, 0, 0, 0}};
        item.textures = {gpu::TextureBinding{binding->texture, m_impl->sampler}};
        item.vertex = {bytes(item.quad)};
        item.fragment = {bytes(item.paint)};
        m_impl->draws[count++] = {.pipeline = m_impl->pipeline,
                                  .vertices = m_impl->vertices,
                                  .vertexCount = 6,
                                  .textures = item.textures,
                                  .vertexUniforms = item.vertex,
                                  .fragmentUniforms = item.fragment};
    }
    return m_impl->device.recordPass(pass, std::span(m_impl->draws).first(count));
}
Result<void> UiRenderer::verifyBlend() {
    auto& device = m_impl->device;
    struct Probe {
        gpu::Device& device;
        std::array<gpu::Texture, 3> textures{};
        bool recording = false;
        ~Probe() {
            if (recording)
                (void)device.finishFrame();
            for (auto texture : textures)
                if (texture)
                    (void)device.destroy(texture);
        }
    } probe{device};
    constexpr std::array descriptions{
        gpu::TextureDescription{gpu::TextureKind::ColorRgba16Float, 1, 1, {0, 0, 1, 1}},
        gpu::TextureDescription{gpu::TextureKind::ColorRgba8Srgb, 1, 1},
        gpu::TextureDescription{gpu::TextureKind::SampledR8, 1, 1}};
    for (std::size_t i = 0; i < descriptions.size(); ++i) {
        auto texture = device.createTexture(descriptions[i]);
        if (!texture)
            return tl::unexpected(texture.error());
        probe.textures[i] = *texture;
    }
    constexpr std::array white{std::byte{255}};
    auto status = device.upload(probe.textures[2], white);
    if (!status)
        return status;
    core::QuadList list;
    list.extent = {1, 1};
    list.quads.push_back({{0, 0, 1, 1}, {0, 0, 1, 1}, {0, 1}, {1, 0, 0, .5F}});
    const std::array bindings{
        UiImageBinding{{0, 1}, probe.textures[2], {1, 1}, UiImageKind::Coverage}};
    status = device.beginFrame();
    if (!status)
        return status;
    probe.recording = true;
    status = record({probe.textures[0], {}, {0, 0, 1, 1}}, list, bindings);
    if (status)
        status = device.resolveColor({.linear = probe.textures[0], .encoded = probe.textures[1]});
    if (status)
        status = device.submitFrame();
    if (!status)
        return status;
    probe.recording = false;
    auto pixels = device.readback(probe.textures[1]);
    if (!pixels)
        return tl::unexpected(pixels.error());
    constexpr std::array expected{188, 0, 188, 255};
    if (pixels->size() != expected.size())
        return tl::unexpected(Error{ErrorCode::Gpu, "Invalid blend probe readback"});
    for (std::size_t channel = 0; channel < expected.size(); ++channel)
        if (std::abs(std::to_integer<int>((*pixels)[channel]) - expected[channel]) > 1)
            return tl::unexpected(
                Error{ErrorCode::Gpu, "Premultiplied blend or sRGB resolve probe failed"});
    return {};
}
#if defined(SOMNIUM_ENABLE_ITERATION)
Result<bool> UiRenderer::reloadShaders(const core::ByteReader& reader, std::string_view manifest,
                                       std::span<const std::byte> document) {
    auto candidate = detail::readProgram(reader, manifest, document, {"ui", kRoles});
    if (!candidate)
        return tl::unexpected(candidate.error());
    if (candidate->layout != m_impl->layout)
        return tl::unexpected(
            Error{ErrorCode::RestartRequired, "UI shader layout changed: redémarrage requis"});
    if (candidate->generation == m_impl->generation)
        return false;
    auto replacement =
        createPipeline(m_impl->device, *candidate, {candidate->stages[0], candidate->stages[1]});
    if (!replacement)
        return tl::unexpected(replacement.error());
    auto released = m_impl->device.destroy(m_impl->pipeline);
    if (!released) {
        (void)m_impl->device.destroy(*replacement);
        return tl::unexpected(released.error());
    }
    m_impl->pipeline = *replacement;
    m_impl->generation = candidate->generation;
    return true;
}
std::string_view UiRenderer::shaderGeneration() const {
    return m_impl->generation;
}
#endif
} // namespace somnium::renderer
