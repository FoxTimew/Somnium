// Contains SDL initialization, window ownership and native event collection.
// No GPU device, ImGui include or UI-specific conditional belongs here.
#include <somnium/platform/events.hpp>
#include <somnium/platform/native.hpp>
#include <somnium/platform/platform.hpp>

#include "input_translation.hpp"
#include <somnium/core/assert.hpp>
#include <somnium/core/conventions.hpp>
#include <somnium/core/log.hpp>
#include <somnium/core/profile.hpp>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace somnium::platform {
struct Platform::Impl {
    SDL_Window* window = nullptr;
    bool initialized = false;
    void* observerContext = nullptr;
    void (*observer)(void*, const SDL_Event&) = nullptr;
    std::thread::id owner = std::this_thread::get_id();
    std::vector<core::InputEvent> input;
    std::optional<InputReplay> replay;
    std::array<SDL_Gamepad*, 4> gamepads{};

    ~Impl() {
        SOMNIUM_VERIFY(owner == std::this_thread::get_id());
        for (auto* pad : gamepads)
            if (pad)
                SDL_CloseGamepad(pad);
        if (window) {
            SDL_DestroyWindow(window);
        }
        if (initialized) {
            SDL_Quit();
        }
    }
};

Platform::Platform(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {
    SOMNIUM_PROFILE_ALLOC(this, sizeof(Platform));
}

Platform::~Platform() {
    SOMNIUM_PROFILE_FREE(this);
}

Result<std::unique_ptr<Platform>> Platform::create(const WindowConfig& config) {
    if (config.width < static_cast<int>(core::kUiReferenceWidth) ||
        config.height < static_cast<int>(core::kUiReferenceHeight) ||
        config.title.find('\0') != std::string_view::npos) {
        return tl::unexpected(
            Error{ErrorCode::InvalidArgument, "Invalid window configuration (minimum 960x540)"});
    }
    auto session = createHeadless();
    if (!session) {
        return tl::unexpected(session.error());
    }
    const std::string title(config.title);
    (*session)->m_impl->window =
        SDL_CreateWindow(title.c_str(), config.width, config.height, SDL_WINDOW_RESIZABLE);
    if (!(*session)->m_impl->window) {
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    }
    if (!SDL_SetWindowMinimumSize((*session)->m_impl->window,
                                  static_cast<int>(core::kUiReferenceWidth),
                                  static_cast<int>(core::kUiReferenceHeight)))
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    (*session)->m_impl->input.reserve(128);
    return session;
}

Result<std::unique_ptr<Platform>> Platform::createHeadless() {
    if (SDL_WasInit(0) != 0) {
        return tl::unexpected(Error{ErrorCode::InvalidState, "SDL session already owned"});
    }
    auto impl = std::make_unique<Impl>();
    SDL_SetMainReady();
    impl->initialized = true; // SDL_Quit also cleans up a partially failed initialization.
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    }
    return std::unique_ptr<Platform>(new Platform(std::move(impl)));
}

