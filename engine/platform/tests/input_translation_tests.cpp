// Checks native translation in platform; the input test binary never sees SDL.
// All cases use event values directly and require no initialized device.
#include "input_translation.hpp"
#include <SDL3/SDL_mouse.h>
#include <doctest/doctest.h>
#include <somnium/platform/platform.hpp>

TEST_CASE("Absolute pointer and relative camera motion remain distinct neutral events") {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.x = 100.5F;
    event.motion.y = 40;
    event.motion.xrel = -3;
    event.motion.yrel = 7;
    auto pointer = somnium::platform::detail::translatePointer(event, 7, {1280, 720});
    auto motion = somnium::platform::detail::translateInput(event, 7);
    REQUIRE(pointer);
    REQUIRE(motion);
    if (!pointer || !motion)
        return;
    CHECK(pointer->step == 7);
    CHECK(pointer->pointer.x == 100.5F);
    CHECK(pointer->pointer.extent.height == 720);
    CHECK(pointer->pointer.present);
    CHECK(motion->x == -3);
    CHECK(motion->y == 7);
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.x = -2;
    event.button.y = 8;
    pointer = somnium::platform::detail::translatePointer(event, 8, {960, 540});
    REQUIRE(pointer);
    if (!pointer)
        return;
    CHECK(pointer->pointer.x == -2);
    event.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    pointer = somnium::platform::detail::translatePointer(event, 9, {960, 540});
    REQUIRE(pointer);
    if (!pointer)
        return;
    CHECK_FALSE(pointer->pointer.present);
    CHECK_FALSE(somnium::platform::Platform::create({"Too small", 959, 540}));
    CHECK_FALSE(somnium::platform::Platform::create({"Too small", 960, 539}));
}

TEST_CASE("Native controls become raw Somnium events stamped with the next step") {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_R;
    event.key.down = true;
    auto key = somnium::platform::detail::translateInput(event, 42);
    REQUIRE(key);
    if (!key)
        return;
    CHECK(key->step == 42);
    CHECK(key->key == somnium::core::Key::R);
    CHECK(key->down);
    event.key.repeat = true;
    CHECK_FALSE(somnium::platform::detail::translateInput(event, 42));
    event = {};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.y = 1.25F;
    event.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    auto wheel = somnium::platform::detail::translateInput(event, 43);
    REQUIRE(wheel);
    if (!wheel)
        return;
    CHECK(wheel->y == -1.25F);
    event = {};
    event.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    event.gaxis.which = 99;
    event.gaxis.axis = SDL_GAMEPAD_AXIS_RIGHTX;
    event.gaxis.value = -32768;
    auto pad = somnium::platform::detail::translateInput(event, 44);
    REQUIRE(pad);
    if (!pad)
        return;
    CHECK(pad->device == 99);
    CHECK(pad->gamepadAxis == somnium::core::GamepadAxis::RightX);
    CHECK(pad->value == -32768);
}

