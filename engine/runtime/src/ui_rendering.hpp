// Reconciles World-owned CPU leases with bounded renderer image bindings.
// Every emitted font/image view is borrowed; quads retain only a generation-checked identity.
#pragma once
#include <somnium/renderer/ui_renderer.hpp>
#include <somnium/scene/world.hpp>
#include <somnium/ui/context.hpp>

namespace somnium::runtime {
class SOMNIUM_ENGINE_TYPE UiRendering final : public ui::Resources {
  public:
    [[nodiscard]] SOMNIUM_ENGINE_API static Result<std::unique_ptr<UiRendering>>
    create(gpu::Device& device, assets::AssetManager<assets::Font>& fonts,
           assets::AssetManager<assets::Image>& images);
    SOMNIUM_ENGINE_API ~UiRendering() override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> prepare(const scene::World& world);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<ui::FontView> font(assets::FontHandle handle,
                                                               std::uint32_t scale) const override;
    [[nodiscard]] SOMNIUM_ENGINE_API Result<ui::ImageView>
    image(assets::AssetHandle<assets::Image> handle) const override;
    [[nodiscard]] core::UiImageId solid() const override {
        return m_bindings.front().image;
    }
    [[nodiscard]] std::span<const renderer::UiImageBinding> bindings() const {
        return m_bindings;
    }

  private:
    struct Entry {
        assets::FontHandle font{};
        assets::AssetHandle<assets::Image> image{};
        std::uint32_t scale = 0;
        renderer::UiImageBinding binding;
        bool used = false;
    };
    SOMNIUM_ENGINE_API UiRendering(gpu::Device& device, assets::AssetManager<assets::Font>& fonts,
                                   assets::AssetManager<assets::Image>& images);
    [[nodiscard]] SOMNIUM_ENGINE_API Result<void> insert(Entry entry,
                                                         std::span<const std::byte> bytes);
    gpu::Device& m_device;
    assets::AssetManager<assets::Font>& m_fonts;
    assets::AssetManager<assets::Image>& m_images;
    HandlePool<core::UiImageTag> m_ids;
    std::vector<Entry> m_cache;
    std::vector<renderer::UiImageBinding> m_bindings;
};
} // namespace somnium::runtime
