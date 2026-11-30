// Offline Latin atlas baker for the isolated UI experiment.
// Integer metrics and coverage bytes are assets; the GPU process never opens a font.
#define STB_TRUETYPE_IMPLEMENTATION
#include <nlohmann/json.hpp>
#include <stb_truetype.h>

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace {
void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 4, "usage: spike_font_bake font.ttf spec.json output");
    std::ifstream source(argv[1], std::ios::binary);
    require(source.good(), "missing font (Git LFS required)");
    const std::vector<unsigned char> font{std::istreambuf_iterator<char>(source), {}};
    require(font.size() > 10000, "invalid font or LFS pointer");
    std::ifstream specification(argv[2]);
    const auto spec = nlohmann::json::parse(specification);
    stbtt_fontinfo info{};
    require(stbtt_InitFont(&info, font.data(), 0) != 0, "invalid TrueType font");
    const float scale = stbtt_ScaleForPixelHeight(&info, spec.at("font_height").get<float>());
    const int width = spec.at("atlas_width"), height = spec.at("atlas_height");
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width * height));
    pixels[0] = 255; // A white texel shares the mask atlas with solid panels.
    auto codes = spec.at("codepoints").get<std::vector<int>>();
    nlohmann::json metrics = {{"version", 1},
                              {"width", width},
                              {"height", height},
                              {"glyphs", nlohmann::json::object()},
                              {"kerning", nlohmann::json::object()}};
    int x = 2, y = 2, row = 0;
    for (const int code : codes) {
        require(stbtt_FindGlyphIndex(&info, code) != 0, "declared glyph absent");
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, advance = 0, bearing = 0;
        stbtt_GetCodepointBitmapBox(&info, code, scale, scale, &x0, &y0, &x1, &y1);
        stbtt_GetCodepointHMetrics(&info, code, &advance, &bearing);
        const int w = x1 - x0, h = y1 - y0;
        if (x + w + 1 >= width) {
            x = 2;
            y += row + 2;
            row = 0;
        }
        require(y + h + 1 < height, "atlas capacity exceeded");
        if (w && h) {
            stbtt_MakeCodepointBitmap(&info, pixels.data() + y * width + x, w, h, width, scale,
                                      scale, code);
        }
        metrics["glyphs"][std::to_string(code)] = {
            {"rect", {x, y, w, h}},
            {"bearing", {x0, y0}},
            {"advance", std::lround(static_cast<float>(advance) * scale)}};
        x += w + 2;
        row = std::max(row, h);
        for (const int other : codes) {
            const auto kern = std::lround(
                static_cast<float>(stbtt_GetCodepointKernAdvance(&info, code, other)) * scale);
            if (kern) {
                metrics["kerning"][std::to_string(code) + ":" + std::to_string(other)] = kern;
            }
        }
    }
    const std::filesystem::path output(argv[3]);
    std::filesystem::create_directories(output);
    std::ofstream atlas(output / "atlas.r8", std::ios::binary);
    atlas.write(reinterpret_cast<const char*>(pixels.data()),
                static_cast<std::streamsize>(pixels.size()));
    std::ofstream manifest(output / "metrics.json", std::ios::binary);
    manifest << metrics.dump(2) << '\n';
    require(atlas.good() && manifest.good(), "cannot write atlas");
}
