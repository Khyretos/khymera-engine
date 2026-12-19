// toInputEvent (backends/sdl/InputEvent.cpp): what the UI hears through Module::onInput since onRawEvent went (task 221).
// The game UI needs the word being composed, the lock keys and a window that moved, besides keys, mouse and touch.
#include "khy/InputEvent.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

using khy::EventType;
using khy::InputEvent;
using khy::Mod;

TEST(InputEventMap, TextEditingKeepsTheCompositionAndCursor) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_TEXT_EDITING;
    e.edit.text = "\xE3\x81\x8B"; // "ka" in hiragana
    e.edit.start = 1;
    e.edit.length = 0;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, EventType::TextEditing);
    EXPECT_EQ(in.text, "\xE3\x81\x8B");
    EXPECT_EQ(in.editStart, 1);
    EXPECT_EQ(in.editLength, 0);
}

TEST(InputEventMap, LockKeysAreModifiers) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_A;
    e.key.mod = SDL_KMOD_CAPS | SDL_KMOD_NUM | SDL_KMOD_LCTRL;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_TRUE(in.mods & Mod::CapsLock);
    EXPECT_TRUE(in.mods & Mod::NumLock);
    EXPECT_TRUE(in.mods & Mod::Ctrl);
    EXPECT_FALSE(in.mods & Mod::Shift);
}

TEST(InputEventMap, AMovedWindowIsHeard) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_MOVED;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, EventType::WindowMoved);
}

TEST(InputEventMap, ACancelledTouchEndsLikeALift) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_FINGER_CANCELED;
    e.tfinger.fingerID = 7;
    e.tfinger.x = 0.25f;
    e.tfinger.y = 0.75f;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, EventType::TouchUp);
    EXPECT_EQ(in.finger, 7u);
    EXPECT_FLOAT_EQ(in.x, 0.25f); // 0..1 of the window, what UiModule's on-screen buttons read
}

// What a UI module hears for a click and a key (Application hands the mapped InputEvent to Module::onInput; 35cc4038 once
// left the UI deaf because its raw hook went; this is the part of that path a test can reach without a GPU).
TEST(InputEventMap, AClickKeepsItsButtonPositionAndClicks) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.down = true;
    e.button.clicks = 2;
    e.button.x = 10.0f;
    e.button.y = 20.0f;
    khy::InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, khy::EventType::MouseDown);
    EXPECT_EQ(in.button, khy::MouseButton::Left);
    EXPECT_EQ(in.clicks, 2);
    EXPECT_FLOAT_EQ(in.x, 10.0f);
    EXPECT_FLOAT_EQ(in.y, 20.0f);
}

TEST(InputEventMap, AKeyPressKeepsItsKeyAndRepeat) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_SPACE;
    e.key.down = true;
    e.key.repeat = true;
    khy::InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, khy::EventType::KeyDown);
    EXPECT_EQ(in.key, khy::Key::Space);
    EXPECT_TRUE(in.repeat);
}

// Kees's Hyprland turns Num Lock on at login (numlock_by_default) and his keyboard has no key to turn it off:
// W, E and the other plain tool keys must still work, so shortcuts look only at Shift, Ctrl, Alt and Super.
TEST(InputEventMap, LockKeysAreNotHeldModifiers) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_W;
    e.key.mod = SDL_KMOD_NUM | SDL_KMOD_CAPS;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_NE(in.mods, 0); // the lock state still reaches text input
    EXPECT_EQ(khy::heldMods(in.mods), 0);
    e.key.mod = SDL_KMOD_NUM | SDL_KMOD_LCTRL;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(khy::heldMods(in.mods), static_cast<uint16_t>(Mod::Ctrl));
}

// G640: a window's close button is a WindowClosed event (Application keeps the ones of extra windows only), and an
// event made from SDL alone says window 0: which window it came from is Window::windowOf's to say.
TEST(InputEventMap, CloseButtonIsWindowClosed) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    InputEvent in;
    ASSERT_TRUE(khy::toInputEvent(e, in));
    EXPECT_EQ(in.type, khy::EventType::WindowClosed);
    EXPECT_EQ(in.window, 0);
}
