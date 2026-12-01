// Rasterizes each integer scale from the pinned font, never by resizing an atlas.
// Integer metrics and coverage are portable products; this executable is offline only.
#define STB_TRUETYPE_IMPLEMENTATION
#include <nlohmann/json.hpp>
#include <stb_truetype.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace {
using Json = nlohmann::json;
void require(bool valid, const char* message) {
    if (!valid) {
        std::cerr << "Font baker: " << message << '\n';
        std::exit(1);
    }
}
Json bakeScale(const stbtt_fontinfo& info, const std::vector<int>& codes, int base, int factor,
               const std::filesystem::path& output) {
    const float scale = stbtt_ScaleForPixelHeight(&info, static_cast<float>(base * factor));
    const int width = 512 * factor, height = 256 * factor;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height));
    int ascent = 0, descent = 0, gap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &gap);
    const auto filename = "atlas-" + std::to_string(factor) + ".r8";
    Json result = {{"scale", factor},
                   {"atlas", filename},
                   {"width", width},
                   {"height", height},
                   {"ascent", std::lround(static_cast<float>(ascent) * scale)},
                   {"line_height", std::lround(static_cast<float>(ascent - descent + gap) * scale)},
                   {"glyphs", Json::array()},
                   {"kerning", Json::array()}};
    int x = 1, y = 1, row = 0;
    for (const int code : codes) {
        require(stbtt_FindGlyphIndex(&info, code) != 0, "declared glyph absent");
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, advance = 0, bearing = 0;
        stbtt_GetCodepointBitmapBox(&info, code, scale, scale, &x0, &y0, &x1, &y1);
        stbtt_GetCodepointHMetrics(&info, code, &advance, &bearing);
        const int w = x1 - x0, h = y1 - y0;
        if (x + w + 1 >= width) {
            x = 1;
            y += row + 2;
            row = 0;
        }
        require(w >= 0 && h >= 0 && x + w < width && y + h < height, "atlas capacity exceeded");
        if (w != 0 && h != 0)
            stbtt_MakeCodepointBitmap(&info, pixels.data() + y * width + x, w, h, width, scale,
                                      scale, code);
        result["glyphs"].push_back({{"codepoint", code},
                                    {"rect", {x, y, w, h}},
                                    {"bearing", {x0, y0}},
                                    {"advance", std::lround(static_cast<float>(advance) * scale)}});
        x += w + 2;
        row = std::max(row, h);
        for (const int other : codes) {
            const auto adjustment = std::lround(
                static_cast<float>(stbtt_GetCodepointKernAdvance(&info, code, other)) * scale);
            if (adjustment != 0)
                result["kerning"].push_back({code, other, adjustment});
        }
    }
    std::ofstream atlas(output / filename, std::ios::binary);
    atlas.write(reinterpret_cast<const char*>(pixels.data()),
                static_cast<std::streamsize>(pixels.size()));
    require(atlas.good(), "cannot write atlas");
    return result;
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 5, "usage: somnium_font_bake font.ttf charset.json output source-sha256");
    std::ifstream source(argv[1], std::ios::binary);
    const std::vector<unsigned char> font{std::istreambuf_iterator<char>(source), {}};
    require(font.size() > 10000, "invalid font or Git LFS pointer");
    std::ifstream specification(argv[2]);
    const auto spec = Json::parse(specification, nullptr, false);
    require(spec.is_object() && spec.value("version", 0) == 1, "invalid charset version");
    const auto codes = spec.at("codepoints").get<std::vector<int>>();
    const int base = spec.at("base_pixels");
    require(base == 32 && !codes.empty() && codes.size() <= 256,
            "invalid font size or charset capacity");
    require(std::is_sorted(codes.begin(), codes.end()) &&
                std::adjacent_find(codes.begin(), codes.end()) == codes.end(),
            "charset must be sorted and unique");
    for (const auto code : codes)
        require(code >= 32 && code <= 0x024f, "only declared Latin glyphs are supported");
    stbtt_fontinfo info{};
    require(stbtt_InitFont(&info, font.data(), 0) != 0, "invalid TrueType font");
    const std::filesystem::path output(argv[3]);
    std::filesystem::create_directories(output);
    Json manifest = {{"version", 1},
                     {"source_sha256", argv[4]},
                     {"base_pixels", base},
                     {"codepoints", codes},
                     {"scales", Json::array()}};
    for (int factor = 1; factor <= 4; ++factor)
        manifest["scales"].push_back(bakeScale(info, codes, base, factor, output));
    std::ofstream file(output / "font.json", std::ios::binary);
    file << manifest.dump(2) << '\n';
    require(file.good(), "cannot write manifest");
}
