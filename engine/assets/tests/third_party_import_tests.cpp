// Checks the supplied third-party rig through the production importer unchanged.
// A failure retains its diagnostic instead of relaxing the accepted import contract.
#include <doctest/doctest.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <somnium/assets/model.hpp>

namespace {
struct ThirdPartyReader final : somnium::core::ByteReader {
    somnium::Result<somnium::core::Bytes> read(std::string_view path) const override {
        std::ifstream stream(std::string(SOMNIUM_ASSET_FIXTURES) + "/" + std::string(path),
                             std::ios::binary);
        if (!stream)
            return tl::unexpected(
                somnium::Error{somnium::ErrorCode::NotFound, "Third-party fixture unavailable"});
        const std::vector<char> data{std::istreambuf_iterator<char>(stream),
                                     std::istreambuf_iterator<char>()};
        const auto bytes = std::as_bytes(std::span(data));
        return somnium::core::Bytes(bytes.begin(), bytes.end());
    }
};
} // namespace

TEST_CASE("third-party UAL1 humanoid imports without relaxing validation") {
    ThirdPartyReader reader;
    const auto model = somnium::assets::ModelLoader{}.load(reader, "third_party/UAL1_Standard.glb");
    REQUIRE_MESSAGE(model, (model ? "" : model.error().message));
    REQUIRE(model->skins.size() == 1);
    CHECK(model->skins.front().joints.size() == 65);
    REQUIRE(model->clips.size() == 43);
    std::cout << "UAL1: " << model->topology.size() << " topology nodes, "
              << model->skins.front().joints.size() << " joints\n";
    for (std::size_t joint = 0; joint < model->skins.front().joints.size(); ++joint) {
        const auto topology = model->skins.front().joints[joint];
        REQUIRE(topology < model->topology.size());
        const auto& node = model->topology[topology];
        std::cout << "joint " << joint << ": topology " << topology << ", glTF node "
                  << node.sourceNode << ", parent " << node.parent << '\n';
    }
    for (const auto& clip : model->clips) {
        CHECK_FALSE(clip.name.empty());
        CHECK_FALSE(clip.channels.empty());
        std::cout << "clip " << clip.name << ": " << clip.duration << " seconds, "
                  << clip.channels.size() << " channels\n";
    }
}
