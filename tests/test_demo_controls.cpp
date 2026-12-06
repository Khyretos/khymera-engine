// The shared demo controls (khy/DemoControls.h, task 131): the layout Kees
// asked for, one press = one shot, the stick-click sprint, the audit that
// every demo's controls report runs.
#include "khy/DemoControls.h"
#include "khy/TouchControls.h"
#include "khy/modules/InputModule.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using khy::InputSource;
using khy::SourceKind;
namespace dc = khy::demo_controls;

class FakeState : public khy::InputState {
public:
    std::map<std::tuple<int, int>, float> values;
    void set(SourceKind k, int code, float v) { values[{ int(k), code }] = v; }
    float value(const InputSource& s, const std::vector<uint32_t>*) const override {
        auto it = values.find({ int(s.kind), s.code });
        if (it == values.end()) return 0.0f;
        if (s.half > 0) return std::max(0.0f, it->second);
        if (s.half < 0) return std::max(0.0f, -it->second);
        return it->second;
    }
};

struct Rig {
    khy::InputMap m;
    FakeState st;
    double t = 0.0;
    Rig() { dc::define(m); }
    void step(int frames = 1) {
        for (int i = 0; i < frames; ++i) {
            t += 1.0 / 60.0;
            m.update(st, t);
        }
    }
    void key(SDL_Scancode sc, bool down) { st.set(SourceKind::Key, sc, down ? 1.0f : 0.0f); }
    void pad(SDL_GamepadButton b, bool down) { st.set(SourceKind::GamepadButton, b, down ? 1.0f : 0.0f); }
    void axis(SDL_GamepadAxis a, float v) { st.set(SourceKind::GamepadAxis, a, v); }
    void mouse(int b, bool down) { st.set(SourceKind::MouseButton, b, down ? 1.0f : 0.0f); }
    // Pressed on the frame it goes down.
    bool pressesPad(SDL_GamepadButton b, const char* action) {
        pad(b, true);
        step();
        const bool p = m.pressed(action);
        pad(b, false);
        step();
        return p;
    }
    // A tap fires as the button comes back up.
    bool tapsPad(SDL_GamepadButton b, const char* action) {
        pad(b, true);
        step();
        const bool early = m.pressed(action);
        pad(b, false);
        step();
        return !early && m.pressed(action);
    }
    bool pressesKey(SDL_Scancode sc, const char* action) {
        key(sc, true);
        step();
        const bool p = m.pressed(action);
        key(sc, false);
        step();
        return p;
    }
};

TEST(DemoControls, TheSharedLayoutHasNoProblems) {
    Rig r;
    const std::vector<std::string> problems = dc::audit(r.m);
    for (const std::string& p : problems) ADD_FAILURE() << p;
}

TEST(DemoControls, DefiningTwiceAddsNothing) {
    Rig r;
    const size_t n = r.m.bindings().size();
    dc::define(r.m);
    EXPECT_EQ(r.m.bindings().size(), n);
}

// Kees 2026-11-13: "L2 to aim, R2 to shoot or do an action, just a camera with
// the right stick, maybe the D-pad to change inventory items".
TEST(DemoControls, ControllerIsTheStandardThirdPersonLayout) {
    Rig r;
    r.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f);
    r.step();
    EXPECT_TRUE(r.m.pressed("fire"));
    r.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.0f);
    r.axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1.0f);
    r.step();
    EXPECT_TRUE(r.m.held("aim"));
    EXPECT_FALSE(r.m.held("fire"));
    r.axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 0.0f);
    r.axis(SDL_GAMEPAD_AXIS_RIGHTX, 1.0f);
    r.step();
    EXPECT_GT(r.m.axis2("look.rate").x, 0.9f);
    EXPECT_LT(glm::length(r.m.axis2("move")), 0.01f);
    r.axis(SDL_GAMEPAD_AXIS_RIGHTX, 0.0f);
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, -1.0f); // stick pushed forward (SDL: up is negative)
    r.step();
    EXPECT_GT(r.m.axis2("move").y, 0.9f);
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, 0.0f);
    r.step();
    EXPECT_TRUE(r.pressesPad(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, dc::kItemNext));
    EXPECT_TRUE(r.pressesPad(SDL_GAMEPAD_BUTTON_DPAD_LEFT, dc::kItemPrev));
    EXPECT_TRUE(r.pressesPad(SDL_GAMEPAD_BUTTON_SOUTH, "jump"));
    EXPECT_TRUE(r.pressesPad(SDL_GAMEPAD_BUTTON_WEST, dc::kUse));
    EXPECT_TRUE(r.tapsPad(SDL_GAMEPAD_BUTTON_NORTH, "interact"));
    EXPECT_TRUE(r.pressesPad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, dc::kSceneNext));
    EXPECT_TRUE(r.tapsPad(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, dc::kScenePrev)); // a tap: held, LB is the tool wheel
}

