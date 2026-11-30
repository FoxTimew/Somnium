// Exercises the real chosen character and malformed variants of the analytic skin.
// Tests use CPU memory I/O; no renderer, window, or permissive importer fallback.
#include <cstring>
#include <doctest/doctest.h>
#include <fstream>
#include <iterator>
#include <limits>
#include <nlohmann/json.hpp>
#include <somnium/assets/model.hpp>

namespace {
using namespace somnium;
using namespace somnium::assets;
using Json = nlohmann::json;
core::Bytes readFile(const std::string& path) {
    std::ifstream input(path, std::ios::binary);
    const std::vector<char> data{std::istreambuf_iterator<char>(input),
                                 std::istreambuf_iterator<char>()};
    const auto bytes = std::as_bytes(std::span(data));
    return {bytes.begin(), bytes.end()};
}
struct RigReader final : core::ByteReader {
    Json document;
    core::Bytes binary;
    RigReader() {
        const auto text = readFile(std::string(SOMNIUM_ASSET_FIXTURES) + "/skin.gltf");
        document = Json::parse(reinterpret_cast<const char*>(text.data()),
                               reinterpret_cast<const char*>(text.data()) + text.size());
        binary = readFile(std::string(SOMNIUM_ASSET_FIXTURES) + "/skin.bin");
    }
    Result<core::Bytes> read(std::string_view path) const override {
        if (path == "skin.bin")
            return binary;
        if (path == "character.glb")
            return readFile(std::string(SOMNIUM_CHARACTER));
        if (path != "skin.gltf")
            return tl::unexpected(Error{ErrorCode::NotFound, "Unknown fixture"});
        const auto text = document.dump();
        const auto bytes = std::as_bytes(std::span(text));
        return core::Bytes(bytes.begin(), bytes.end());
    }
    void floats(std::size_t accessor, std::span<const float> values) {
        const auto view = document["accessors"][accessor]["bufferView"].get<std::size_t>();
        const auto offset = document["bufferViews"][view]["byteOffset"].get<std::size_t>();
        std::memcpy(binary.data() + offset, values.data(), values.size_bytes());
    }
    std::size_t append(std::span<const float> values, std::string_view type, std::size_t count) {
        binary.resize((binary.size() + 3) / 4 * 4);
        const auto view = document["bufferViews"].size();
        document["bufferViews"].push_back(
            {{"buffer", 0}, {"byteOffset", binary.size()}, {"byteLength", values.size_bytes()}});
        const auto bytes = std::as_bytes(values);
        binary.insert(binary.end(), bytes.begin(), bytes.end());
        document["buffers"][0]["byteLength"] = binary.size();
        const auto index = document["accessors"].size();
        document["accessors"].push_back(
            {{"bufferView", view}, {"componentType", 5126}, {"count", count}, {"type", type}});
        return index;
    }
};
} // namespace

TEST_CASE("the chosen original character imports seven joints and both real clips") {
    RigReader reader;
    auto model = ModelLoader{}.load(reader, "character.glb");
    REQUIRE(model);
    CHECK(model->warning.empty());
    REQUIRE(model->skins.size() == 1);
    CHECK(model->skins[0].joints.size() == 7);
    REQUIRE(model->clips.size() == 2);
    CHECK(model->clips[0].name == "idle");
    CHECK(model->clips[0].duration == 2);
    CHECK(model->clips[1].name == "walk");
    CHECK(model->clips[1].duration == doctest::Approx(.8));
    REQUIRE(model->instances.size() == 8);
    for (const auto& primitive : model->primitives)
        CHECK(primitive.influences.size() == primitive.vertices.size());
    for (const auto& clip : model->clips)
        for (const auto& channel : clip.channels)
            CHECK(channel.interpolation == Interpolation::Linear);
}

TEST_CASE("85 joints import with stable identities and ignored mesh node transform") {
    RigReader reader;
    auto model = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(model);
    REQUIRE(model->skins.size() == 1);
    CHECK(model->skins[0].joints.size() == 85);
    CHECK(model->skins[0].joints[84] == 84);
    CHECK(model->topology[84].sourceNode == 84);
    CHECK(model->primitives[0].influences[0].joints[3] == 84);
    CHECK(model->primitives[0].influences[0].weights[3] == .25F);
    CHECK(model->instances[0].world == glm::mat4(1));
    CHECK(model->instances[0].skin == 0);
    CHECK(model->clips[0].duration == 1);
    CHECK(model->warning.empty());
}