Events Platform::pollEvents(std::uint64_t nextStep) {
    SOMNIUM_VERIFY(m_impl->owner == std::this_thread::get_id());
    SOMNIUM_PROFILE_SCOPE("platform.events");
    Events result;
    m_impl->input.clear();
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
        if (m_impl->observer)
            m_impl->observer(m_impl->observerContext, event);
        if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
            auto slot = std::ranges::find(m_impl->gamepads, nullptr);
            if (slot == m_impl->gamepads.end()) {
                Log::write("platform", Log::Level::Warning,
                           "Only four simultaneous gamepads are supported");
                continue;
            }
            *slot = SDL_OpenGamepad(event.gdevice.which);
            if (!*slot) {
                Log::write("platform", Log::Level::Warning, SDL_GetError());
                continue;
            }
        } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
            for (auto& pad : m_impl->gamepads) {
                if (pad && SDL_GetGamepadID(pad) == event.gdevice.which) {
                    SDL_CloseGamepad(pad);
                    pad = nullptr;
                }
            }
        }
        if (!m_impl->replay) {
            int width = 0, height = 0;
            if (m_impl->window && SDL_GetWindowSize(m_impl->window, &width, &height) && width > 0 &&
                height > 0) {
                const core::Extent2D extent{static_cast<std::uint32_t>(width),
                                            static_cast<std::uint32_t>(height)};
                if (auto pointer = detail::translatePointer(event, nextStep, extent))
                    m_impl->input.push_back(*pointer);
                else if ((event.type == SDL_EVENT_WINDOW_MOUSE_ENTER ||
                          event.type == SDL_EVENT_WINDOW_RESIZED ||
                          event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) &&
                         event.window.windowID == SDL_GetWindowID(m_impl->window)) {
                    core::InputEvent pointerEvent{.kind = core::InputEventKind::PointerPosition,
                                                  .step = nextStep};
                    auto& position = pointerEvent.pointer;
                    SDL_GetMouseState(&position.x, &position.y);
                    position.extent = extent;
                    position.present =
                        (SDL_GetWindowFlags(m_impl->window) & SDL_WINDOW_MOUSE_FOCUS) != 0;
                    m_impl->input.push_back(pointerEvent);
                }
            }
            if (auto input = detail::translateInput(event, nextStep))
                m_impl->input.push_back(*input);
        }
        if (event.type == SDL_EVENT_QUIT) {
            result.quitRequested = true;
        } else if (m_impl->window && event.type >= SDL_EVENT_WINDOW_FIRST &&
                   event.type <= SDL_EVENT_WINDOW_LAST &&
                   event.window.windowID == SDL_GetWindowID(m_impl->window)) {
            if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                result.quitRequested = true;
            }
            if (event.type == SDL_EVENT_WINDOW_RESTORED ||
                event.type == SDL_EVENT_WINDOW_MINIMIZED) {
                result.clockResetRequested = true;
            }
        }
    }
    result.input = m_impl->input;
    return result;
}

void Platform::setReplay(InputReplay replay) {
    SOMNIUM_VERIFY(m_impl->owner == std::this_thread::get_id());
    m_impl->replay = std::move(replay);
}
bool Platform::replaying() const {
    return m_impl->replay.has_value();
}
Result<core::Extent2D> Platform::pixelExtent() const {
    SOMNIUM_VERIFY(m_impl->owner == std::this_thread::get_id());
    int width = 0, height = 0;
    if (!m_impl->window || !SDL_GetWindowSizeInPixels(m_impl->window, &width, &height) ||
        width < 0 || height < 0)
        return tl::unexpected(Error{ErrorCode::Platform, "Cannot obtain window pixel extent"});
    return core::Extent2D{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
}
Result<std::span<const core::InputEvent>> Platform::replayEvents(std::uint64_t step) {
    SOMNIUM_VERIFY(m_impl->owner == std::this_thread::get_id());
    auto& replay = m_impl->replay;
    if (replay.has_value())
        return replay.value().next(step);
    return std::span<const core::InputEvent>{};
}

Result<void> Platform::waitEvents() const {
    SOMNIUM_VERIFY(m_impl->owner == std::this_thread::get_id());
    if (!SDL_WaitEvent(nullptr))
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    return {};
}

SDL_Window* detail::Access::window(Platform& platform) {
    SOMNIUM_VERIFY(platform.m_impl->owner == std::this_thread::get_id());
    return platform.m_impl->window;
}
void detail::EventAccess::setObserver(Platform& platform, void* context,
                                      void (*observer)(void*, const SDL_Event&)) {
    SOMNIUM_VERIFY(platform.m_impl->owner == std::this_thread::get_id());
    platform.m_impl->observerContext = context;
    platform.m_impl->observer = observer;
}

Result<void> Platform::requestQuit() {
    SDL_Event event{};
    event.type = SDL_EVENT_QUIT;
    if (!SDL_PushEvent(&event)) {
        return tl::unexpected(Error{ErrorCode::Platform, SDL_GetError()});
    }
    return {};
}
} // namespace somnium::platform