TEST_CASE("Every declared physical key has exactly one native translation") {
    std::array<unsigned, static_cast<std::size_t>(somnium::core::Key::Count)> seen{};
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    constexpr std::array codes{SDL_SCANCODE_A,
                               SDL_SCANCODE_B,
                               SDL_SCANCODE_C,
                               SDL_SCANCODE_D,
                               SDL_SCANCODE_E,
                               SDL_SCANCODE_F,
                               SDL_SCANCODE_G,
                               SDL_SCANCODE_H,
                               SDL_SCANCODE_I,
                               SDL_SCANCODE_J,
                               SDL_SCANCODE_K,
                               SDL_SCANCODE_L,
                               SDL_SCANCODE_M,
                               SDL_SCANCODE_N,
                               SDL_SCANCODE_O,
                               SDL_SCANCODE_P,
                               SDL_SCANCODE_Q,
                               SDL_SCANCODE_R,
                               SDL_SCANCODE_S,
                               SDL_SCANCODE_T,
                               SDL_SCANCODE_U,
                               SDL_SCANCODE_V,
                               SDL_SCANCODE_W,
                               SDL_SCANCODE_X,
                               SDL_SCANCODE_Y,
                               SDL_SCANCODE_Z,
                               SDL_SCANCODE_1,
                               SDL_SCANCODE_2,
                               SDL_SCANCODE_3,
                               SDL_SCANCODE_4,
                               SDL_SCANCODE_5,
                               SDL_SCANCODE_6,
                               SDL_SCANCODE_7,
                               SDL_SCANCODE_8,
                               SDL_SCANCODE_9,
                               SDL_SCANCODE_0,
                               SDL_SCANCODE_RETURN,
                               SDL_SCANCODE_ESCAPE,
                               SDL_SCANCODE_BACKSPACE,
                               SDL_SCANCODE_TAB,
                               SDL_SCANCODE_SPACE,
                               SDL_SCANCODE_MINUS,
                               SDL_SCANCODE_EQUALS,
                               SDL_SCANCODE_LEFTBRACKET,
                               SDL_SCANCODE_RIGHTBRACKET,
                               SDL_SCANCODE_BACKSLASH,
                               SDL_SCANCODE_NONUSHASH,
                               SDL_SCANCODE_SEMICOLON,
                               SDL_SCANCODE_APOSTROPHE,
                               SDL_SCANCODE_GRAVE,
                               SDL_SCANCODE_COMMA,
                               SDL_SCANCODE_PERIOD,
                               SDL_SCANCODE_SLASH,
                               SDL_SCANCODE_CAPSLOCK,
                               SDL_SCANCODE_F1,
                               SDL_SCANCODE_F2,
                               SDL_SCANCODE_F3,
                               SDL_SCANCODE_F4,
                               SDL_SCANCODE_F5,
                               SDL_SCANCODE_F6,
                               SDL_SCANCODE_F7,
                               SDL_SCANCODE_F8,
                               SDL_SCANCODE_F9,
                               SDL_SCANCODE_F10,
                               SDL_SCANCODE_F11,
                               SDL_SCANCODE_F12,
                               SDL_SCANCODE_PRINTSCREEN,
                               SDL_SCANCODE_SCROLLLOCK,
                               SDL_SCANCODE_PAUSE,
                               SDL_SCANCODE_INSERT,
                               SDL_SCANCODE_HOME,
                               SDL_SCANCODE_PAGEUP,
                               SDL_SCANCODE_DELETE,
                               SDL_SCANCODE_END,
                               SDL_SCANCODE_PAGEDOWN,
                               SDL_SCANCODE_RIGHT,
                               SDL_SCANCODE_LEFT,
                               SDL_SCANCODE_DOWN,
                               SDL_SCANCODE_UP,
                               SDL_SCANCODE_NUMLOCKCLEAR,
                               SDL_SCANCODE_KP_DIVIDE,
                               SDL_SCANCODE_KP_MULTIPLY,
                               SDL_SCANCODE_KP_MINUS,
                               SDL_SCANCODE_KP_PLUS,
                               SDL_SCANCODE_KP_ENTER,
                               SDL_SCANCODE_KP_1,
                               SDL_SCANCODE_KP_2,
                               SDL_SCANCODE_KP_3,
                               SDL_SCANCODE_KP_4,
                               SDL_SCANCODE_KP_5,
                               SDL_SCANCODE_KP_6,
                               SDL_SCANCODE_KP_7,
                               SDL_SCANCODE_KP_8,
                               SDL_SCANCODE_KP_9,
                               SDL_SCANCODE_KP_0,
                               SDL_SCANCODE_KP_PERIOD,
                               SDL_SCANCODE_NONUSBACKSLASH,
                               SDL_SCANCODE_APPLICATION,
                               SDL_SCANCODE_POWER,
                               SDL_SCANCODE_KP_EQUALS,
                               SDL_SCANCODE_F13,
                               SDL_SCANCODE_F14,
                               SDL_SCANCODE_F15,
                               SDL_SCANCODE_F16,
                               SDL_SCANCODE_F17,
                               SDL_SCANCODE_F18,
                               SDL_SCANCODE_F19,
                               SDL_SCANCODE_F20,
                               SDL_SCANCODE_F21,
                               SDL_SCANCODE_F22,
                               SDL_SCANCODE_F23,
                               SDL_SCANCODE_F24,
                               SDL_SCANCODE_EXECUTE,
                               SDL_SCANCODE_HELP,
                               SDL_SCANCODE_MENU,
                               SDL_SCANCODE_SELECT,
                               SDL_SCANCODE_STOP,
                               SDL_SCANCODE_AGAIN,
                               SDL_SCANCODE_UNDO,
                               SDL_SCANCODE_CUT,
                               SDL_SCANCODE_COPY,
                               SDL_SCANCODE_PASTE,
                               SDL_SCANCODE_FIND,
                               SDL_SCANCODE_MUTE,
                               SDL_SCANCODE_VOLUMEUP,
                               SDL_SCANCODE_VOLUMEDOWN,
                               SDL_SCANCODE_KP_COMMA,
                               SDL_SCANCODE_KP_EQUALSAS400,
                               SDL_SCANCODE_INTERNATIONAL1,
                               SDL_SCANCODE_INTERNATIONAL2,
                               SDL_SCANCODE_INTERNATIONAL3,
                               SDL_SCANCODE_INTERNATIONAL4,
                               SDL_SCANCODE_INTERNATIONAL5,
                               SDL_SCANCODE_INTERNATIONAL6,
                               SDL_SCANCODE_INTERNATIONAL7,
                               SDL_SCANCODE_INTERNATIONAL8,
                               SDL_SCANCODE_INTERNATIONAL9,
                               SDL_SCANCODE_LANG1,
                               SDL_SCANCODE_LANG2,
                               SDL_SCANCODE_LANG3,
                               SDL_SCANCODE_LANG4,
                               SDL_SCANCODE_LANG5,
                               SDL_SCANCODE_LANG6,
                               SDL_SCANCODE_LANG7,
                               SDL_SCANCODE_LANG8,
                               SDL_SCANCODE_LANG9,
                               SDL_SCANCODE_ALTERASE,
                               SDL_SCANCODE_SYSREQ,
                               SDL_SCANCODE_CANCEL,
                               SDL_SCANCODE_CLEAR,
                               SDL_SCANCODE_PRIOR,
                               SDL_SCANCODE_RETURN2,
                               SDL_SCANCODE_SEPARATOR,
                               SDL_SCANCODE_OUT,
                               SDL_SCANCODE_OPER,
                               SDL_SCANCODE_CLEARAGAIN,
                               SDL_SCANCODE_CRSEL,
                               SDL_SCANCODE_EXSEL,
                               SDL_SCANCODE_FRONT,
                               SDL_SCANCODE_KP_00,
                               SDL_SCANCODE_KP_000,
                               SDL_SCANCODE_THOUSANDSSEPARATOR,
                               SDL_SCANCODE_DECIMALSEPARATOR,
                               SDL_SCANCODE_CURRENCYUNIT,
                               SDL_SCANCODE_CURRENCYSUBUNIT,
                               SDL_SCANCODE_KP_LEFTPAREN,
                               SDL_SCANCODE_KP_RIGHTPAREN,
                               SDL_SCANCODE_KP_LEFTBRACE,
                               SDL_SCANCODE_KP_RIGHTBRACE,
                               SDL_SCANCODE_KP_TAB,
                               SDL_SCANCODE_KP_BACKSPACE,
                               SDL_SCANCODE_KP_A,
                               SDL_SCANCODE_KP_B,
                               SDL_SCANCODE_KP_C,
                               SDL_SCANCODE_KP_D,
                               SDL_SCANCODE_KP_E,
                               SDL_SCANCODE_KP_F,
                               SDL_SCANCODE_KP_XOR,
                               SDL_SCANCODE_KP_POWER,
                               SDL_SCANCODE_KP_PERCENT,
                               SDL_SCANCODE_KP_LESS,
                               SDL_SCANCODE_KP_GREATER,
                               SDL_SCANCODE_KP_AMPERSAND,
                               SDL_SCANCODE_KP_DBLAMPERSAND,
                               SDL_SCANCODE_KP_VERTICALBAR,
                               SDL_SCANCODE_KP_DBLVERTICALBAR,
                               SDL_SCANCODE_KP_COLON,
                               SDL_SCANCODE_KP_HASH,
                               SDL_SCANCODE_KP_SPACE,
                               SDL_SCANCODE_KP_AT,
                               SDL_SCANCODE_KP_EXCLAM,
                               SDL_SCANCODE_KP_MEMSTORE,
                               SDL_SCANCODE_KP_MEMRECALL,
                               SDL_SCANCODE_KP_MEMCLEAR,
                               SDL_SCANCODE_KP_MEMADD,
                               SDL_SCANCODE_KP_MEMSUBTRACT,
                               SDL_SCANCODE_KP_MEMMULTIPLY,
                               SDL_SCANCODE_KP_MEMDIVIDE,
                               SDL_SCANCODE_KP_PLUSMINUS,
                               SDL_SCANCODE_KP_CLEAR,
                               SDL_SCANCODE_KP_CLEARENTRY,
                               SDL_SCANCODE_KP_BINARY,
                               SDL_SCANCODE_KP_OCTAL,
                               SDL_SCANCODE_KP_DECIMAL,
                               SDL_SCANCODE_KP_HEXADECIMAL,
                               SDL_SCANCODE_LCTRL,
                               SDL_SCANCODE_LSHIFT,
                               SDL_SCANCODE_LALT,
                               SDL_SCANCODE_LGUI,
                               SDL_SCANCODE_RCTRL,
                               SDL_SCANCODE_RSHIFT,
                               SDL_SCANCODE_RALT,
                               SDL_SCANCODE_RGUI,
                               SDL_SCANCODE_MODE,
                               SDL_SCANCODE_SLEEP,
                               SDL_SCANCODE_WAKE,
                               SDL_SCANCODE_CHANNEL_INCREMENT,
                               SDL_SCANCODE_CHANNEL_DECREMENT,
                               SDL_SCANCODE_MEDIA_PLAY,
                               SDL_SCANCODE_MEDIA_PAUSE,
                               SDL_SCANCODE_MEDIA_RECORD,
                               SDL_SCANCODE_MEDIA_FAST_FORWARD,
                               SDL_SCANCODE_MEDIA_REWIND,
                               SDL_SCANCODE_MEDIA_NEXT_TRACK,
                               SDL_SCANCODE_MEDIA_PREVIOUS_TRACK,
                               SDL_SCANCODE_MEDIA_STOP,
                               SDL_SCANCODE_MEDIA_EJECT,
                               SDL_SCANCODE_MEDIA_PLAY_PAUSE,
                               SDL_SCANCODE_MEDIA_SELECT,
                               SDL_SCANCODE_AC_NEW,
                               SDL_SCANCODE_AC_OPEN,
                               SDL_SCANCODE_AC_CLOSE,
                               SDL_SCANCODE_AC_EXIT,
                               SDL_SCANCODE_AC_SAVE,
                               SDL_SCANCODE_AC_PRINT,
                               SDL_SCANCODE_AC_PROPERTIES,
                               SDL_SCANCODE_AC_SEARCH,
                               SDL_SCANCODE_AC_HOME,
                               SDL_SCANCODE_AC_BACK,
                               SDL_SCANCODE_AC_FORWARD,
                               SDL_SCANCODE_AC_STOP,
                               SDL_SCANCODE_AC_REFRESH,
                               SDL_SCANCODE_AC_BOOKMARKS,
                               SDL_SCANCODE_SOFTLEFT,
                               SDL_SCANCODE_SOFTRIGHT,
                               SDL_SCANCODE_CALL,
                               SDL_SCANCODE_ENDCALL};
    for (auto code : codes) {
        event.key.scancode = code;
        auto translated = somnium::platform::detail::translateInput(event, 0);
        REQUIRE(translated);
        if (!translated)
            return;
        if (translated->key != somnium::core::Key::Unknown)
            ++seen[static_cast<std::size_t>(translated->key)];
    }
    for (std::size_t i = 1; i < seen.size(); ++i)
        CHECK(seen[i] == 1);
}
