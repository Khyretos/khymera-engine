// Controllers a browser hands over without its standard layout (WebPads.h, docs/INPUT.md "Controllers in a
// browser"): each raw layout, played on one of SDL's virtual joysticks of the same shape, lands on the right gamepad
// buttons and axes.
#include "backends/sdl/WebPads.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <string>

namespace {

struct RawPad {
    SDL_JoystickID id = 0;
    SDL_Gamepad* pad = nullptr;
    SDL_Joystick* raw = nullptr;
    RawPad(unsigned vendor, int buttons, int axes, int hats) {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        EXPECT_TRUE(SDL_InitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD)) << SDL_GetError();
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_UNKNOWN;
        desc.vendor_id = static_cast<Uint16>(vendor);
        desc.product_id = static_cast<Uint16>(buttons * 256 + axes); // a different GUID for each shape
        desc.nbuttons = static_cast<Uint16>(buttons);
        desc.naxes = static_cast<Uint16>(axes);
        desc.nhats = static_cast<Uint16>(hats);
        desc.name = "raw browser pad";
        id = SDL_AttachVirtualJoystick(&desc);
        EXPECT_NE(id, 0u) << SDL_GetError();
        char guid[33] = {};
        SDL_GUIDToString(SDL_GetJoystickGUIDForID(id), guid, sizeof guid);
        const std::string mapping = std::string(guid) + ",raw browser pad," + khy::webpads::fallbackMapping({ vendor, buttons, axes, hats });
        EXPECT_GE(SDL_AddGamepadMapping(mapping.c_str()), 0) << SDL_GetError() << " " << mapping;
        pad = SDL_OpenGamepad(id);
        EXPECT_NE(pad, nullptr) << SDL_GetError();
        if (pad) raw = SDL_GetGamepadJoystick(pad);
    }
    ~RawPad() {
        if (pad) SDL_CloseGamepad(pad);
        if (id) SDL_DetachVirtualJoystick(id);
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD);
    }
    // Presses one raw button alone and says which gamepad button went down.
    int press(int button) {
        SDL_SetJoystickVirtualButton(raw, button, true);
        SDL_UpdateJoysticks();
        int found = -1;
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(b))) found = b;
        SDL_SetJoystickVirtualButton(raw, button, false);
        SDL_UpdateJoysticks();
        return found;
    }
    int axis(int raw_axis, float v, SDL_GamepadAxis out) {
        SDL_SetJoystickVirtualAxis(raw, raw_axis, static_cast<Sint16>(v * 32767.0f));
        SDL_UpdateJoysticks();
        return SDL_GetGamepadAxis(pad, out);
    }
    bool hat(Uint8 value, SDL_GamepadButton out) {
        SDL_SetJoystickVirtualHat(raw, 0, value);
        SDL_UpdateJoysticks();
        const bool down = SDL_GetGamepadButton(pad, out);
        SDL_SetJoystickVirtualHat(raw, 0, SDL_HAT_CENTERED);
        SDL_UpdateJoysticks();
        return down;
    }
};

} // namespace