TEST(DemoControls, KeyboardIsTheStandardLayout) {
    Rig r;
    r.mouse(SDL_BUTTON_LEFT, true);
    r.step();
    EXPECT_TRUE(r.m.pressed("fire"));
    r.mouse(SDL_BUTTON_LEFT, false);
    r.mouse(SDL_BUTTON_RIGHT, true);
    r.step();
    EXPECT_TRUE(r.m.held("aim"));
    r.mouse(SDL_BUTTON_RIGHT, false);
    r.step();
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_F, dc::kUse));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_E, "interact"));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_Q, dc::kItemNext));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_X, dc::kItemNext));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_Z, dc::kItemPrev));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_3, "item.3"));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_TAB, dc::kSceneNext));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_PAGEUP, dc::kScenePrev));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_R, dc::kReset));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_SPACE, "jump"));
}

// "you should be able to click to shoot, not let it shoot automatically":
// holding the button is one press, not a stream of them.
TEST(DemoControls, OnePressIsOneShot) {
    Rig r;
    int presses = 0;
    r.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1.0f);
    for (int i = 0; i < 60; ++i) {
        r.step();
        presses += r.m.pressed("fire") ? 1 : 0;
    }
    EXPECT_EQ(presses, 1);
    EXPECT_TRUE(r.m.held("fire")); // the jackhammer still knows it is held
    r.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 0.0f);
    r.step();
    r.mouse(SDL_BUTTON_LEFT, true);
    presses = 0;
    for (int i = 0; i < 60; ++i) {
        r.step();
        presses += r.m.pressed("fire") ? 1 : 0;
    }
    EXPECT_EQ(presses, 1);
}

// "sprinting by holding the thumbstick": a click of the left stick sprints
// while the stick is pushed, and ends by itself once it rests.
TEST(DemoControls, StickClickSprintEndsWhenTheStickRests) {
    Rig r;
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, -1.0f);
    r.step();
    r.pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    r.step();
    r.pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
    r.step(30);
    EXPECT_TRUE(r.m.held("sprint"));
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, 0.0f);
    r.step(30); // half a second at rest
    EXPECT_FALSE(r.m.held("sprint"));
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, -1.0f);
    r.step(10);
    EXPECT_FALSE(r.m.held("sprint")); // walking again, not sprinting: it needs a new click
}

// Clicked while standing still, then pushed: the sprint waits for the push
// (it used to end in the same frame, the stick having rested already).
TEST(DemoControls, StickClickAtRestSprintsOnceThePlayerMoves) {
    Rig r;
    r.step(60); // standing still a second
    r.pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, true);
    r.step();
    r.pad(SDL_GAMEPAD_BUTTON_LEFT_STICK, false);
    r.step(5);
    EXPECT_TRUE(r.m.held("sprint"));
    r.axis(SDL_GAMEPAD_AXIS_LEFTY, -0.5f);
    r.step(30);
    EXPECT_TRUE(r.m.held("sprint"));
}

TEST(DemoControls, ShiftSprintsWhileHeld) {
    Rig r;
    r.key(SDL_SCANCODE_LSHIFT, true);
    r.step(60); // standing still: Shift is still down, so still "sprint"
    EXPECT_TRUE(r.m.held("sprint"));
    r.key(SDL_SCANCODE_LSHIFT, false);
    r.step();
    EXPECT_FALSE(r.m.held("sprint"));
}

// Shift is held to sprint: Q and Tab still go forward while it is down
// (with Shift+Q as "previous" a sprinting player went back).
TEST(DemoControls, SprintingDoesNotTurnKeysAround) {
    Rig r;
    r.key(SDL_SCANCODE_LSHIFT, true);
    r.step();
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_Q, dc::kItemNext));
    EXPECT_TRUE(r.pressesKey(SDL_SCANCODE_TAB, dc::kSceneNext));
    EXPECT_TRUE(r.m.held("sprint"));
}

