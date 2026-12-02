// Loads only the versioned launch contract, not arbitrary fields from a project manifest.
// Absolute development roots stay in ignored build products and are never scene data.
#include "project_description.hpp"
#include <filesystem>
#include <somnium/core/logical_path.hpp>
#include <somnium/platform/file_reader.hpp>
#include <somnium/scene/serialization.hpp>

namespace somnium::host {
namespace {
auto invalid(const std::string& message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, "Project descriptor: " + message});
}
std::filesystem::path native(std::string_view value) {
    return std::filesystem::path(
        std::u8string_view(reinterpret_cast<const char8_t*>(value.data()), value.size()));
}
std::string portable(const std::filesystem::path& path) {
    const auto value = path.generic_u8string();
    return {reinterpret_cast<const char*>(value.data()), value.size()};
}
bool absolute(std::string_view value) {
    return core::validUtf8(value) && value.find('\0') == std::string_view::npos &&
           native(value).is_absolute();
}
} // namespace
Result<ProjectDescription> parseProject(std::span<const std::byte> bytes) {
    if (bytes.size() > std::size_t{1024} * 1024)
        return invalid("larger than 1 MiB");
    auto json = scene::Json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (json.is_discarded())
        return invalid("invalid JSON");
    auto fields =
        scene::requireFields(json, {"schema", "contract", "id", "name", "version", "scene", "input",
                                    "source_root", "module_root", "data_roots"});
    if (!fields)
        return tl::unexpected(fields.error());
    auto schema = scene::readUnsigned(json, "schema");
    auto contract = scene::readUnsigned(json, "contract");
    if (!json["schema"].is_number_unsigned() || !json["contract"].is_number_unsigned() || !schema ||
        *schema != 1 || !contract || *contract != SOMNIUM_PROJECT_CONTRACT_VERSION)
        return invalid("schema or engine contract mismatch; rebuild the project");
    ProjectDescription result;
    for (auto [key, output] : {std::pair{"id", &result.id},
                               {"name", &result.name},
                               {"version", &result.version},
                               {"scene", &result.scene},
                               {"input", &result.input},
                               {"source_root", &result.sourceRoot},
                               {"module_root", &result.moduleRoot}}) {
        auto value = scene::readString(json, key);
        if (!value)
            return tl::unexpected(value.error());
        *output = std::move(*value);
    }
    if (result.id.empty() || result.name.empty() || result.version.empty())
        return invalid("project identity is empty");
    for (const auto* path : {&result.scene, &result.input}) {
        auto logical = core::logicalPath(*path);
        if (!logical || *logical != *path)
            return invalid("scene/input must be canonical logical paths");
    }
    const auto& roots = json["data_roots"];
    if (!roots.is_array() || roots.size() > 8)
        return invalid("data_roots must contain at most eight directories");
    for (const auto& root : roots) {
        if (!root.is_string() || !absolute(root.get_ref<const std::string&>()))
            return invalid("data roots must be absolute UTF-8 paths");
        result.dataRoots.push_back(root.get<std::string>());
    }
#if defined(SOMNIUM_ENABLE_ITERATION)
    if (!absolute(result.sourceRoot) || !absolute(result.moduleRoot))
        return invalid("iteration requires absolute source and module roots");
#else
    if (!result.sourceRoot.empty() || !result.moduleRoot.empty())
        return invalid("static host must not receive editor or module roots");
#endif
#if !defined(SOMNIUM_PROJECT_DEVELOPMENT)
    if (!result.dataRoots.empty())
        return invalid("cooked player must not receive development roots");
#endif
    return result;
}
Result<ProjectDescription> loadProject(std::string_view path) {
    auto reader = platform::FileReader::createDefault();
    std::string filename = "project.json";
    if (!path.empty()) {
        if (!core::validUtf8(path) || path.find('\0') != std::string_view::npos)
            return invalid("descriptor path must be UTF-8");
        std::error_code error;
        const auto location = std::filesystem::absolute(native(path), error);
        if (error)
            return invalid(error.message());
        reader = platform::FileReader::create(portable(location.parent_path()));
        filename = portable(location.filename());
    }
    if (!reader)
        return tl::unexpected(reader.error());
    auto bytes = reader->read(filename);
    if (!bytes)
        return tl::unexpected(bytes.error());
    return parseProject(*bytes);
}
} // namespace somnium::host
