// Validates skins and retained animation channels before publishing immutable CPU data.
// Topology includes non-joint ancestors so their animated transforms are not lost.
#include "animation_import.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/type_ptr.hpp>

namespace somnium::assets {
namespace {
Error invalid(std::string message) {
    return {ErrorCode::InvalidArgument, "glTF animation: " + std::move(message)};
}
bool finite(const glm::mat4& matrix) {
    return std::all_of(glm::value_ptr(matrix), glm::value_ptr(matrix) + 16,
                       [](float value) { return std::isfinite(value); });
}
bool unit(const glm::vec4& value) {
    const auto squared = glm::dot(glm::dvec4(value), glm::dvec4(value));
    return std::abs(squared - 1.0) <= core::kQuaternionUnitTolerance;
}
struct Import {
    const cgltf_data& data;
    Model& model;
    std::vector<std::uint32_t> mapping;
    std::uint64_t bytes = 0;

    bool budget(std::uint64_t count) {
        if (count > core::kMaxResourceBytes || bytes > core::kMaxResourceBytes - count)
            return false;
        bytes += count;
        return true;
    }
    Result<std::uint32_t> node(const cgltf_node& source) {
        const auto index = cgltf_node_index(&data, &source);
        if (mapping[index] != core::kInvalidHandleIndex)
            return mapping[index];
        SkeletonNode target;
        target.sourceNode = static_cast<std::uint32_t>(index);
        if (source.parent) {
            auto parent = node(*source.parent);
            if (!parent)
                return tl::unexpected(parent.error());
            target.parent = *parent;
        }
        if (!budget(sizeof(SkeletonNode)))
            return tl::unexpected(invalid("topology exceeds byte budget"));
        if (source.has_matrix) {
            target.fixedMatrix = glm::make_mat4(source.matrix);
            if (!finite(target.fixedMatrix) || target.fixedMatrix[0][3] != 0 ||
                target.fixedMatrix[1][3] != 0 || target.fixedMatrix[2][3] != 0 ||
                target.fixedMatrix[3][3] != 1)
                return tl::unexpected(invalid("non-affine skeleton node matrix"));
        } else {
            target.bind.translation = glm::make_vec3(source.translation);
            target.bind.rotation = glm::make_quat(source.rotation);
            target.bind.scale = glm::make_vec3(source.scale);
            for (auto value : std::span(source.translation, 3))
                if (!std::isfinite(value))
                    return tl::unexpected(invalid("non-finite bind translation"));
            for (auto value : std::span(source.scale, 3))
                if (!std::isfinite(value))
                    return tl::unexpected(invalid("non-finite bind scale"));
            const auto rotation = glm::make_vec4(source.rotation);
            if (!unit(rotation))
                return tl::unexpected(invalid("non-unit bind rotation"));
        }
        mapping[index] = static_cast<std::uint32_t>(model.topology.size());
        model.topology.push_back(target);
        return mapping[index];
    }
    Result<Skin> skin(const cgltf_skin& source) {
        if (!source.joints_count || source.joints_count > core::kMaxSkinJoints)
            return tl::unexpected(invalid("skin requires 1..85 joints"));
        if (!budget(source.joints_count * (sizeof(std::uint32_t) + sizeof(glm::mat4))))
            return tl::unexpected(invalid("skin exceeds byte budget"));
        const auto* inverse = source.inverse_bind_matrices;
        if (inverse && (inverse->count != source.joints_count || inverse->type != cgltf_type_mat4 ||
                        inverse->component_type != cgltf_component_type_r_32f))
            return tl::unexpected(invalid("inverse bind count/type mismatch"));
        Skin result;
        const cgltf_node* commonRoot = nullptr;
        for (std::size_t i = 0; i < source.joints_count; ++i) {
            if (!source.joints[i])
                return tl::unexpected(invalid("missing joint"));
            const auto* root = source.joints[i];
            bool containsSkeleton = !source.skeleton;
            for (auto* ancestor = root; ancestor; ancestor = ancestor->parent) {
                containsSkeleton |= ancestor == source.skeleton;
                root = ancestor;
            }
            if (!containsSkeleton || (commonRoot && root != commonRoot))
                return tl::unexpected(invalid("joints require a common root containing skeleton"));
            commonRoot = root;
            auto joint = node(*source.joints[i]);
            if (!joint)
                return tl::unexpected(joint.error());
            if (std::find(result.joints.begin(), result.joints.end(), *joint) !=
                result.joints.end())
                return tl::unexpected(invalid("duplicate joint"));
            glm::mat4 matrix{1};
            if (inverse && !cgltf_accessor_read_float(inverse, i, glm::value_ptr(matrix), 16))
                return tl::unexpected(invalid("cannot read inverse bind"));
            if (!finite(matrix) || matrix[0][3] != 0 || matrix[1][3] != 0 || matrix[2][3] != 0 ||
                matrix[3][3] != 1 || glm::determinant(matrix) == 0)
                return tl::unexpected(invalid("invalid affine inverse bind"));
            result.joints.push_back(*joint);
            result.inverseBind.push_back(matrix);
        }
        return result;
    }
    Result<AnimationChannel> channel(const cgltf_animation_channel& source) {
        const auto& sampler = *source.sampler;
        if (sampler.interpolation != cgltf_interpolation_type_linear &&
            sampler.interpolation != cgltf_interpolation_type_step)
            return tl::unexpected(invalid("CUBICSPLINE is unsupported on skeleton topology"));
        if (source.target_node->has_matrix)
            return tl::unexpected(invalid("animated node must use TRS"));
        AnimationChannel target;
        target.node = mapping[cgltf_node_index(&data, source.target_node)];
        target.interpolation = sampler.interpolation == cgltf_interpolation_type_step
                                   ? Interpolation::Step
                                   : Interpolation::Linear;
        switch (source.target_path) {
        case cgltf_animation_path_type_translation:
            target.path = AnimationPath::Translation;
            break;
        case cgltf_animation_path_type_rotation:
            target.path = AnimationPath::Rotation;
            break;
        case cgltf_animation_path_type_scale:
            target.path = AnimationPath::Scale;
            break;
        default:
            return tl::unexpected(invalid("morph/unknown channel on skeleton topology"));
        }
        const auto* input = sampler.input;
        const auto* output = sampler.output;
        const bool rotation = target.path == AnimationPath::Rotation;
        if (!input || !output || input->type != cgltf_type_scalar ||
            input->component_type != cgltf_component_type_r_32f ||
            output->component_type != cgltf_component_type_r_32f ||
            output->type != (rotation ? cgltf_type_vec4 : cgltf_type_vec3) ||
            input->count != output->count || !input->count ||
            !budget(input->count * (sizeof(float) + sizeof(glm::vec4))))
            return tl::unexpected(invalid("invalid key count/type/budget"));
        target.times.resize(input->count);
        target.values.resize(input->count);
        for (std::size_t i = 0; i < input->count; ++i) {
            auto& time = target.times[i];
            auto& value = target.values[i];
            if (!cgltf_accessor_read_float(input, i, &time, 1) ||
                !cgltf_accessor_read_float(output, i, glm::value_ptr(value), rotation ? 4 : 3) ||
                !std::isfinite(time) || time < 0 || (i && time <= target.times[i - 1]))
                return tl::unexpected(invalid("invalid or unordered key times"));
            for (std::size_t component = 0; component < (rotation ? 4U : 3U); ++component)
                if (!std::isfinite(glm::value_ptr(value)[component]))
                    return tl::unexpected(invalid("non-finite key value"));
            if (rotation && !unit(value))
                return tl::unexpected(invalid("non-unit rotation key"));
        }
        return target;
    }
};
} // namespace
Result<void> importAnimation(const cgltf_data& data, Model& model, std::set<std::string>& ignored,
                             std::uint64_t& decodedBytes) {
    Import importer{data, model,
                    std::vector<std::uint32_t>(data.nodes_count, core::kInvalidHandleIndex),
                    decodedBytes};
    for (std::size_t i = 0; i < data.skins_count; ++i) {
        auto skin = importer.skin(data.skins[i]);
        if (!skin)
            return tl::unexpected(
                invalid("skin " + std::to_string(i) + ": " + skin.error().message));
        model.skins.push_back(std::move(*skin));
    }
    for (std::size_t i = 0; i < data.animations_count; ++i) {
        const auto& source = data.animations[i];
        AnimationClip target;
        target.name = source.name ? source.name : "";
        for (const auto& channel : std::span(source.channels, source.channels_count)) {
            if (!channel.target_node ||
                importer.mapping[cgltf_node_index(&data, channel.target_node)] ==
                    core::kInvalidHandleIndex) {
                ignored.insert("animation channels outside skeleton topology");
                continue;
            }
            if (!channel.sampler)
                return tl::unexpected(invalid("missing channel sampler"));
            auto imported = importer.channel(channel);
            if (!imported)
                return tl::unexpected(
                    invalid("clip " + std::to_string(i) + ": " + imported.error().message));
            for (const auto& existing : target.channels)
                if (existing.node == imported->node && existing.path == imported->path)
                    return tl::unexpected(invalid("duplicate channel target"));
            target.duration =
                std::max(target.duration, static_cast<double>(imported->times.back()));
            target.channels.push_back(std::move(*imported));
        }
        model.clips.push_back(std::move(target));
    }
    decodedBytes = importer.bytes;
    return {};
}
} // namespace somnium::assets
