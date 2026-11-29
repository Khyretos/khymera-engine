#include "khy/HeldKeys.h"

#include <gtest/gtest.h>

namespace {

khy::InputEvent key(bool down, khy::Key k, bool repeat = false) {
    khy::InputEvent e;
    e.type = down ? khy::EventType::KeyDown : khy::EventType::KeyUp;
    e.key = k;
    e.repeat = repeat;
    return e;
}

} // namespace

// Tape-played keys (pushed events) never reach the keyboard's own state: the events alone must say what is held.
TEST(HeldKeys, AKeyIsHeldFromItsDownToItsUp) {
    khy::HeldKeys k;
    EXPECT_FALSE(k.held(khy::Key::W));
    k.onEvent(key(true, khy::Key::W));
    k.onEvent(key(true, khy::Key::LeftShift));
    EXPECT_TRUE(k.held(khy::Key::W));
    EXPECT_TRUE(k.held(khy::Key::LeftShift));
    EXPECT_FALSE(k.held(khy::Key::S));
    k.onEvent(key(true, khy::Key::W, true)); // a repeat changes nothing
    EXPECT_TRUE(k.held(khy::Key::W));
    k.onEvent(key(false, khy::Key::W));
    EXPECT_FALSE(k.held(khy::Key::W));
    EXPECT_TRUE(k.held(khy::Key::LeftShift));
}

TEST(HeldKeys, LosingFocusLetsGoOfEverythingAndOddCodesAreIgnored) {
    khy::HeldKeys k;
    k.onEvent(key(true, khy::Key::A));
    k.onEvent(key(true, khy::Key::Unknown));
    k.onEvent(key(true, static_cast<khy::Key>(517)));
    EXPECT_FALSE(k.held(khy::Key::Unknown));
    EXPECT_FALSE(k.held(517));
    khy::InputEvent lost;
    lost.type = khy::EventType::WindowFocusLost;
    k.onEvent(lost);
    EXPECT_FALSE(k.held(khy::Key::A));
}