// Task 118: Q alone made the accessibility ping go off. Q is the next item now;
// Ctrl+Q pings.
TEST(DemoControls, QPicksTheNextItemAndCtrlQPings) {
    Rig r;
    r.key(SDL_SCANCODE_Q, true);
    r.step();
    EXPECT_TRUE(r.m.pressed(dc::kItemNext));
    EXPECT_FALSE(r.m.pressed("audio.ping"));
    r.key(SDL_SCANCODE_Q, false);
    r.step();
    r.key(SDL_SCANCODE_LCTRL, true);
    r.step();
    r.key(SDL_SCANCODE_Q, true);
    r.step();
    EXPECT_TRUE(r.m.pressed("audio.ping"));
    EXPECT_FALSE(r.m.pressed(dc::kItemNext));
}

// Y tapped is "interact"; held a second it starts the scene again.
// The hold does not interact first (it did: getting into the crane, a
// gust switched on, before every reset).
TEST(DemoControls, HoldYToStartAgain) {
    Rig r;
    EXPECT_TRUE(r.tapsPad(SDL_GAMEPAD_BUTTON_NORTH, "interact"));
    EXPECT_FALSE(r.m.held(dc::kReset));
    r.pad(SDL_GAMEPAD_BUTTON_NORTH, true);
    bool reset = false, interact = false;
    for (int i = 0; i < 30; ++i) {
        r.step();
        reset = reset || r.m.pressed(dc::kReset);
        interact = interact || r.m.pressed("interact");
    }
    EXPECT_FALSE(reset); // half a second: not yet
    for (int i = 0; i < 40; ++i) {
        r.step();
        reset = reset || r.m.pressed(dc::kReset);
        interact = interact || r.m.pressed("interact");
    }
    r.pad(SDL_GAMEPAD_BUTTON_NORTH, false);
    r.step(2);
    interact = interact || r.m.pressed("interact");
    EXPECT_TRUE(reset);
    EXPECT_FALSE(interact);
}

TEST(DemoControls, AuditFindsTwoActionsOnOneButton) {
    Rig r;
    r.m.defineAction({ "water.wave", "Make a wave", "Water" });
    r.m.addBinding(khy::InputModule::bind("water.wave", khy::InputModule::pad(SDL_GAMEPAD_BUTTON_SOUTH)));
    std::vector<std::string> p = dc::audit(r.m);
    ASSERT_EQ(p.size(), 1u);
    EXPECT_NE(p[0].find("water.wave"), std::string::npos);
    EXPECT_NE(p[0].find("jump"), std::string::npos);
    EXPECT_TRUE(dc::audit(r.m, { "water.wave|jump" }).empty());
    EXPECT_TRUE(dc::audit(r.m, { "jump|water.*" }).empty()); // a prefix pattern
    EXPECT_EQ(dc::audit(r.m, { "jump|fly.*" }).size(), 1u);
    // A hold on the same button clashes too (the press fires as it starts);
    // a tap is a different press.
    r.m.clearBindings("water.wave");
    r.m.addBinding(khy::InputModule::bind("water.wave", khy::InputModule::pad(SDL_GAMEPAD_BUTTON_SOUTH), khy::Trigger::Hold));
    EXPECT_EQ(dc::audit(r.m).size(), 1u);
    r.m.clearBindings("water.wave");
    r.m.addBinding(khy::InputModule::bind("water.wave", khy::InputModule::pad(SDL_GAMEPAD_BUTTON_SOUTH), khy::Trigger::Tap));
    EXPECT_TRUE(dc::audit(r.m).empty());
    // Menu-only actions ("ui") may share the d-pad with the game.
    r.m.defineAction({ "menu.up", "Up", "Menus", "ui" });
    r.m.addBinding(khy::InputModule::bind("menu.up", khy::InputModule::pad(SDL_GAMEPAD_BUTTON_DPAD_UP)));
    EXPECT_TRUE(dc::audit(r.m).empty());
}

