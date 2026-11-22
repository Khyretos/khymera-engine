#include "kke/HeldKeys.h"

#include <gtest/gtest.h>

namespace {

kke::InputEvent key(bool down, kke::Key k, bool repeat = false) {
    kke::InputEvent e;
    e.type = down ? kke::EventType::KeyDown : kke::EventType::KeyUp;
    e.key = k;
    e.repeat = repeat;
    return e;
}

} // namespace

// Tape-played keys (pushed events) never reach the keyboard's own state: the events alone must say what is held.
TEST(HeldKeys, AKeyIsHeldFromItsDownToItsUp) {
    kke::HeldKeys k;
    EXPECT_FALSE(k.held(kke::Key::W));
    k.onEvent(key(true, kke::Key::W));
    k.onEvent(key(true, kke::Key::LeftShift));
    EXPECT_TRUE(k.held(kke::Key::W));
    EXPECT_TRUE(k.held(kke::Key::LeftShift));
    EXPECT_FALSE(k.held(kke::Key::S));
    k.onEvent(key(true, kke::Key::W, true)); // a repeat changes nothing
    EXPECT_TRUE(k.held(kke::Key::W));
    k.onEvent(key(false, kke::Key::W));
    EXPECT_FALSE(k.held(kke::Key::W));
    EXPECT_TRUE(k.held(kke::Key::LeftShift));
}

TEST(HeldKeys, LosingFocusLetsGoOfEverythingAndOddCodesAreIgnored) {
    kke::HeldKeys k;
    k.onEvent(key(true, kke::Key::A));
    k.onEvent(key(true, kke::Key::Unknown));
    k.onEvent(key(true, static_cast<kke::Key>(517)));
    EXPECT_FALSE(k.held(kke::Key::Unknown));
    EXPECT_FALSE(k.held(517));
    kke::InputEvent lost;
    lost.type = kke::EventType::WindowFocusLost;
    k.onEvent(lost);
    EXPECT_FALSE(k.held(kke::Key::A));
}
