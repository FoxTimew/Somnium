// Resolves authored clip names once without changing file-local subresource identities.
// Unnamed or ambiguous clips remain importable, but cannot satisfy a named game role.
#include <somnium/assets/model.hpp>

namespace somnium::assets {
Result<std::uint32_t> findClip(const Model& model, std::string_view name) {
    if (name.empty())
        return tl::unexpected(Error{ErrorCode::InvalidArgument, "Animation clip name is empty"});
    std::uint32_t found = core::kInvalidHandleIndex;
    for (std::size_t index = 0; index < model.clips.size(); ++index) {
        if (model.clips[index].name != name)
            continue;
        if (found != core::kInvalidHandleIndex)
            return tl::unexpected(Error{ErrorCode::InvalidArgument,
                                        "Ambiguous animation clip: " + std::string(name)});
        if (index >= core::kInvalidHandleIndex)
            return tl::unexpected(
                Error{ErrorCode::CapacityExceeded, "Animation clip index overflow"});
        found = static_cast<std::uint32_t>(index);
    }
    if (found == core::kInvalidHandleIndex)
        return tl::unexpected(
            Error{ErrorCode::NotFound, "Missing animation clip: " + std::string(name)});
    return found;
}
} // namespace somnium::assets