// KHY_VIRTUAL_PAD_SCRIPT taps Y for kScriptTap seconds. Interact on Y is a tap (a hold of a second resets), so
// a scripted tap must still be one when the game runs at 10 frames a second (a scene loading, a busy PC).
TEST(DemoControls, ScriptedYTapInteractsOnSlowFrames) {
    for (double dt : { 1.0 / 60.0, 1.0 / 20.0, 1.0 / 10.0, 1.0 / 5.0 }) {
        Rig r;
        bool fired = false, released = false;
        double release = 0.0;
        for (int i = 0; i < 40; ++i) {
            // As InputModule::playPadScript: the press at the start of a frame, the release on the first frame at or after the hold.
            if (i == 0) {
                r.pad(SDL_GAMEPAD_BUTTON_NORTH, true);
                release = r.t + dt + khy::InputModule::kScriptTapSeconds;
            } else if (!released && r.t + dt >= release) {
                r.pad(SDL_GAMEPAD_BUTTON_NORTH, false);
                released = true;
            }
            r.t += dt;
            r.m.update(r.st, r.t);
            fired = fired || r.m.pressed("interact");
        }
        EXPECT_TRUE(fired) << "frame time " << dt;
    }
}

TEST(DemoControls, AuditFindsAChordOnTheSprintKey) {
    Rig r;
    r.m.defineAction({ "water.back", "Back", "Water" });
    khy::Binding b = khy::InputModule::bind("water.back", khy::InputModule::key(SDL_SCANCODE_TAB));
    b.modifiers.push_back(khy::InputModule::key(SDL_SCANCODE_LSHIFT));
    r.m.addBinding(b);
    const std::vector<std::string> p = dc::audit(r.m);
    ASSERT_EQ(p.size(), 1u);
    EXPECT_NE(p[0].find("sprint"), std::string::npos);
}

TEST(DemoControls, AuditFindsAStickUsedTwice) {
    Rig r;
    r.m.defineAction({ "drone.fly", "Fly", "Drone", "game", khy::ActionType::Axis2D });
    khy::Binding b = khy::InputModule::bind("drone.fly", khy::InputModule::padAxis(SDL_GAMEPAD_AXIS_LEFTY, -1), khy::Trigger::Continuous);
    r.m.addBinding(b);
    EXPECT_EQ(dc::audit(r.m).size(), 1u); // "move" has the whole left stick
}

TEST(DemoControls, AuditFindsAMissingBasic) {
    Rig r;
    r.m.clearBindings("fire");
    r.m.addBinding(khy::InputModule::bind("fire", khy::InputModule::pad(SDL_GAMEPAD_BUTTON_MISC1))); // a free button
    const std::vector<std::string> p = dc::audit(r.m);
    ASSERT_EQ(p.size(), 1u);
    EXPECT_NE(p[0].find("no keyboard or mouse"), std::string::npos);
    // A vehicle demo's own layout: only clashes count.
    EXPECT_TRUE(dc::audit(r.m, {}, /*basics=*/false).empty());
}

TEST(DemoControls, CycleWrapsAndNumbersPick) {
    EXPECT_EQ(dc::Cycle::step(0, 7, -1), 6);
    EXPECT_EQ(dc::Cycle::step(6, 7, 1), 0);
    EXPECT_EQ(dc::Cycle::step(9, 3, 0), 2); // out of range: clamped first
    EXPECT_EQ(dc::Cycle::step(0, 0, 1), 0);
    Rig r;
    r.key(SDL_SCANCODE_5, true);
    r.step();
    EXPECT_EQ(dc::Cycle::fromInput(r.m, 0, 7, false), 4);
    EXPECT_EQ(dc::Cycle::fromInput(r.m, 0, 3, false), 0); // there is no fifth
    EXPECT_EQ(dc::Cycle::fromInput(r.m, 1, 7, true), 1);  // numbers pick items, not scenes
    r.key(SDL_SCANCODE_5, false);
    r.pad(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
    r.step();
    EXPECT_EQ(dc::Cycle::fromInput(r.m, 6, 7, true), 0);
    EXPECT_EQ(dc::Cycle::fromInput(r.m, 2, 7, false), 2);
}

TEST(DemoControls, DescribeListsEveryBinding) {
    Rig r;
    const std::vector<std::string> lines = dc::describe(r.m);
    EXPECT_EQ(lines.size(), r.m.bindings().size());
    EXPECT_TRUE(std::any_of(lines.begin(), lines.end(), [](const std::string& l) { return l.rfind("use ", 0) == 0 && l.find("key F") != std::string::npos; }));
}

} // namespace

