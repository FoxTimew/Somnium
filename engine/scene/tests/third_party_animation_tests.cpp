// Samples an unmodified third-party humanoid over a complete clip on CPU.
// The test checks finite palettes, not a manufactured analytic motion reference.
#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>
#include <fstream>
#include <glm/gtc/type_ptr.hpp>
#include <iterator>
#include <somnium/scene/animation.hpp>

namespace {
struct Reader final : somnium::core::ByteReader {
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

TEST_CASE("third-party Walk_Loop produces finite palettes over its complete duration") {
    Reader reader;
    const auto model = somnium::assets::ModelLoader{}.load(reader, "third_party/UAL1_Standard.glb");
    REQUIRE_MESSAGE(model, (model ? "" : model.error().message));
    const auto clip = std::find_if(model->clips.begin(), model->clips.end(),
                                   [](const auto& value) { return value.name == "Walk_Loop"; });
    REQUIRE(clip != model->clips.end());
    REQUIRE(clip->duration > 0);
    REQUIRE(model->skins.size() == 1);
    const auto index = static_cast<std::uint32_t>(clip - model->clips.begin());
    std::vector<somnium::assets::JointPose> pose(model->topology.size());
    std::vector<glm::mat4> worlds(pose.size()), palette(model->skins.front().joints.size());
    std::vector<glm::mat4> first;
    bool changed = false;
    for (unsigned sample = 0; sample <= 120; ++sample) {
        const auto time = clip->duration * sample / 120.0;
        REQUIRE(somnium::scene::sampleClip(*model, index, time, false, pose));
        REQUIRE(somnium::scene::buildPalette(*model, 0, pose, worlds, palette));
        for (const auto& matrix : palette)
            for (float value : std::span(glm::value_ptr(matrix), 16))
                CHECK(std::isfinite(value));
        if (sample == 0)
            first = palette;
        else
            changed |= palette != first;
    }
    CHECK(changed);
}
