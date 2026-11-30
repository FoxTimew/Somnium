// Proves game-defined codecs can retain real fonts/images across transactional snapshots.
// Failure after acquisition must release only the candidate, never the active World's assets.
#include <doctest/doctest.h>
#include <fstream>
#include <iterator>
#include <somnium/scene/serialization.hpp>

namespace {
using namespace somnium;
using namespace somnium::scene;
struct UiResources {
    assets::FontHandle font;
    assets::AssetHandle<assets::Image> image;
};
struct Reader final : core::ByteReader {
    Result<core::Bytes> read(std::string_view path) const override {
        std::string source;
        if (path.starts_with("fonts/noto/"))
            source = std::string(SOMNIUM_FONT_PRODUCTS) + "/" + std::string(path.substr(11));
        else if (path == "image.png")
            source = std::string(SOMNIUM_ASSET_FIXTURES) + "/texture.png";
        else
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing scene font/image fixture"});
        std::ifstream input(source, std::ios::binary);
        const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
        const auto bytes = std::as_bytes(std::span(data));
        return core::Bytes{bytes.begin(), bytes.end()};
    }
};
struct Fixture {
    Reader reader;
    assets::ModelLoader modelLoader;
    assets::FontLoader fontLoader;
    assets::ImageLoader imageLoader;
    assets::AssetManager<assets::Model> models{reader, modelLoader};
    assets::AssetManager<assets::Font> fonts{reader, fontLoader};
    assets::AssetManager<assets::Image> images{reader, imageLoader};
    AssetContext context{models, nullptr, &fonts, &images};
    CodecRegistry codecs;
    Fixture() {
        REQUIRE(registerBuiltinCodecs(codecs));
        ComponentCodec codec;
        codec.name = "test.UiResources";
        codec.contains = [](const World& world, entt::entity entity) {
            return world.registry().all_of<UiResources>(entity);
        };
        codec.serialize = [](const World& world, entt::entity entity) -> Result<Json> {
            const auto& resources = world.registry().get<UiResources>(entity);
            auto font = world.fontPath(resources.font);
            auto image = world.imagePath(resources.image);
            if (!font)
                return tl::unexpected(font.error());
            if (!image)
                return tl::unexpected(image.error());
            return Json{{"font", *font}, {"image", *image}, {"valid", true}};
        };
        codec.deserialize = [](World& world, entt::entity entity, const Json& data,
                               DeserializeContext& context) -> Result<void> {
            auto fields = requireFields(data, {"font", "image", "valid"});
            auto font = readString(data, "font"), image = readString(data, "image");
            auto valid = readBoolean(data, "valid");
            if (!fields || !font || !image || !valid)
                return tl::unexpected(
                    Error{ErrorCode::InvalidArgument, "Invalid UI resource fields"});
            auto fontHandle = context.requestFont(*font);
            if (!fontHandle)
                return tl::unexpected(fontHandle.error());
            auto imageHandle = context.requestImage(*image);
            if (!imageHandle)
                return tl::unexpected(imageHandle.error());
            if (!*valid)
                return tl::unexpected(
                    Error{ErrorCode::InvalidArgument, "Failure after both acquisitions"});
            world.registry().emplace<UiResources>(entity, *fontHandle, *imageHandle);
            return {};
        };
        REQUIRE(codecs.add(std::move(codec)));
    }
    std::unique_ptr<World> world() {
        auto world = std::make_unique<World>(&context);
        auto entity = world->create("interface");
        auto font = world->requestFont("fonts/noto/font.json");
        auto image = world->requestImage("image.png");
        REQUIRE(entity);
        REQUIRE(font);
        REQUIRE(image);
        world->registry().emplace<UiResources>(*entity, *font, *image);
        return world;
    }
};
UiResources resources(const World& world) {
    return world.registry().get<UiResources>(*world.find("interface"));
}
Json& data(Json& document) {
    for (auto& entity : document["entities"])
        if (entity["id"] == "interface")
            return entity["components"]["test.UiResources"]["data"];
    FAIL("Missing interface record");
    return document;
}
} // namespace
TEST_CASE("Font/image leases survive snapshots and expire after the last World") {
    Fixture fixture;
    auto world = fixture.world();
    const auto held = resources(*world);
    CHECK(world->fontData(held.font)->get().validateText("Été"));
    CHECK(world->imageData(held.image)->get().width > 0);
    const auto saved = snapshot(*world, fixture.codecs);
    REQUIRE(saved);
    CHECK(saved->canonical.find("fonts/noto/font.json") != std::string::npos);
    auto candidate = restore(*saved, fixture.codecs, &fixture.context);
    REQUIRE(candidate);
    CHECK(resources(**candidate).font == held.font);
    CHECK(resources(**candidate).image == held.image);
    CHECK(snapshot(**candidate, fixture.codecs)->canonical == saved->canonical);
    world.reset();
    CHECK(fixture.fonts.get(held.font));
    CHECK(fixture.images.get(held.image));
    candidate->reset();
    CHECK_FALSE(fixture.fonts.get(held.font));
    CHECK_FALSE(fixture.images.get(held.image));
}
TEST_CASE("Failed font/image candidate preserves active requests and releases every staged lease") {
    Fixture fixture;
    auto world = fixture.world();
    const auto held = resources(*world);
    const auto saved = snapshot(*world, fixture.codecs);
    REQUIRE(saved);
    for (int failure = 0; failure < 3; ++failure) {
        auto document = Json::parse(saved->canonical);
        auto& value = data(document);
        if (failure == 0)
            value["font"] = "missing.json";
        else if (failure == 1)
            value["image"] = "missing.png";
        else
            value["valid"] = false;
        auto candidate = deserialize(document.dump(), fixture.codecs, &fixture.context);
        REQUIRE_FALSE(candidate);
        CHECK(candidate.error().message.find("interface") != std::string::npos);
        CHECK(snapshot(*world, fixture.codecs)->canonical == saved->canonical);
        CHECK(fixture.fonts.get(held.font));
        CHECK(fixture.images.get(held.image));
    }
    AssetContext noUi{fixture.models};
    CHECK_FALSE(restore(*saved, fixture.codecs, &noUi));
    world.reset();
    // Any leaked candidate lease would keep these handles alive.
    CHECK_FALSE(fixture.fonts.get(held.font));
    CHECK_FALSE(fixture.images.get(held.image));
    auto missing = fixture.images.identify("missing.png");
    REQUIRE(missing);
    CHECK(*fixture.images.state(*missing) == assets::State::Unloaded);
    REQUIRE(fixture.images.unload(*missing));
}