// A second commit after the player's own bindings were loaded (a demo's
// actions added after the engine's) keeps the first defaults: Reset goes
// back to the real defaults, not to what the player had changed.
TEST(DemoControls, ASecondCommitKeepsTheFirstDefaults) {
    khy::InputMap m;
    m.defineAction({ "jump", "Jump", "Move" });
    m.addBinding(khy::InputModule::bind("jump", khy::InputModule::key(SDL_SCANCODE_SPACE)));
    m.storeDefaults();
    m.clearBindings("jump"); // the player's file moved it
    m.addBinding(khy::InputModule::bind("jump", khy::InputModule::key(SDL_SCANCODE_J)));
    m.defineAction({ "wave", "Wave", "Water" });
    m.addBinding(khy::InputModule::bind("wave", khy::InputModule::key(SDL_SCANCODE_K)));
    m.storeNewDefaults();
    ASSERT_EQ(m.defaultsFor("jump").size(), 1u);
    EXPECT_EQ(m.defaultsFor("jump")[0].source.code, SDL_SCANCODE_SPACE);
    ASSERT_EQ(m.defaultsFor("wave").size(), 1u);
    m.restoreDefaults();
    ASSERT_EQ(m.bindingsFor("jump").size(), 1u);
    EXPECT_EQ(m.bindings()[m.bindingsFor("jump")[0]].source.code, SDL_SCANCODE_SPACE);
}

// ---- touch buttons (task 131b): a viewer demo shows only what does something

namespace {
std::vector<std::string> layoutButtons(const khy::InputMap& m, const std::vector<std::string>& buttons) {
    khy::TouchLayoutOptions o;
    o.buttons = buttons;
    o.maxButtons = buttons.empty() ? 0 : o.maxButtons;
    std::vector<std::string> out;
    for (const khy::TouchControl& c : khy::TouchControls::autoLayout(m, o))
        if (c.kind == khy::TouchControl::Kind::Button) out.push_back(c.action);
    return out;
}
} // namespace

TEST(DemoControls, TouchButtonsAreTheShownPromptsNotJumpAndCrouch) {
    Rig r;
    // A water-like viewer: fire, use, interact, reset, and a list of items.
    const auto b = dc::touchButtons(r.m, { "fire", dc::kUse, "interact", dc::kReset }, /*items=*/true, /*scenes=*/false);
    EXPECT_EQ(b, (std::vector<std::string>{ "fire", dc::kUse, "interact", dc::kItemNext, dc::kReset }));
    const auto shown = layoutButtons(r.m, b);
    EXPECT_EQ(shown, b);
    for (const char* idle : { "jump", "crouch", "aim", "sprint" })
        EXPECT_EQ(std::count(shown.begin(), shown.end(), std::string(idle)), 0) << idle << " is on screen but does nothing";
}

TEST(DemoControls, TheGuessShowsJumpSoViewersGiveTheirList) {
    // Why viewers need their own list: the guess takes every pad action,
    // jump and crouch too. An empty list with maxButtons 0 shows none.
    Rig r;
    std::vector<std::string> guessed;
    for (const khy::TouchControl& c : khy::TouchControls::autoLayout(r.m))
        if (c.kind == khy::TouchControl::Kind::Button) guessed.push_back(c.action);
    EXPECT_NE(std::find(guessed.begin(), guessed.end(), "jump"), guessed.end());
    EXPECT_TRUE(layoutButtons(r.m, {}).empty());
}

TEST(DemoControls, TouchButtonsKeepOrderOnceEachAndResetLast) {
    Rig r;
    const auto b = dc::touchButtons(r.m, { dc::kReset, "fire", "fire", "interact", dc::kSceneNext, "jump" }, false, false);
    EXPECT_EQ(b, (std::vector<std::string>{ "fire", "interact", "jump", dc::kSceneNext, dc::kReset }));
}

TEST(DemoControls, TouchButtonsSkipSticksMenusAndUnknownActions) {
    Rig r;
    // "move" is a stick, "look" the mouse, "pause.menu" a menu key, "nope" no action at all.
    const auto b = dc::touchButtons(r.m, { "move", "look", "look.rate", "nope", "fire" }, false, false);
    EXPECT_EQ(b, (std::vector<std::string>{ "fire" }));
}

TEST(DemoControls, TouchButtonsForAViewerWithNothingToPressAreNone) {
    Rig r;
    // A viewer on a phone (the animation tools): only "move" (the stick) and the camera.
    const auto b = dc::touchButtons(r.m, { "move" }, false, false);
    EXPECT_TRUE(b.empty());
    EXPECT_TRUE(layoutButtons(r.m, b).empty());
}

