// Validates the complete baked font before exposing any metric or coverage borrow.
// Referenced atlas paths stay under the manifest directory, through ByteReader only.
#include <algorithm>
#include <nlohmann/json.hpp>
#include <somnium/assets/font.hpp>
#include <somnium/core/profile.hpp>

namespace somnium::assets {
namespace {
using Json = nlohmann::json;
auto invalid(std::string message) {
    return tl::unexpected(Error{ErrorCode::InvalidArgument, "Font: " + std::move(message)});
}
bool fields(const Json& value, std::initializer_list<std::string_view> names) {
    if (!value.is_object() || value.size() != names.size())
        return false;
    return std::all_of(names.begin(), names.end(), [&](auto name) { return value.contains(name); });
}
bool integer(const Json& value, std::int32_t minimum, std::int32_t maximum) {
    if (!value.is_number_integer())
        return false;
    if (value.is_number_unsigned())
        return maximum >= 0 && value.get<std::uint64_t>() <= static_cast<std::uint64_t>(maximum) &&
               (minimum <= 0 || value.get<std::uint64_t>() >= static_cast<std::uint64_t>(minimum));
    const auto number = value.get<std::int64_t>();
    return number >= minimum && number <= maximum;
}
template <std::size_t Size>
bool vector(const Json& value, std::int32_t minimum, std::int32_t maximum) {
    return value.is_array() && value.size() == Size &&
           std::all_of(value.begin(), value.end(),
                       [&](const auto& v) { return integer(v, minimum, maximum); });
}
Result<FontScale> scaleData(const Json& value, std::span<const std::uint32_t> codes) {
    constexpr auto extent = static_cast<std::int32_t>(core::kMaxFontAtlasExtent);
    if (!fields(value, {"scale", "atlas", "width", "height", "ascent", "line_height", "glyphs",
                        "kerning"}) ||
        !integer(value["width"], 1, extent) || !integer(value["height"], 1, extent) ||
        !integer(value["line_height"], 1, extent) || !integer(value["ascent"], 1, extent) ||
        value["ascent"] > value["line_height"])
        return invalid("invalid atlas dimensions or vertical metrics");
    FontScale result;
    result.width = value["width"].get<std::uint32_t>();
    result.height = value["height"].get<std::uint32_t>();
    result.ascent = value["ascent"].get<std::int32_t>();
    result.lineHeight = value["line_height"].get<std::int32_t>();
    const auto& glyphs = value["glyphs"];
    if (!glyphs.is_array() || glyphs.size() != codes.size())
        return invalid("glyph count differs from the declared charset");
    result.glyphs.reserve(glyphs.size());
    for (std::size_t i = 0; i < glyphs.size(); ++i) {
        const auto& record = glyphs[i];
        if (!fields(record, {"codepoint", "rect", "bearing", "advance"}) ||
            record["codepoint"] != codes[i] || !integer(record["codepoint"], 32, 0x024f) ||
            !vector<4>(record["rect"], 0, extent) ||
            !vector<2>(record["bearing"], -extent, extent) ||
            !integer(record["advance"], 0, extent))
            return invalid("invalid, duplicate or unordered glyph metrics at " + std::to_string(i));
        FontGlyph glyph;
        glyph.codepoint = codes[i];
        const auto& rect = record["rect"];
        glyph.x = rect[0].get<std::int32_t>();
        glyph.y = rect[1].get<std::int32_t>();
        glyph.width = rect[2].get<std::int32_t>();
        glyph.height = rect[3].get<std::int32_t>();
        glyph.bearingX = record["bearing"][0].get<std::int32_t>();
        glyph.bearingY = record["bearing"][1].get<std::int32_t>();
        glyph.advance = record["advance"].get<std::int32_t>();
        if (static_cast<std::uint32_t>(glyph.x + glyph.width) > result.width ||
            static_cast<std::uint32_t>(glyph.y + glyph.height) > result.height ||
            (glyph.width == 0) != (glyph.height == 0))
            return invalid("glyph rectangle exceeds atlas bounds");
        result.glyphs.push_back(glyph);
    }
    const auto& pairs = value["kerning"];
    if (!pairs.is_array() || pairs.size() > core::kMaxFontKerningPairs)
        return invalid("kerning pair capacity exceeded");
    std::pair<std::uint32_t, std::uint32_t> previous{};
    result.pairs.reserve(pairs.size());
    for (const auto& pair : pairs) {
        if (!vector<3>(pair, -extent, extent) || !integer(pair[0], 32, 0x024f) ||
            !integer(pair[1], 32, 0x024f))
            return invalid("invalid integer kerning pair");
        const auto left = pair[0].get<std::uint32_t>(), right = pair[1].get<std::uint32_t>();
        const auto key = std::pair(left, right);
        if (key <= previous || !result.glyph(left) || !result.glyph(right))
            return invalid("unknown, duplicate or unordered kerning pair");
        result.pairs.push_back({left, right, pair[2].get<std::int32_t>()});
        previous = key;
    }
    return result;
}
Result<Font> decode(const core::ByteReader& reader, std::string_view path) {
    if (!path.ends_with(".json"))
        return invalid("expected a baked JSON manifest; runtime font rasterization is unavailable");
    auto canonical = core::logicalPath(path);
    if (!canonical)
        return tl::unexpected(canonical.error());
    const auto slash = canonical->rfind('/');
    const auto directory =
        slash == std::string::npos ? std::string{} : canonical->substr(0, slash + 1);
    auto bytes = reader.read(*canonical);
    if (!bytes)
        return tl::unexpected(bytes.error());
    if (bytes->empty() || bytes->size() > core::kMaxFontManifestBytes)
        return invalid("empty or oversized manifest");
    const auto data = Json::parse(bytes->begin(), bytes->end(), nullptr, false);
    if (!fields(data, {"version", "source_sha256", "base_pixels", "codepoints", "scales"}) ||
        !integer(data["version"], 1, 1) || !integer(data["base_pixels"], 1, 256) ||
        !data["source_sha256"].is_string())
        return invalid("invalid manifest fields or unsupported version");
    const auto& sha = data["source_sha256"].get_ref<const std::string&>();
    if (sha.size() != 64 || !std::all_of(sha.begin(), sha.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }))
        return invalid("invalid source SHA-256");
    const auto& declared = data["codepoints"];
    if (!declared.is_array() || declared.empty() || declared.size() > core::kMaxFontGlyphs)
        return invalid("invalid charset capacity");
    std::vector<std::uint32_t> codes;
    codes.reserve(declared.size());
    for (const auto& code : declared) {
        if (!integer(code, 32, 0x024f))
            return invalid("charset must contain Latin scalars");
        const auto current = code.get<std::uint32_t>();
        if (!codes.empty() && current <= codes.back())
            return invalid("charset must be unique and sorted");
        codes.push_back(current);
    }
    if (!data["scales"].is_array() || data["scales"].size() != core::kMaxUiScale)
        return invalid("one native atlas per integer scale is required");
    Font result;
    result.basePixels = data["base_pixels"].get<std::uint32_t>();
    for (std::size_t i = 0; i < result.scales.size(); ++i) {
        const auto& record = data["scales"][i];
        if (!record.is_object() || !record.contains("scale") ||
            !integer(record["scale"], 1, core::kMaxUiScale) || record["scale"] != i + 1 ||
            !record.contains("atlas") || !record["atlas"].is_string())
            return invalid("invalid scale order or atlas path");
        auto scale = scaleData(record, codes);
        if (!scale)
            return tl::unexpected(scale.error());
        const auto& relative = record["atlas"].get_ref<const std::string&>();
        auto checked = core::logicalPath(relative);
        if (!checked || *checked != relative || !relative.ends_with(".r8"))
            return invalid("atlas path must be canonical, relative and end in .r8");
        auto coverage = reader.read(directory + relative);
        if (!coverage)
            return tl::unexpected(coverage.error());
        if (coverage->size() != std::size_t{scale->width} * scale->height)
            return invalid("atlas byte count differs from dimensions: " + relative);
        scale->coverage = std::move(*coverage);
        result.scales[i] = std::move(*scale);
    }
    return result;
}
} // namespace
Result<Font> FontLoader::load(const core::ByteReader& reader, std::string_view path) const {
    SOMNIUM_PROFILE_SCOPE("assets.font");
    auto result = decode(reader, path);
    if (!result)
        return tl::unexpected(
            Error{result.error().code, std::string(path) + ": " + result.error().message});
    return result;
}
} // namespace somnium::assets