// 8BitDo in D-input mode on a Windows browser: the Android order, the d-pad on a hat, the right stick on the third and
// sixth axis.
TEST(WebPads, EightBitDoDInputOnWindows) {
    RawPad p(0x2dc8, 16, 10, 1);
    ASSERT_NE(p.pad, nullptr);
    EXPECT_EQ(p.press(0), SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(p.press(1), SDL_GAMEPAD_BUTTON_EAST);
    EXPECT_EQ(p.press(3), SDL_GAMEPAD_BUTTON_WEST);
    EXPECT_EQ(p.press(4), SDL_GAMEPAD_BUTTON_NORTH);
    EXPECT_EQ(p.press(6), SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    EXPECT_EQ(p.press(7), SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    EXPECT_EQ(p.press(10), SDL_GAMEPAD_BUTTON_BACK);
    EXPECT_EQ(p.press(11), SDL_GAMEPAD_BUTTON_START);
    EXPECT_EQ(p.press(13), SDL_GAMEPAD_BUTTON_LEFT_STICK);
    SDL_SetJoystickVirtualButton(p.raw, 8, true);
    SDL_UpdateJoysticks();
    EXPECT_GT(SDL_GetGamepadAxis(p.pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 30000);
    EXPECT_GT(p.axis(0, 1.0f, SDL_GAMEPAD_AXIS_LEFTX), 30000);
    EXPECT_LT(p.axis(1, -1.0f, SDL_GAMEPAD_AXIS_LEFTY), -30000);
    EXPECT_GT(p.axis(2, 1.0f, SDL_GAMEPAD_AXIS_RIGHTX), 30000);
    EXPECT_GT(p.axis(5, 1.0f, SDL_GAMEPAD_AXIS_RIGHTY), 30000);
    EXPECT_TRUE(p.hat(SDL_HAT_UP, SDL_GAMEPAD_BUTTON_DPAD_UP));
    EXPECT_TRUE(p.hat(SDL_HAT_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
}

// The same order on a Linux browser: no hat, the d-pad on the seventh and eighth axis, the right stick on the third and
// fourth.
TEST(WebPads, AndroidOrderWithTheDpadOnAxes) {
    RawPad p(0x2dc8, 15, 8, 0);
    ASSERT_NE(p.pad, nullptr);
    EXPECT_EQ(p.press(0), SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(p.press(11), SDL_GAMEPAD_BUTTON_START);
    EXPECT_GT(p.axis(3, 1.0f, SDL_GAMEPAD_AXIS_RIGHTY), 30000);
    p.axis(6, -1.0f, SDL_GAMEPAD_AXIS_LEFTX);
    EXPECT_TRUE(SDL_GetGamepadButton(p.pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
    p.axis(6, 0.0f, SDL_GAMEPAD_AXIS_LEFTX);
    p.axis(7, 1.0f, SDL_GAMEPAD_AXIS_LEFTX);
    EXPECT_TRUE(SDL_GetGamepadButton(p.pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN));
}

// A raw PlayStation pad on Windows: square, cross, circle, triangle.
TEST(WebPads, RawPlayStationOnWindows) {
    RawPad p(0x054c, 14, 10, 1);
    ASSERT_NE(p.pad, nullptr);
    EXPECT_EQ(p.press(0), SDL_GAMEPAD_BUTTON_WEST);
    EXPECT_EQ(p.press(1), SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(p.press(2), SDL_GAMEPAD_BUTTON_EAST);
    EXPECT_EQ(p.press(3), SDL_GAMEPAD_BUTTON_NORTH);
    EXPECT_EQ(p.press(9), SDL_GAMEPAD_BUTTON_START);
    EXPECT_EQ(p.press(13), SDL_GAMEPAD_BUTTON_TOUCHPAD);
    EXPECT_GT(p.axis(5, 1.0f, SDL_GAMEPAD_AXIS_RIGHTY), 30000);
}

// Eight axes and eleven buttons: Linux's Xbox order, the triggers as axes resting at -1.
TEST(WebPads, XboxOrderOnLinux) {
    RawPad p(0x045e, 11, 8, 0);
    ASSERT_NE(p.pad, nullptr);
    EXPECT_EQ(p.press(2), SDL_GAMEPAD_BUTTON_WEST);
    EXPECT_EQ(p.press(7), SDL_GAMEPAD_BUTTON_START);
    EXPECT_LT(p.axis(2, -1.0f, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 800);
    EXPECT_GT(p.axis(2, 1.0f, SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 30000);
    EXPECT_GT(p.axis(3, 1.0f, SDL_GAMEPAD_AXIS_RIGHTX), 30000);
}

// The old twelve button DirectInput order.
TEST(WebPads, TwelveButtonDirectInput) {
    RawPad p(0x0810, 12, 10, 1);
    ASSERT_NE(p.pad, nullptr);
    EXPECT_EQ(p.press(2), SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(p.press(1), SDL_GAMEPAD_BUTTON_EAST);
    EXPECT_EQ(p.press(9), SDL_GAMEPAD_BUTTON_START);
    EXPECT_TRUE(p.hat(SDL_HAT_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
}
