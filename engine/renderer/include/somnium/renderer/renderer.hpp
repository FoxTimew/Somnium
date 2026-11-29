// Owns render resources independently of imported asset formats.
// Runtime supplies a draw list; the caller owns frame acquisition and submission.
#pragma once
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <somnium/core/export.hpp>
#include <somnium/gpu/device.hpp>
#include <somnium/renderer/camera.hpp>

namespace somnium::renderer {
using Mesh = Handle<struct MeshTag>;
using Material = Handle<struct MaterialTag>;
using Texture = Handle<struct RenderTextureTag>;
struct MeshData {
    // Static position/normal/UV0: 32 bytes; skinned uses the checked 56-byte layout below.
    std::span<const std::byte> vertices;
    std::span<const std::byte> indices;
    gpu::IndexFormat indexFormat;
    bool skinned = false;
};
struct SkinnedVertex {
    std::array<float, 3> position, normal;
    std::array<float, 2> uv;
    std::array<std::uint16_t, 4> joints;
    std::array<float, 4> weights;
};
static_assert(sizeof(SkinnedVertex) == 56 && offsetof(SkinnedVertex, normal) == 12 &&
              offsetof(SkinnedVertex, uv) == 24 && offsetof(SkinnedVertex, joints) == 32 &&
              offsetof(SkinnedVertex, weights) == 40);
struct alignas(16) SkinMatrix {
    std::array<float, 4> row0, row1, row2;
};
static_assert(sizeof(SkinMatrix) == 48 && alignof(SkinMatrix) == 16 &&
              offsetof(SkinMatrix, row1) == 16 && offsetof(SkinMatrix, row2) == 32);
[[nodiscard]] SOMNIUM_ENGINE_API SkinMatrix packSkinMatrix(const glm::mat4& matrix);
struct MaterialData {
    Texture texture;
    std::array<float, 4> baseColor{1, 1, 1, 1};
    gpu::SamplerDescription sampler{};
};
struct FrameData {
    glm::mat4 view{1}, projection{1};
    glm::vec3 lightDirection{0, 0, 1};
    float ambient = 0;
};
struct Draw {
    Mesh mesh;
    Material material;
    glm::mat4 world{1};
    std::span<const SkinMatrix> palette{};
};
using DrawList = std::vector<Draw>;
[[nodiscard]] SOMNIUM_ENGINE_API Result<FrameData> cameraFrame(const Camera& camera,
                                                               gpu::FrameSize extent);
class Renderer final {
  public:
    // Device and reader access stay on the creating thread; device must outlive this owner.
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::unique_ptr<Renderer>>
    create(gpu::Device& device, const core::ByteReader& reader,
           gpu::ColorFormat color = gpu::ColorFormat::Rgba8);
    SOMNIUM_ENGINE_API ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Mesh> createMesh(const MeshData& data);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Texture> createTexture(gpu::FrameSize size,
                                                                   std::span<const std::byte> rgba);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Material> createMaterial(const MaterialData& data);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> destroy(Mesh handle);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> destroy(Material handle);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> destroy(Texture handle);
    // Allocate scratch capacity while loading, never implicitly during record().
    SOMNIUM_ENGINE_API void reserveDraws(std::size_t count);
#if defined(SOMNIUM_ENABLE_ITERATION)
    // Called at a fixed-step boundary, before recording. False means already active.
    [[nodiscard]] SOMNIUM_ENGINE_API Result<bool>
    reloadShaders(const core::ByteReader& reader, std::string_view manifest,
                  std::span<const std::byte> document);
    [[nodiscard]] SOMNIUM_ENGINE_API std::string_view shaderGeneration() const;
#endif
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void>
    record(const gpu::RenderPass& pass, const FrameData& frame, std::span<const Draw> draws);

  private:
    struct Impl;
    SOMNIUM_ENGINE_API explicit Renderer(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};
} // namespace somnium::renderer