TEST_CASE("invalid required skeletal data fails explicitly") {
    RigReader reader;
    auto& doc = reader.document;
    SUBCASE("86 joints") {
        doc["nodes"].push_back(Json::object());
        doc["skins"][0]["joints"].push_back(86);
        doc["skins"][0].erase("inverseBindMatrices");
    }
    SUBCASE("duplicate joint") {
        doc["skins"][0]["joints"][84] = 0;
    }
    SUBCASE("disconnected skeleton") {
        doc["nodes"][0]["children"].erase(83);
        doc["scenes"][0]["nodes"].push_back(84);
    }
    SUBCASE("missing sampler input") {
        doc["animations"][0]["samplers"][0].erase("input");
    }
    SUBCASE("missing channel sampler") {
        doc["animations"][0]["channels"][0].erase("sampler");
    }
    SUBCASE("short inverse binds") {
        doc["accessors"][6]["count"] = 84;
    }
    SUBCASE("non affine inverse bind") {
        const std::array<float, 4> values{1, 0, 0, .5F};
        reader.floats(6, values);
    }
    SUBCASE("missing required weights") {
        doc["meshes"][0]["primitives"][0]["attributes"].erase("WEIGHTS_0");
    }
    SUBCASE("secondary influences") {
        doc["meshes"][0]["primitives"][0]["attributes"]["JOINTS_1"] = 3;
    }
    SUBCASE("joint outside skin") {
        doc["skins"][0]["joints"].erase(84);
        doc["skins"][0].erase("inverseBindMatrices");
    }
    SUBCASE("zero sum") {
        const std::array<float, 4> values{};
        reader.floats(4, values);
    }
    SUBCASE("negative weight") {
        const std::array<float, 4> values{-.1F, .3F, .4F, .4F};
        reader.floats(4, values);
    }
    SUBCASE("non finite weight") {
        const std::array<float, 4> values{std::numeric_limits<float>::infinity(), 0, 0, 0};
        reader.floats(4, values);
    }
    SUBCASE("unordered key time") {
        const std::array<float, 2> values{1, 0};
        reader.floats(7, values);
    }
    SUBCASE("cubic skeleton channel") {
        doc["animations"][0]["samplers"][0]["interpolation"] = "CUBICSPLINE";
    }
    auto model = ModelLoader{}.load(reader, "skin.gltf");
    CHECK_FALSE(model);
    if (!model)
        CHECK_FALSE(model.error().message.empty());
}

TEST_CASE("unanimated ancestors are retained and unrelated channels do not extend duration") {
    RigReader reader;
    auto& doc = reader.document;
    doc["nodes"].push_back({{"translation", {1, 2, 3}}, {"children", {84}}});
    doc["nodes"][0]["children"][83] = 86;
    // A valid channel on the unskinned mesh node is ignored, not rejected.
    doc["animations"][0]["channels"][2]["target"]["node"] = 85;
    auto model = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(model);
    CHECK(model->topology.size() == 86);
    const auto joint = model->skins[0].joints[84];
    REQUIRE(model->topology[joint].parent != core::kInvalidHandleIndex);
    CHECK(model->topology[model->topology[joint].parent].sourceNode == 86);
    CHECK(model->clips[0].channels.size() == 3);
    CHECK(model->clips[0].duration == 1);
    CHECK(model->warning == "animation channels outside skeleton topology");
    for (auto& channel : doc["animations"][0]["channels"])
        channel["target"]["node"] = 85;
    model = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(model);
    CHECK(model->clips[0].duration == 0);
    CHECK(model->clips[0].channels.empty());
}

TEST_CASE("absent inverse binds use identity and weights normalize once") {
    RigReader reader;
    reader.document["skins"][0].erase("inverseBindMatrices");
    reader.document["animations"][0]["samplers"][0]["interpolation"] = "STEP";
    const std::array<float, 4> values{1, 1, 1, 1};
    reader.floats(4, values);
    auto model = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(model);
    CHECK(model->skins[0].inverseBind[84] == glm::mat4(1));
    CHECK(model->primitives[0].influences[0].weights ==
          std::array<float, 4>{.25F, .25F, .25F, .25F});
    CHECK(model->clips[0].channels[0].interpolation == Interpolation::Step);
}

