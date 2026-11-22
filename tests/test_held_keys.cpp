#include "kke/HeldKeys.h"

#include <SDL3/SDL.h>

#include <gtest/gtest.h>

namespace {

SDL_Event key(bool down, SDL_Scancode sc, bool repeat = false) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.scancode = sc;
    e.key.down = down;
    e.key.repeat = repeat;
    return e;
}

} // namespace

// Tape-played keys (pushed events) never reach SDL_GetKeyboardState: the events alone must say what is held.
TEST(HeldKeys, AKeyIsHeldFromItsDownToItsUp) {
    kke::HeldKeys k;
    EXPECT_FALSE(k.held(SDL_SCANCODE_W));
    k.onEvent(key(true, SDL_SCANCODE_W));
    k.onEvent(key(true, SDL_SCANCODE_LSHIFT));
    EXPECT_TRUE(k.held(SDL_SCANCODE_W));
    EXPECT_TRUE(k.held(SDL_SCANCODE_LSHIFT));
    EXPECT_FALSE(k.held(SDL_SCANCODE_S));
    k.onEvent(key(true, SDL_SCANCODE_W, true)); // a repeat changes nothing
    EXPECT_TRUE(k.held(SDL_SCANCODE_W));
    k.onEvent(key(false, SDL_SCANCODE_W));
    EXPECT_FALSE(k.held(SDL_SCANCODE_W));
    EXPECT_TRUE(k.held(SDL_SCANCODE_LSHIFT));
}

TEST(HeldKeys, LosingFocusLetsGoOfEverythingAndOddCodesAreIgnored) {
    kke::HeldKeys k;
    k.onEvent(key(true, SDL_SCANCODE_A));
    k.onEvent(key(true, SDL_SCANCODE_UNKNOWN));
    k.onEvent(key(true, static_cast<SDL_Scancode>(SDL_SCANCODE_COUNT + 5)));
    EXPECT_FALSE(k.held(SDL_SCANCODE_UNKNOWN));
    EXPECT_FALSE(k.held(static_cast<SDL_Scancode>(SDL_SCANCODE_COUNT + 5)));
    SDL_Event lost;
    SDL_zero(lost);
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    k.onEvent(lost);
    EXPECT_FALSE(k.held(SDL_SCANCODE_A));
}
