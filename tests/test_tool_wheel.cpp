// The tool wheel (task 220, khy/ToolWheel.h) and its buttons in the shared demo layout (khy/DemoControls.h).
#include "khy/DemoControls.h"
#include "khy/ToolWheel.h"
#include "khy/modules/InputModule.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <tuple>

namespace {

TEST(ToolWheel, TheMousePointsAtAToolAndLettingGoTakesIt) {
    khy::ToolWheel w;
    w.open(8, 2);
    EXPECT_EQ(w.point(glm::vec2(0.0f), glm::vec2(0.0f)), -1) << "opened: nothing pointed at yet";
    EXPECT_EQ(w.point(glm::vec2(0.0f, -10.0f), glm::vec2(0.0f)), -1) << "a nudge stays in the middle";
    EXPECT_EQ(w.point(glm::vec2(0.0f, -60.0f), glm::vec2(0.0f)), 0) << "up: item 0";
    EXPECT_EQ(w.point(glm::vec2(500.0f, 70.0f), glm::vec2(0.0f)), 2) << "right: item 2 of 8 (clockwise)";
    EXPECT_LE(glm::length(w.pointer()), w.reach + 1e-3f) << "the pointer stops at the ring";
    EXPECT_EQ(w.close(), 2);
    EXPECT_FALSE(w.isOpen());
}

TEST(ToolWheel, BackToTheMiddleIsNeverMind) {
    khy::ToolWheel w;
    w.open(6, 4);
    w.point(glm::vec2(0.0f, 100.0f), glm::vec2(0.0f));
    EXPECT_EQ(w.pointed(), 3) << "down: item 3 of 6";
    w.point(glm::vec2(0.0f, -100.0f), glm::vec2(0.0f));
    EXPECT_EQ(w.pointed(), -1);
    EXPECT_EQ(w.close(), 4) << "keeps the tool it opened on";
}

TEST(ToolWheel, AFlickedStickKeepsItsPickWhenLetGo) {
    khy::ToolWheel w;
    w.open(4, 0);
    EXPECT_EQ(w.point(glm::vec2(0.0f), glm::vec2(-1.0f, 0.0f)), 3) << "left: item 3 of 4";
    EXPECT_EQ(w.point(glm::vec2(0.0f), glm::vec2(0.0f)), 3) << "stick back in the middle";
    EXPECT_EQ(w.close(), 3);
}

namespace dc = khy::demo_controls;

class FakeState : public khy::InputState {
public:
    std::map<std::tuple<int, int>, float> values;
    void set(khy::SourceKind k, int code, float v) { values[{ int(k), code }] = v; }
    float value(const khy::InputSource& s, const std::vector<uint32_t>*) const override {
        auto it = values.find({ int(s.kind), s.code });
        if (it == values.end()) return 0.0f;
        if (s.half > 0) return std::max(0.0f, it->second);
        if (s.half < 0) return std::max(0.0f, -it->second);
        return it->second;
    }
};

// Kees 2026-11-21: "hold a button (pad shoulder, or a key)". LB held opens the wheel; a quick LB is still the scene
// before; T held opens it on a keyboard.
TEST(ToolWheel, HoldingLBOrGOpensItAndATapOfLBStillChangesTheScene) {
    khy::InputMap m;
    FakeState st;
    double t = 0.0;
    dc::define(m);
    auto step = [&](int n) {
        for (int i = 0; i < n; ++i) {
            t += 1.0 / 60.0;
            m.update(st, t);
        }
    };
    st.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 1.0f);
    step(6);
    EXPECT_FALSE(m.held(dc::kWheel)) << "not before 0.3 s";
    EXPECT_FALSE(m.pressed(dc::kScenePrev));
    step(20);
    EXPECT_TRUE(m.held(dc::kWheel));
    st.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0.0f);
    step(1);
    EXPECT_FALSE(m.held(dc::kWheel));
    EXPECT_FALSE(m.pressed(dc::kScenePrev)) << "a hold is no scene change";
    st.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 1.0f);
    step(5);
    st.set(khy::SourceKind::GamepadButton, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 0.0f);
    step(1);
    EXPECT_TRUE(m.pressed(dc::kScenePrev)) << "a tap is";
    st.set(khy::SourceKind::Key, SDL_SCANCODE_G, 1.0f);
    step(1);
    EXPECT_TRUE(m.held(dc::kWheel));
    st.set(khy::SourceKind::Key, SDL_SCANCODE_G, 0.0f);
    step(1);
    // The pointing actions only while it is open: their context is switched by DemoControlsModule.
    m.setContextEnabled(dc::kWheelContext, true);
    st.set(khy::SourceKind::GamepadAxis, SDL_GAMEPAD_AXIS_RIGHTX, 1.0f);
    step(1);
    EXPECT_GT(m.axis2(dc::kWheelStick).x, 0.9f);
    m.setContextEnabled(dc::kWheelContext, false);
    step(1);
    EXPECT_EQ(m.axis2(dc::kWheelStick).x, 0.0f);
    EXPECT_TRUE(dc::audit(m).empty()) << (dc::audit(m).empty() ? "" : dc::audit(m).front());
}

} // namespace

TEST(ToolWheel, LabelsOnTheRingNeverOverlap) {
    // Task 220: 9 tools 130 wide at a fixed 150 put "Grenade" on ".50 rifle".
    for (int n = 2; n <= 16; ++n) {
        const float r = khy::ToolWheel::ringRadius(n, 130.0f, 150.0f);
        EXPECT_GE(r, 150.0f);
        khy::ToolWheel w;
        w.open(n, 0);
        for (int i = 0; i < n; ++i) {
            const glm::vec2 a = w.itemOffset(i, r), b = w.itemOffset((i + 1) % n, r);
            EXPECT_GE(glm::length(a - b), 130.0f) << n << " tools, " << i;
        }
    }
}