TEST_CASE("normalized integer weights and byte joints follow glTF accessor formats") {
    for (const bool wide : {false, true}) {
        RigReader reader;
        auto& accessor = reader.document["accessors"][4];
        accessor["componentType"] = wide ? 5123 : 5121;
        accessor["normalized"] = true;
        auto offset =
            reader.document["bufferViews"][accessor["bufferView"].get<std::size_t>()]["byteOffset"]
                .get<std::size_t>();
        for (std::size_t index = 0; index < 16; ++index) {
            if (wide) {
                const std::uint16_t weight = 16384;
                std::memcpy(reader.binary.data() + offset + index * 2, &weight, sizeof(weight));
            } else {
                reader.binary[offset + index] = std::byte{64};
            }
        }
        reader.document["accessors"][3]["componentType"] = 5121;
        offset = reader.document["bufferViews"][3]["byteOffset"].get<std::size_t>();
        const std::array<std::byte, 4> joints{std::byte{0}, std::byte{1}, std::byte{2},
                                              std::byte{84}};
        for (std::size_t index = 0; index < 4; ++index)
            std::memcpy(reader.binary.data() + offset + index * 4, joints.data(), 4);
        auto model = ModelLoader{}.load(reader, "skin.gltf");
        REQUIRE(model);
        CHECK(model->primitives[0].influences[0].joints[3] == 84);
        CHECK(model->primitives[0].influences[0].weights ==
              std::array<float, 4>{.25F, .25F, .25F, .25F});
    }
}

TEST_CASE("generated face normals preserve each vertex's matching influence") {
    RigReader reader;
    reader.document["meshes"][0]["primitives"][0]["attributes"].erase("NORMAL");
    auto model = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(model);
    CHECK(model->primitives[0].vertices.size() == 6);
    CHECK(model->primitives[0].influences.size() == 6);
    CHECK(model->primitives[0].influences[5].joints[3] == 84);
    CHECK(model->primitives[0].vertices[5].normal == std::array<float, 3>{0, 0, 1});
}

TEST_CASE("valid CUBICSPLINE data fails on topology but is ignored outside it") {
    RigReader reader;
    const std::array<float, 18> values{};
    auto& sampler = reader.document["animations"][0]["samplers"][0];
    sampler["interpolation"] = "CUBICSPLINE";
    sampler["output"] = reader.append(values, "VEC3", 6);
    auto result = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE_FALSE(result);
    CHECK(result.error().message.find("CUBICSPLINE") != std::string::npos);
    reader.document["animations"][0]["channels"][0]["target"]["node"] = 85;
    result = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(result);
    CHECK(result->clips[0].channels.size() == 3);
    CHECK(result->warning == "animation channels outside skeleton topology");
}

TEST_CASE("a longer ignored channel cannot determine the clip duration") {
    RigReader reader;
    const std::array<float, 2> times{0, 42};
    reader.document["animations"][0]["samplers"][0]["input"] = reader.append(times, "SCALAR", 2);
    reader.document["animations"][0]["channels"][0]["target"]["node"] = 85;
    auto result = ModelLoader{}.load(reader, "skin.gltf");
    REQUIRE(result);
    CHECK(result->clips[0].duration == 1);
}

TEST_CASE("clip names resolve exactly and reject missing or ambiguous names") {
    Model model;
    model.clips = {{"walk", .8, {}}, {"idle", 2, {}}, {"", 1, {}}};
    const auto walk = findClip(model, "walk"), idle = findClip(model, "idle");
    REQUIRE(walk);
    REQUIRE(idle);
    CHECK(model.clips[*walk].name == "walk");
    CHECK(model.clips[*idle].name == "idle");
    CHECK_FALSE(findClip(model, ""));
    CHECK_FALSE(findClip(model, "Walk"));
    model.clips.push_back(model.clips[*walk]);
    const auto ambiguous = findClip(model, "walk");
    REQUIRE_FALSE(ambiguous);
    CHECK(ambiguous.error().message == "Ambiguous animation clip: walk");
}

TEST_CASE("morph channels on a joint and non-unit quaternion keys fail") {
    RigReader reader;
    auto& document = reader.document;
    SUBCASE("morph") {
        document["nodes"][84]["mesh"] = 0;
        document["meshes"][0]["primitives"][0]["targets"] = Json::array({{{"POSITION", 0}}});
        document["animations"][0]["channels"][0]["target"] = {{"node", 84}, {"path", "weights"}};
        const std::array<float, 2> values{0, 1};
        document["animations"][0]["samplers"][0]["output"] = reader.append(values, "SCALAR", 2);
    }
    SUBCASE("non-unit key") {
        document["animations"][0]["channels"][0]["target"]["path"] = "rotation";
        const std::array<float, 8> values{0, 0, 0, 1, 0, 0, 0, 2};
        document["animations"][0]["samplers"][0]["output"] = reader.append(values, "VEC4", 2);
    }
    CHECK_FALSE(ModelLoader{}.load(reader, "skin.gltf"));
}
