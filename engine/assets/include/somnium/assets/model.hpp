// Describes immutable imported CPU data without GPU handles or native graphics types.
// A primitive keeps its file-local identity; node instances carry flattened world matrices.
#pragma once
#include <array>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <somnium/assets/manager.hpp>
#include <somnium/core/export.hpp>
#include <span>
#include <variant>

namespace somnium::assets {
enum class Filter : std::uint8_t { Nearest, Linear };
enum class AddressMode : std::uint8_t { Repeat, Clamp };
struct SamplerDescription {
    Filter min = Filter::Linear;
    Filter mag = Filter::Linear;
    AddressMode u = AddressMode::Repeat;
    AddressMode v = AddressMode::Repeat;
};
struct Image {
    std::uint32_t width = 0, height = 0;
    core::Bytes rgba;
};
struct Vertex {
    std::array<float, 3> position;
    std::array<float, 3> normal;
    std::array<float, 2> uv;
};
static_assert(sizeof(Vertex) == 32 && offsetof(Vertex, normal) == 12 && offsetof(Vertex, uv) == 24);
using Indices = std::variant<std::vector<std::uint16_t>, std::vector<std::uint32_t>>;
struct PrimitiveIdentity {
    std::uint32_t mesh, primitive;
    friend bool operator==(PrimitiveIdentity, PrimitiveIdentity) = default;
};
struct Primitive {
    PrimitiveIdentity identity;
    std::vector<Vertex> vertices;
    Indices indices;
    std::uint32_t material = 0;
    struct Influence {
        std::array<std::uint16_t, 4> joints{};
        std::array<float, 4> weights{};
    };
    std::vector<Influence> influences;
};
struct Material {
    std::array<float, 4> baseColor{1, 1, 1, 1};
    std::uint32_t image = 0;
    SamplerDescription sampler;
};
struct Instance {
    std::uint32_t primitive;
    glm::mat4 world{1};
    std::uint32_t skin = core::kInvalidHandleIndex;
};
struct JointPose {
    glm::vec3 translation{0};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 scale{1};
};
struct SkeletonNode {
    std::uint32_t sourceNode = 0;
    std::uint32_t parent = core::kInvalidHandleIndex;
    JointPose bind;
    glm::mat4 fixedMatrix{1}; // Matrix-authored static ancestors, otherwise identity.
};
struct Skin {
    std::vector<std::uint32_t> joints; // Indices into the model's parent-first topology.
    std::vector<glm::mat4> inverseBind;
};
enum class AnimationPath : std::uint8_t { Translation, Rotation, Scale };
enum class Interpolation : std::uint8_t { Linear, Step };
struct AnimationChannel {
    std::uint32_t node = 0;
    AnimationPath path = AnimationPath::Translation;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    std::vector<glm::vec4> values;
};
struct AnimationClip {
    std::string name;
    double duration = 0;
    std::vector<AnimationChannel> channels;
};
struct Model {
    std::vector<Primitive> primitives;
    std::vector<Material> materials;
    std::vector<Image> images;
    std::vector<Instance> instances;
    std::string warning;
    std::vector<SkeletonNode> topology;
    std::vector<Skin> skins; // File-local skin and clip indices are stable subresource identities.
    std::vector<AnimationClip> clips;
};
// Resolve at configuration time; imported names are exact and need not be unique.
[[nodiscard]] SOMNIUM_ENGINE_API Result<std::uint32_t> findClip(const Model& model,
                                                                std::string_view name);
class SOMNIUM_ENGINE_TYPE ImageLoader final : public Loader<Image> {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Image> load(const core::ByteReader& reader,
                                                        std::string_view path) const override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Image> decode(std::span<const std::byte> bytes) const;
};
class SOMNIUM_ENGINE_TYPE ModelLoader final : public Loader<Model> {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<Model> load(const core::ByteReader& reader,
                                                        std::string_view path) const override;
};
} // namespace somnium::assets
