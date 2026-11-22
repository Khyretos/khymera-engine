// toInputEvent (backends/sdl/InputEvent.cpp): what the UI hears through Module::onInput since onRawEvent went (task 221).
// The game UI needs the word being composed, the lock keys and a window that moved, besides keys, mouse and touch.
#include "kke/InputEvent.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

using kke::EventType;
using kke::InputEvent;
using kke::Mod;

TEST(InputEventMap, TextEditingKeepsTheCompositionAndCursor) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_TEXT_EDITING;
    e.edit.text = "\xE3\x81\x8B"; // "ka" in hiragana
    e.edit.start = 1;
    e.edit.length = 0;
    InputEvent in;
    ASSERT_TRUE(kke::toInputEvent(e, in));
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
    ASSERT_TRUE(kke::toInputEvent(e, in));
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
    ASSERT_TRUE(kke::toInputEvent(e, in));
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
    ASSERT_TRUE(kke::toInputEvent(e, in));
    EXPECT_EQ(in.type, EventType::TouchUp);
    EXPECT_EQ(in.finger, 7u);
    EXPECT_FLOAT_EQ(in.x, 0.25f); // 0..1 of the window, what UiModule's on-screen buttons read
}
