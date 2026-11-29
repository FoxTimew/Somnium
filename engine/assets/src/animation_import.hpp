// Imports only immutable skeletal data from the pinned cgltf structures.
// Called after buffer/layout validation; optional warnings join the model's single log.
#pragma once
#include <cgltf.h>
#include <set>
#include <somnium/assets/model.hpp>

namespace somnium::assets {
[[nodiscard]] Result<void> importAnimation(const cgltf_data& data, Model& model,
                                           std::set<std::string>& ignored,
                                           std::uint64_t& decodedBytes);
} // namespace somnium::assets
