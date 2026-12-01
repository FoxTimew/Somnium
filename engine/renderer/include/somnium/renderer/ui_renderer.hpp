// Renders neutral screen quads into the linear composition target.
// Runtime owns the image binding table; renderer knows no font, scene or UI widget types.
#pragma once
#include <somnium/core/quad_list.hpp>
#include <somnium/gpu/device.hpp>

namespace somnium::renderer {
enum class UiImageKind : std::uint8_t { Coverage, Color };
struct UiImageBinding {
    core::UiImageId image;
    gpu::Texture texture;
    core::Extent2D extent;
    UiImageKind kind;
};
class UiRenderer final {
  public:
    // Creates the bounded scratch and proves real RGBA16F blending with this pipeline.
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::unique_ptr<UiRenderer>>
    create(gpu::Device& device, const core::ByteReader& reader);
    SOMNIUM_ENGINE_API ~UiRenderer();
    UiRenderer(const UiRenderer&) = delete;
    UiRenderer& operator=(const UiRenderer&) = delete;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> record(const gpu::RenderPass& pass,
                                                         const core::QuadList& list,
                                                         std::span<const UiImageBinding> bindings);
#if defined(SOMNIUM_ENABLE_ITERATION)
    [[nodiscard]] SOMNIUM_ENGINE_API Result<bool>
    reloadShaders(const core::ByteReader& reader, std::string_view manifest,
                  std::span<const std::byte> document);
    [[nodiscard]] SOMNIUM_ENGINE_API std::string_view shaderGeneration() const;
#endif
  private:
    struct Impl;
    SOMNIUM_ENGINE_API explicit UiRenderer(std::unique_ptr<Impl> impl);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> verifyBlend();
    std::unique_ptr<Impl> m_impl;
};
} // namespace somnium::renderer
