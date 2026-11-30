// Uploads font/image coverage only when a scene requests a new asset generation.
// Stable frames reuse both neutral identities and GPU storage without allocation.
#include "ui_rendering.hpp"
#include <algorithm>

namespace somnium::runtime {
UiRendering::UiRendering(gpu::Device& device, assets::AssetManager<assets::Font>& fonts,
                         assets::AssetManager<assets::Image>& images)
    : m_device(device), m_fonts(fonts), m_images(images) {
    m_cache.reserve(core::kMaxUiImages);
    m_bindings.reserve(core::kMaxUiImages);
}
UiRendering::~UiRendering() {
    for (const auto& entry : m_cache)
        (void)m_device.destroy(entry.binding.texture);
}
Result<void> UiRendering::insert(Entry entry, std::span<const std::byte> bytes) {
    if (m_cache.size() == core::kMaxUiImages)
        return tl::unexpected(
            Error{ErrorCode::CapacityExceeded, "UI supports at most 32 resident images"});
    auto& binding = entry.binding;
    const auto kind = binding.kind == renderer::UiImageKind::Coverage
                          ? gpu::TextureKind::SampledR8
                          : gpu::TextureKind::SampledRgba8Srgb;
    auto texture = m_device.createTexture({kind, binding.extent.width, binding.extent.height});
    if (!texture)
        return tl::unexpected(texture.error());
    auto upload = m_device.upload(*texture, bytes);
    if (!upload) {
        (void)m_device.destroy(*texture);
        return upload;
    }
    auto id = m_ids.acquire();
    if (!id) {
        (void)m_device.destroy(*texture);
        return tl::unexpected(id.error());
    }
    binding.image = *id;
    binding.texture = *texture;
    entry.used = true;
    m_cache.push_back(entry);
    return {};
}
Result<std::unique_ptr<UiRendering>>
UiRendering::create(gpu::Device& device, assets::AssetManager<assets::Font>& fonts,
                    assets::AssetManager<assets::Image>& images) {
    auto result = std::unique_ptr<UiRendering>(new UiRendering(device, fonts, images));
    constexpr std::array white{std::byte{255}};
    Entry solid;
    solid.binding = {{}, {}, {1, 1}, renderer::UiImageKind::Coverage};
    auto inserted = result->insert(solid, white);
    if (!inserted)
        return tl::unexpected(inserted.error());
    result->m_bindings.push_back(result->m_cache.front().binding);
    return result;
}
Result<void> UiRendering::prepare(const scene::World& world) {
    for (auto& entry : m_cache)
        entry.used = (!entry.font && !entry.image) ||
                     (entry.font && std::ranges::find(world.requestedFonts(), entry.font) !=
                                        world.requestedFonts().end()) ||
                     (entry.image && std::ranges::find(world.requestedImages(), entry.image) !=
                                         world.requestedImages().end());
    // Retire unused generations before admitting replacements into the bounded cache.
    for (const auto& entry : m_cache) {
        if (entry.used)
            continue;
        auto retired = m_device.destroy(entry.binding.texture);
        if (!retired)
            return retired;
        auto released = m_ids.release(entry.binding.image);
        if (!released)
            return released;
    }
    std::erase_if(m_cache, [](const Entry& entry) { return !entry.used; });
    for (auto handle : world.requestedFonts()) {
        auto loaded = m_fonts.get(handle);
        if (!loaded)
            return tl::unexpected(loaded.error());
        for (std::uint32_t scale = 1; scale <= core::kMaxUiScale; ++scale) {
            if (std::ranges::any_of(m_cache, [&](const Entry& entry) {
                    return entry.font == handle && entry.scale == scale;
                }))
                continue;
            const auto& atlas = loaded->get().scales[scale - 1];
            Entry entry;
            entry.font = handle;
            entry.scale = scale;
            entry.binding = {{}, {}, {atlas.width, atlas.height}, renderer::UiImageKind::Coverage};
            auto inserted = insert(entry, atlas.coverage);
            if (!inserted)
                return inserted;
        }
    }
    for (auto handle : world.requestedImages()) {
        if (std::ranges::any_of(m_cache, [&](const Entry& entry) { return entry.image == handle; }))
            continue;
        auto loaded = m_images.get(handle);
        if (!loaded)
            return tl::unexpected(loaded.error());
        const auto& image = loaded->get();
        Entry entry;
        entry.image = handle;
        entry.binding = {{}, {}, {image.width, image.height}, renderer::UiImageKind::Color};
        auto inserted = insert(entry, image.rgba);
        if (!inserted)
            return inserted;
    }
    m_bindings.clear();
    for (const auto& entry : m_cache)
        m_bindings.push_back(entry.binding);
    return {};
}
Result<ui::FontView> UiRendering::font(assets::FontHandle handle, std::uint32_t scale) const {
    const auto found = std::ranges::find_if(
        m_cache, [&](const Entry& entry) { return entry.font == handle && entry.scale == scale; });
    if (!handle || found == m_cache.end())
        return tl::unexpected(
            Error{ErrorCode::InvalidHandle, "UI font generation was not prepared"});
    auto loaded = m_fonts.get(handle);
    if (!loaded)
        return tl::unexpected(loaded.error());
    return ui::FontView{loaded->get().scales[scale - 1], found->binding.image};
}
Result<ui::ImageView> UiRendering::image(assets::AssetHandle<assets::Image> handle) const {
    const auto found =
        std::ranges::find_if(m_cache, [&](const Entry& entry) { return entry.image == handle; });
    if (!handle || found == m_cache.end())
        return tl::unexpected(
            Error{ErrorCode::InvalidHandle, "UI image generation was not prepared"});
    auto loaded = m_images.get(handle);
    if (!loaded)
        return tl::unexpected(loaded.error());
    return ui::ImageView{found->binding.image, found->binding.extent};
}
} // namespace somnium::runtime
