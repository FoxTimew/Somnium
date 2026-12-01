// Checks the real premultiplied pipeline, R8 row stride and linear-to-sRGB resolve.
// Two loaded passes must retain their predecessor; stale or incompatible targets fail.
#include "extensions.hpp"
#include <array>
#include <cmath>

somnium::Result<void> checkComposition(somnium::gpu::Device& device,
                                       const somnium::core::ByteReader& shaders) {
    using namespace somnium;
    using namespace somnium::gpu;
    // NOLINTBEGIN(bugprone-macro-parentheses)
#define SOMNIUM_TEST_TRY(name, expression)                                                         \
    auto name = (expression);                                                                      \
    if (!name)                                                                                     \
    return tl::unexpected(name.error())
    // NOLINTEND(bugprone-macro-parentheses)
    const auto failed = [] {
        return tl::unexpected(Error{ErrorCode::InvalidState, "Linear composition contract failed"});
    };
    SOMNIUM_TEST_TRY(vertex, device.loadShader(shaders, "extensionsVertex.vsMain.vert.json"));
    SOMNIUM_TEST_TRY(fragment, device.loadShader(shaders, "compositionFragment.psMain.frag.json"));
    PipelineDescription description{*vertex, *fragment};
    description.color = ColorFormat::Rgba16Float;
    description.depth = DepthFormat::None;
    description.depthTest = description.depthWrite = false;
    description.culling = CullMode::None;
    description.blend = BlendMode::PremultipliedAlpha;
    SOMNIUM_TEST_TRY(pipeline, device.createPipeline(description));
    // Deliberately malformed external description: the API must reject before recording.
    // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
    description.blend = static_cast<BlendMode>(255);
    if (device.createPipeline(description))
        return failed();
    const std::array clear{0.F, 0.F, 1.F, 1.F};
    SOMNIUM_TEST_TRY(linear, device.createTexture({TextureKind::ColorRgba16Float, 7, 3, clear}));
    SOMNIUM_TEST_TRY(encoded, device.createTexture({TextureKind::ColorRgba8Srgb, 7, 3}));
    SOMNIUM_TEST_TRY(wrong, device.createTexture({TextureKind::ColorRgba8, 7, 3}));
    SOMNIUM_TEST_TRY(small, device.createTexture({TextureKind::ColorRgba8Srgb, 1, 1}));
    SOMNIUM_TEST_TRY(coverage, device.createTexture({TextureKind::SampledR8, 7, 3}));
    std::array<std::byte, 21> pixels{};
    pixels.fill(std::byte{128});
    if (device.upload(*coverage, std::span(pixels).first(20)))
        return failed();
    SOMNIUM_TEST_TRY(upload, device.upload(*coverage, pixels));
    SOMNIUM_TEST_TRY(sampler, device.createSampler({Filter::Nearest, Filter::Nearest,
                                                    AddressMode::Clamp, AddressMode::Clamp}));
    const std::array<Vertex, 6> vertices{{{{-1, -1, 0}, {1, 1, 1, 1}, {0, 1}},
                                          {{1, -1, 0}, {1, 1, 1, 1}, {1, 1}},
                                          {{1, 1, 0}, {1, 1, 1, 1}, {1, 0}},
                                          {{-1, -1, 0}, {1, 1, 1, 1}, {0, 1}},
                                          {{1, 1, 0}, {1, 1, 1, 1}, {1, 0}},
                                          {{-1, 1, 0}, {1, 1, 1, 1}, {0, 0}}}};
    SOMNIUM_TEST_TRY(buffer, device.createVertexBuffer(sizeof(vertices)));
    SOMNIUM_TEST_TRY(uploadVertices, device.upload(*buffer, std::as_bytes(std::span(vertices))));
    const std::array bindings{TextureBinding{*coverage, *sampler}};
    const std::array<float, 4> offset{};
    std::array<float, 4> color{1, 0, 0, 0.5F};
    const std::array<UniformData, 1> vu{std::as_bytes(std::span(offset))},
        fu{std::as_bytes(std::span(color))};
    const Draw draw{.pipeline = *pipeline,
                    .vertices = *buffer,
                    .vertexCount = 6,
                    .textures = bindings,
                    .vertexUniforms = vu,
                    .fragmentUniforms = fu};
    if (device.resolveColor({.linear = *linear, .encoded = *encoded}) || device.readback(*linear))
        return failed();
    SOMNIUM_TEST_TRY(begin, device.beginFrame());
    if (device.resolveColor({.linear = *linear, .encoded = *wrong}) ||
        device.resolveColor({.linear = *linear, .encoded = *small}) ||
        device.resolveColor({.linear = *encoded, .encoded = *encoded}))
        return failed();
    SOMNIUM_TEST_TRY(first, device.recordPass({*linear, {}, clear}, std::span(&draw, 1)));
    color = {0, 1, 0, 0.5F};
    SOMNIUM_TEST_TRY(second, device.recordPass({*linear, {}, clear, 1, true}, std::span(&draw, 1)));
    SOMNIUM_TEST_TRY(resolve, device.resolveColor({.linear = *linear, .encoded = *encoded}));
    SOMNIUM_TEST_TRY(retire, device.destroy(*linear));
    const auto stale = device.resolveColor({.linear = *linear, .encoded = *encoded});
    if (stale || stale.error().code != ErrorCode::InvalidHandle ||
        device.statistics().pendingReleases != 1)
        return failed();
    SOMNIUM_TEST_TRY(submit, device.submitFrame());
    SOMNIUM_TEST_TRY(result, device.readback(*encoded));
    const float alpha = 128.F / 255.F * 0.5F;
    const auto encode = [](float value) {
        return static_cast<int>(std::lround(
            255.F * (value <= 0.0031308F ? 12.92F * value
                                         : 1.055F * std::pow(value, 1.F / 2.4F) - 0.055F)));
    };
    const std::array expected{encode(alpha * (1 - alpha)), encode(alpha),
                              encode((1 - alpha) * (1 - alpha)), 255};
    for (std::size_t i = 0; i < result->size(); ++i)
        if (std::abs(std::to_integer<int>((*result)[i]) - expected[i % 4]) > 1)
            return failed();
    for (auto texture : {*encoded, *wrong, *small, *coverage}) {
        SOMNIUM_TEST_TRY(released, device.destroy(texture));
    }
    SOMNIUM_TEST_TRY(releasedPipeline, device.destroy(*pipeline));
    SOMNIUM_TEST_TRY(releasedBuffer, device.destroy(*buffer));
    SOMNIUM_TEST_TRY(releasedSampler, device.destroy(*sampler));
    SOMNIUM_TEST_TRY(releasedVertex, device.destroy(*vertex));
    SOMNIUM_TEST_TRY(releasedFragment, device.destroy(*fragment));
    return {};
#undef SOMNIUM_TEST_TRY
}
