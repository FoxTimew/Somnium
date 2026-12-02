// Owns the validated launch strings for one project process.
// The offline manifest validator supplies this local descriptor; no game defaults live here.
#pragma once
#include <somnium/core/byte_reader.hpp>
#include <somnium/core/result.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace somnium::host {
struct ProjectDescription {
    std::string id, name, version, scene, input, sourceRoot, moduleRoot;
    std::vector<std::string> dataRoots;
};
[[nodiscard]] Result<ProjectDescription> parseProject(std::span<const std::byte> bytes);
[[nodiscard]] Result<ProjectDescription> loadProject(std::string_view path);
} // namespace somnium::host
