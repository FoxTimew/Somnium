// Retains CPU font/image requests transactionally for game-defined scene components.
// Rendering bindings are deliberately absent; World owns only counted asset handles.
#include <somnium/core/assert.hpp>
#include <somnium/scene/world.hpp>

namespace somnium::scene {
namespace {
auto absent() {
    return tl::unexpected(Error{ErrorCode::InvalidState, "World has no font/image asset context"});
}
template <typename T>
Result<assets::AssetHandle<T>> request(assets::AssetManager<T>* manager, std::string_view path,
                                       std::vector<assets::AssetHandle<T>>& retained) {
    if (!manager)
        return absent();
    auto handle = manager->acquire(path);
    if (!handle)
        return handle;
    auto data = manager->get(*handle);
    if (!data) {
        Error error{ErrorCode::InvalidState, "Scene asset is not Ready: " + std::string(path)};
        const auto failure = manager->error(*handle);
        if (failure)
            error = {failure->code, std::string(path) + ": " + failure->message};
        const auto released = manager->release(*handle);
        SOMNIUM_VERIFY(released);
        return tl::unexpected(std::move(error));
    }
    retained.push_back(*handle);
    return *handle;
}
} // namespace
Result<assets::FontHandle> World::requestFont(std::string_view path) {
    return request(m_assets ? m_assets->fonts : nullptr, path, m_fontRequests);
}
Result<std::string_view> World::fontPath(assets::FontHandle handle) const {
    if (!m_assets || !m_assets->fonts)
        return absent();
    return m_assets->fonts->path(handle);
}
Result<std::reference_wrapper<const assets::Font>>
World::fontData(assets::FontHandle handle) const {
    if (!m_assets || !m_assets->fonts)
        return absent();
    return m_assets->fonts->get(handle);
}
Result<assets::AssetHandle<assets::Image>> World::requestImage(std::string_view path) {
    return request(m_assets ? m_assets->images : nullptr, path, m_imageRequests);
}
Result<std::string_view> World::imagePath(assets::AssetHandle<assets::Image> handle) const {
    if (!m_assets || !m_assets->images)
        return absent();
    return m_assets->images->path(handle);
}
Result<std::reference_wrapper<const assets::Image>>
World::imageData(assets::AssetHandle<assets::Image> handle) const {
    if (!m_assets || !m_assets->images)
        return absent();
    return m_assets->images->get(handle);
}
} // namespace somnium::scene
