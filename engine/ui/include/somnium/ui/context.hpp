// Emits borrowed font/image assets into a bounded neutral quad list.
// Calls are transactional; the game owns all selection and application state.
#pragma once
#include <somnium/assets/font.hpp>
#include <somnium/assets/model.hpp>
#include <somnium/core/quad_list.hpp>
#include <somnium/ui/layout.hpp>

namespace somnium::ui {
struct FontView {
    const assets::FontScale& metrics;
    core::UiImageId image;
};
struct ImageView {
    core::UiImageId image;
    core::Extent2D extent;
};
class SOMNIUM_ENGINE_TYPE Resources {
  public:
    virtual ~Resources() = default;
    [[nodiscard]] virtual Result<FontView> font(assets::FontHandle handle,
                                                std::uint32_t scale) const = 0;
    [[nodiscard]] virtual Result<ImageView>
    image(assets::AssetHandle<assets::Image> handle) const = 0;
    [[nodiscard]] virtual core::UiImageId solid() const = 0;
};
struct TextSize {
    std::int32_t width = 0, height = 0, left = 0, top = 0;
    std::uint32_t quads = 0;
};
enum class TextAlign : std::uint8_t { Left, Center, Right };
struct ButtonPaint {
    core::UiColor background;
    core::UiColor foreground{1, 1, 1, 1};
};
[[nodiscard]] SOMNIUM_ENGINE_API Result<TextSize> measure(const assets::FontScale& font,
                                                          std::string_view text);
class Context final {
  public:
    Context(core::QuadList& output, const Resources& resources)
        : m_output(output), m_resources(resources) {}
    [[nodiscard]] Layout layout() const {
        return Layout(m_output.extent);
    }
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> panel(core::PixelRect rect, core::UiColor color);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> image(core::PixelRect rect,
                                                        assets::AssetHandle<assets::Image> image,
                                                        core::UiColor tint = {1, 1, 1, 1});
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void>
    label(core::PixelRect rect, assets::FontHandle font, std::string_view text,
          core::UiColor color = {1, 1, 1, 1}, TextAlign align = TextAlign::Left);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void>
    button(core::PixelRect rect, assets::FontHandle font, std::string_view text, ButtonPaint paint);

  private:
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> append(const core::Quad& quad);
    core::QuadList& m_output;
    const Resources& m_resources;
};
} // namespace somnium::ui