TEST(DemoControls, TouchButtonsEveryOneHasABinding) {
    Rig r;
    const auto b = dc::touchButtons(r.m, { "fire", dc::kUse, "interact", "jump", "aim", dc::kReset }, true, true);
    for (const std::string& a : b) EXPECT_FALSE(r.m.bindingsFor(a).empty()) << a;
}

// ---- touch labels (task 131c): a button says what the prompt says

TEST(DemoControls, TouchLabelsAreThePromptLabelsNotTheActionNames) {
    Rig r;
    // The dungeon's Lua prompts with the torch in hand: before 131c the
    // scene.next button read "Next scene" but switched the shadows.
    const std::vector<std::pair<std::string, std::string>> prompts = {
        { "interact", "light the brazier" }, { dc::kUse, "put the torch away" }, { "fire", "strike" },
        { dc::kSceneNext, "shadows: ray-traced" }, { dc::kReset, "start again" },
    };
    std::vector<std::string> actions;
    actions.reserve(prompts.size());
    for (const auto& p : prompts) actions.push_back(p.first);
    const auto buttons = dc::touchButtons(r.m, actions, false, false);
    const auto labels = dc::touchLabels(buttons, prompts);
    ASSERT_EQ(labels.size(), buttons.size());
    for (const auto& [action, label] : labels) {
        auto p = std::find_if(prompts.begin(), prompts.end(), [&](const auto& pr) { return pr.first == action; });
        ASSERT_NE(p, prompts.end()) << action;
        std::string want = p->second;
        want[0] = static_cast<char>(want[0] - 'a' + 'A');
        EXPECT_EQ(label, want) << action;
    }
    EXPECT_EQ(labels[3], (std::pair<std::string, std::string>{ dc::kSceneNext, "Shadows: ray-traced" }));
}

TEST(DemoControls, TouchLabelsNameTheItemListAndLeaveTheRestAlone) {
    // A character list with no prompt of its own (as the removed Synty demo had).
    const auto labels = dc::touchLabels({ "fire", dc::kUse, dc::kItemNext, dc::kReset },
                                        { { "fire", "ragdoll it" }, { dc::kUse, "throw through glass" }, { dc::kReset, "" } }, "Character");
    EXPECT_EQ(labels, (std::vector<std::pair<std::string, std::string>>{
                          { "fire", "Ragdoll it" }, { dc::kUse, "Throw through glass" }, { dc::kItemNext, "Next character" } }));
    // An all-capitals title stays as it is; no title, no words of ours.
    EXPECT_EQ(dc::touchLabels({ dc::kItemNext }, {}, "LOD")[0].second, "Next LOD");
    EXPECT_TRUE(dc::touchLabels({ dc::kItemNext, "jump" }, {}).empty());
    // With the next item's name, the button says what it picks (the water
    // demo's list is called "Water": "Next water" said nothing).
    EXPECT_EQ(dc::touchLabels({ dc::kItemNext }, {}, "Water", "Particles")[0].second, "Next: Particles");
    // The first shown prompt for an action wins.
    EXPECT_EQ(dc::touchLabels({ "fire" }, { { "fire", "throw" }, { "fire", "shoot" } })[0].second, "Throw");
}

TEST(DemoControls, TouchLabelsReachTheLaidOutButtons) {
    Rig r;
    const auto buttons = dc::touchButtons(r.m, { "interact", dc::kSceneNext }, false, false);
    khy::TouchControls t;
    t.setButtonLabels(dc::touchLabels(buttons, { { "interact", "take the torch" }, { dc::kSceneNext, "shadows: off" } }));
    khy::TouchLayoutOptions o;
    o.buttons = buttons;
    t.setDefaults(khy::TouchControls::autoLayout(r.m, o)); // a layout made after the labels gets them too
    std::vector<std::pair<std::string, std::string>> shown;
    for (const khy::TouchControl& c : t.layout())
        if (c.kind == khy::TouchControl::Kind::Button) shown.emplace_back(c.action, c.label);
    EXPECT_EQ(shown, (std::vector<std::pair<std::string, std::string>>{ { "interact", "Take the torch" }, { dc::kSceneNext, "Shadows: off" } }));
}
