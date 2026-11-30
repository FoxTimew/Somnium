// Mutates real baked products to prove rejection before any unsafe text/atlas access.
// The same fixture also covers stable asset identity and all four native scales.
#include <doctest/doctest.h>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <somnium/assets/font.hpp>

namespace {
using namespace somnium;
using namespace somnium::assets;
using Json = nlohmann::json;
struct Reader final : core::ByteReader {
    std::map<std::string, core::Bytes, std::less<>> files;
    mutable std::vector<std::string> reads;
    Reader() {
        for (const auto* name :
             {"font.json", "atlas-1.r8", "atlas-2.r8", "atlas-3.r8", "atlas-4.r8"}) {
            std::ifstream input(std::string(SOMNIUM_FONT_PRODUCTS) + "/" + name, std::ios::binary);
            const std::vector<char> data{std::istreambuf_iterator<char>(input), {}};
            REQUIRE_FALSE(data.empty());
            const auto bytes = std::as_bytes(std::span(data));
            files[std::string("fonts/noto/") + name] = {bytes.begin(), bytes.end()};
        }
    }
    Result<core::Bytes> read(std::string_view path) const override {
        reads.emplace_back(path);
        const auto found = files.find(path);
        if (found == files.end())
            return tl::unexpected(Error{ErrorCode::NotFound, "Missing font fixture"});
        return found->second;
    }
    Json manifest() const {
        const auto& bytes = files.at("fonts/noto/font.json");
        return Json::parse(bytes.begin(), bytes.end());
    }
    void manifest(const Json& value) {
        const auto text = value.dump();
        const auto bytes = std::as_bytes(std::span(text));
        files["fonts/noto/font.json"] = {bytes.begin(), bytes.end()};
    }
};
} // namespace
TEST_CASE("Baked font exposes native metrics, French UTF-8 and simple kerning at four scales") {
    Reader reader;
    FontLoader loader;
    auto font = loader.load(reader, "fonts/noto/font.json");
    REQUIRE(font);
    CHECK(font->basePixels == 32);
    REQUIRE(font->validateText("Été à Noël, cœur : œŒ æÆ çÇ AV"));
    CHECK(font->validateText(""));
    for (std::size_t i = 0; i < font->scales.size(); ++i) {
        const auto& scale = font->scales[i];
        CHECK(scale.width == 512 * (i + 1));
        CHECK(scale.height == 256 * (i + 1));
        CHECK(scale.coverage.size() == scale.width * scale.height);
        REQUIRE(scale.glyph('A'));
        CHECK(scale.glyph('A')->height > 16 * static_cast<int>(i + 1));
        CHECK(scale.kerning('A', 'V') < 0);
        CHECK(scale.kerning(0, 0) == 0);
        CHECK_FALSE(scale.glyph(0x20ac));
    }
    // Independent rasterization changes rounding: metrics are not a scaled 1x bitmap.
    CHECK(std::any_of(
        font->scales[0].glyphs.begin(), font->scales[0].glyphs.end(), [&](const auto& glyph) {
            const auto* doubled = font->scales[1].glyph(glyph.codepoint);
            return doubled->height != 2 * glyph.height || doubled->width != 2 * glyph.width;
        }));
    for (const auto& text :
         {std::string("e\xcc\x81"), std::string("\xc0\xaf"), std::string("\xed\xa0\x80"),
          std::string("\xf4\x90\x80\x80"), std::string("\xc3"), std::string("\x80"),
          std::string(1, '\0'), std::string("€")})
        CHECK_FALSE(font->validateText(text));
    std::string_view invalid = "\xc3";
    CHECK_FALSE(nextFontCodepoint(invalid));
    CHECK(invalid.size() == 1);
    reader.reads.clear();
    CHECK_FALSE(loader.load(reader, "fonts/noto/NotoSans-Regular.ttf"));
    CHECK(reader.reads.empty());
}
TEST_CASE(
    "Font loader rejects malformed metadata, missing glyphs and escaped or truncated atlases") {
    Reader reader;
    FontLoader loader;
    const auto original = reader.manifest();
    const auto reject = [&](const Json& bad) {
        reader.manifest(bad);
        auto result = loader.load(reader, "fonts/noto/font.json");
        REQUIRE_FALSE(result);
        CHECK(result.error().message.find("fonts/noto/font.json") != std::string::npos);
    };
    for (const auto& value : {Json(2), Json(1.0), Json(nullptr), Json("1")}) {
        auto bad = original;
        bad["version"] = value;
        reject(bad);
    }
    for (const auto& value :
         {Json(-1), Json(4097), Json(1.5), Json("NaN"), Json(18446744073709551615ULL)}) {
        auto bad = original;
        bad["scales"][0]["width"] = value;
        reject(bad);
    }
    for (const auto* path : {"../outside.r8", "/absolute.r8", "C:/atlas.r8", "a/../atlas-1.r8",
                             "atlas.ttf", "a\\b.r8"}) {
        auto bad = original;
        bad["scales"][0]["atlas"] = path;
        reject(bad);
    }
    auto bad = original;
    bad["codepoints"][1] = bad["codepoints"][0];
    reject(bad);
    bad = original;
    bad["codepoints"] = std::vector<int>(core::kMaxFontGlyphs + 1, 32);
    reject(bad);
    bad = original;
    bad["scales"][1]["glyphs"].erase(0);
    reject(bad);
    bad = original;
    bad["scales"][0]["glyphs"][0]["rect"] = {512, 0, 1, 1};
    reject(bad);
    bad = original;
    bad["scales"][0]["glyphs"][0]["advance"] = 1.25;
    reject(bad);
    bad = original;
    bad["scales"][0]["kerning"] = Json::array({{65, 86, -1}, {65, 86, -2}});
    reject(bad);
    bad = original;
    bad["scales"][0]["kerning"] =
        std::vector<Json>(core::kMaxFontKerningPairs + 1, Json::array({65, 86, -1}));
    reject(bad);
    bad = original;
    bad["scales"][0]["kerning"] = Json::array({{65, 500, -1}});
    reject(bad);
    bad = original;
    bad["scales"].erase(3);
    reject(bad);
    reader.manifest(original);
    reader.files["fonts/noto/atlas-4.r8"].pop_back();
    CHECK_FALSE(loader.load(reader, "fonts/noto/font.json"));
    reader.files["fonts/noto/font.json"] = {std::byte{'{'}};
    CHECK_FALSE(loader.load(reader, "fonts/noto/font.json"));
    reader.files["fonts/noto/font.json"].resize(core::kMaxFontManifestBytes + 1);
    CHECK_FALSE(loader.load(reader, "fonts/noto/font.json"));
}
TEST_CASE(
    "Font requests share logical identity and invalidate stale generations after final release") {
    Reader reader;
    FontLoader loader;
    AssetManager<Font> manager(reader, loader);
    auto first = manager.acquire("fonts/noto/font.json");
    auto second = manager.acquire("fonts/noto/./font.json");
    REQUIRE(first);
    REQUIRE(second);
    CHECK(*first == *second);
    CHECK(*manager.state(*first) == State::Ready);
    REQUIRE(manager.release(*first));
    CHECK(manager.get(*second));
    REQUIRE(manager.release(*second));
    CHECK_FALSE(manager.get(*first));
    auto again = manager.acquire("fonts/noto/font.json");
    REQUIRE(again);
    CHECK(again->generation != first->generation);
    REQUIRE(manager.release(*again));
    auto failed = manager.acquire("missing.json");
    REQUIRE(failed);
    CHECK(*manager.state(*failed) == State::Failed);
    CHECK(manager.error(*failed)->message.find("missing.json") != std::string::npos);
    REQUIRE(manager.release(*failed));
}
