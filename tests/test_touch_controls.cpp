#include "khy/TouchControls.h"

#include "khy/InputMap.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace {

using khy::InputSource;
using khy::SourceKind;
using khy::TouchControl;
using khy::TouchControls;

class NoInput : public khy::InputState {
public:
    float value(const InputSource&, const std::vector<uint32_t>*) const override { return 0.0f; }
};

khy::Binding bind(const std::string& action, InputSource s, khy::Trigger t = khy::Trigger::Press) {
    khy::Binding b;
    b.action = action;
    b.source = s;
    b.trigger = t;
    return b;
}
InputSource pad(int button) { return { SourceKind::GamepadButton, 0, button, 0 }; }
InputSource axis(int a, int8_t half = 0) { return { SourceKind::GamepadAxis, 0, a, half }; }
InputSource key(int code) { return { SourceKind::Key, 0, code, 0 }; }

// A small third-person game: move on the left stick, look.rate on the
// right, jump on A, fire on RT, crouch toggled on B, a debug key, a menu
// action on Start.
khy::InputMap characterMap() {
    khy::InputMap m;
    m.defineAction({ "move", "Move", "Movement", "game", khy::ActionType::Axis2D });
    m.defineAction({ "look.rate", "Look", "Movement", "game", khy::ActionType::Axis2D, false });
    m.defineAction({ "jump", "Jump", "Movement" });
    m.defineAction({ "fire", "Fire", "Combat" });
    m.defineAction({ "crouch", "Crouch", "Movement" });
    m.defineAction({ "panels", "Developer panels", "Debug" });
    m.defineAction({ "menu", "Menu", "Race" });
    m.defineAction({ "throttle", "Throttle", "Driving", "game", khy::ActionType::Axis1D });
    m.defineAction({ "ui.accept", "Accept", "Menus", "ui" });
    khy::Binding mv = bind("move", axis(0), khy::Trigger::Continuous);
    mv.sourceY = axis(1);
    mv.invert = true;
    m.addBinding(mv);
    khy::Binding look = bind("look.rate", axis(2), khy::Trigger::Continuous);
    look.sourceY = axis(3);
    m.addBinding(look);
    m.addBinding(bind("jump", pad(0)));
    m.addBinding(bind("fire", axis(5, 1), khy::Trigger::Continuous));
    m.addBinding(bind("crouch", pad(1), khy::Trigger::Toggle));
    m.addBinding(bind("panels", key(58)));
    m.addBinding(bind("menu", pad(6)));
    m.addBinding(bind("throttle", axis(4, 1), khy::Trigger::Continuous));
    m.addBinding(bind("ui.accept", pad(0)));
    return m;
}

const TouchControl* find(const std::vector<TouchControl>& l, TouchControl::Kind kind, const std::string& action = {}) {
    for (const TouchControl& c : l)
        if (c.kind == kind && (action.empty() || c.action == action)) return &c;
    return nullptr;
}

int indexOf(const TouchControls& t, TouchControl::Kind kind, const std::string& action = {}) {
    for (size_t i = 0; i < t.layout().size(); ++i)
        if (t.layout()[i].kind == kind && (action.empty() || t.layout()[i].action == action)) return static_cast<int>(i);
    return -1;
}

struct Rig {
    khy::InputMap map = characterMap();
    TouchControls touch;
    NoInput none;
    double t = 0.0;
    Rig() {
        touch.setDefaults(TouchControls::autoLayout(map));
        touch.setScreen({ 1920.0f, 1080.0f }, { 0.0f, 0.0f, 1920.0f, 1080.0f });
    }
    void step(float dt = 1.0f / 60.0f) {
        touch.apply(map, dt);
        t += static_cast<double>(dt);
        map.update(none, t);
    }
    glm::vec2 at(TouchControl::Kind kind, const std::string& action = {}) const {
        return touch.centre(touch.layout()[static_cast<size_t>(indexOf(touch, kind, action))]);
    }
};

} // namespace

TEST(TouchControls, GuessesALayoutFromWhatAControllerPlayerPresses) {
    const khy::InputMap m = characterMap();
    const std::vector<TouchControl> l = TouchControls::autoLayout(m);
    ASSERT_NE(find(l, TouchControl::Kind::Stick), nullptr);
    EXPECT_EQ(find(l, TouchControl::Kind::Stick)->stick, 0);
    ASSERT_NE(find(l, TouchControl::Kind::Look), nullptr);
    EXPECT_EQ(find(l, TouchControl::Kind::Look)->action, "look.rate");
    EXPECT_NE(find(l, TouchControl::Kind::Pause), nullptr);
    // A first, then B, then the triggers; never debug keys, Start or menu actions.
    std::vector<std::string> buttons;
    for (const TouchControl& c : l)
        if (c.kind == TouchControl::Kind::Button) buttons.push_back(c.action);
    EXPECT_EQ(buttons, (std::vector<std::string>{ "jump", "crouch", "fire", "throttle" }));
    EXPECT_TRUE(find(l, TouchControl::Kind::Button, "crouch")->latch); // toggled on a pad: a tap latches
    EXPECT_FALSE(find(l, TouchControl::Kind::Button, "jump")->latch);
    // The game's own list wins; a right stick instead of the look drag.
    khy::TouchLayoutOptions o;
    o.buttons = { "fire" };
    o.look = khy::TouchLayoutOptions::Look::Stick;
    const std::vector<TouchControl> l2 = TouchControls::autoLayout(m, o);
    EXPECT_EQ(find(l2, TouchControl::Kind::Look), nullptr);
    int sticks = 0, buttons2 = 0;
    for (const TouchControl& c : l2) {
        sticks += c.kind == TouchControl::Kind::Stick;
        buttons2 += c.kind == TouchControl::Kind::Button;
    }
    EXPECT_EQ(sticks, 2);
    EXPECT_EQ(buttons2, 1);
}

TEST(TouchControls, ButtonActionsSkipMenusAndSticks) {
    const std::vector<std::string> a = TouchControls::buttonActions(characterMap());
    EXPECT_EQ(a, (std::vector<std::string>{ "jump", "fire", "crouch", "menu", "throttle" }));
}

TEST(TouchControls, NoButtonsForTheDroneCameraWhichHidesThemWhileItFlies) {
    khy::InputMap map = characterMap();
    map.defineAction({ "drone.exit", "Leave the drone", "Drone", "drone" });
    map.addBinding(bind("drone.exit", pad(0)));
    for (const std::string& action : TouchControls::buttonActions(map)) EXPECT_NE(action, "drone.exit");
    EXPECT_EQ(find(TouchControls::autoLayout(map), TouchControl::Kind::Button, "drone.exit"), nullptr);
}

TEST(TouchControls, SaysHowFarDownATopCornersButtonsReach) {
    Rig r;
    const float right = r.touch.topCornerBottom(true); // the pause button at least
    EXPECT_GT(right, 0.0f);
    EXPECT_LT(right, 0.35f);
    EXPECT_FLOAT_EQ(r.touch.topCornerBottom(false), 0.0f); // nothing top left: the game's own panels live there
}

TEST(TouchControls, ControlsStayWholeOnAnyScreenShape) {
    Rig r;
    for (glm::vec2 size : { glm::vec2(1920, 1080), glm::vec2(1080, 2400), glm::vec2(800, 800) }) {
        r.touch.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
        for (const TouchControl& c : r.touch.layout()) {
            if (c.kind == TouchControl::Kind::Look) continue;
            const glm::vec2 p = r.touch.centre(c);
            const float rad = r.touch.radius(c);
            EXPECT_GE(p.x - rad, -0.01f);
            EXPECT_GE(p.y - rad, -0.01f);
            EXPECT_LE(p.x + rad, size.x + 0.01f);
            EXPECT_LE(p.y + rad, size.y + 0.01f);
        }
    }
    // The safe area moves them in from a notch.
    r.touch.setScreen({ 1920, 1080 }, { 100.0f, 0.0f, 1720.0f, 1080.0f });
    EXPECT_GE(r.at(TouchControl::Kind::Stick).x - r.touch.radius(r.touch.layout()[0]), 99.9f);
}

TEST(TouchControls, BottomControlsStandAboveABarWhateverItsHeight) {
    // G267: a game's bar along the bottom (its real top edge) and a margin: the bottom sticks and buttons clear it on any
    // screen and bar height, and nothing moves when they already do.
    Rig r;
    for (glm::vec2 size : { glm::vec2(720, 1600), glm::vec2(1080, 2400), glm::vec2(1920, 1080) }) {
        r.touch.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
        r.touch.setKeepClear(0.0f, 0.0f);
        EXPECT_FLOAT_EQ(r.touch.keepClearShift(), 0.0f);
        for (float barShare : { 0.95f, 0.85f, 0.75f }) { // the bar's top, as a share of the screen height
            const float top = barShare * size.y, margin = 20.0f;
            r.touch.setKeepClear(top, margin);
            const TouchControls::KeepClearReport rep = r.touch.keepClearReport();
            EXPECT_TRUE(rep.pass) << size.x << "x" << size.y << " bar at " << top;
            EXPECT_LE(rep.controlsBottom, top - margin + 0.6f);
            for (const TouchControl& c : r.touch.layout()) {
                if (c.anchor.y < 1.0f || (c.kind != TouchControl::Kind::Stick && c.kind != TouchControl::Kind::Button)) continue;
                EXPECT_LE(r.touch.centre(c).y + r.touch.radius(c), top - margin + 0.6f) << TouchControls::kindName(c.kind);
            }
        }
        // A bar far below the controls moves nothing.
        r.touch.setKeepClear(size.y * 2.0f, 20.0f);
        EXPECT_FLOAT_EQ(r.touch.keepClearShift(), 0.0f);
    }
}

TEST(TouchControls, TheStickPushesTheLeftStick) {
    Rig r;
    const glm::vec2 c = r.at(TouchControl::Kind::Stick);
    const float rad = r.touch.radius(r.touch.layout()[static_cast<size_t>(indexOf(r.touch, TouchControl::Kind::Stick))]);
    EXPECT_TRUE(r.touch.fingerDown(7, c));
    EXPECT_TRUE(r.touch.fingerMove(7, c + glm::vec2(0.0f, -2.0f * rad))); // up, past the rim
    const glm::vec2 v = r.touch.stick(0);
    EXPECT_NEAR(v.x, 0.0f, 1e-5f);
    EXPECT_NEAR(v.y, -1.0f, 1e-5f); // a controller's convention: up is -y
    EXPECT_FLOAT_EQ(r.touch.sourceValue(axis(1)), -1.0f);
    EXPECT_FLOAT_EQ(r.touch.sourceValue({ SourceKind::GamepadAxis, 3, 1, 0 }), 0.0f); // one real pad's own axis
    EXPECT_FLOAT_EQ(r.touch.sourceValue(axis(3)), 0.0f);
    r.touch.fingerUp(7);
    EXPECT_EQ(r.touch.stick(0), glm::vec2(0.0f));
}

TEST(TouchControls, ButtonsHoldActionsAndNeverLoseAQuickTap) {
    Rig r;
    const glm::vec2 jump = r.at(TouchControl::Kind::Button, "jump");
    EXPECT_TRUE(r.touch.fingerDown(1, jump));
    r.step();
    EXPECT_TRUE(r.map.pressed("jump"));
    r.step();
    EXPECT_TRUE(r.map.held("jump"));
    r.touch.fingerUp(1);
    r.step();
    EXPECT_TRUE(r.map.released("jump"));
    // Down and up before the next frame.
    r.touch.fingerDown(2, jump);
    r.touch.fingerUp(2);
    r.step();
    EXPECT_TRUE(r.map.pressed("jump"));
    // An axis action is held at 1.
    r.touch.fingerDown(3, r.at(TouchControl::Kind::Button, "throttle"));
    r.step();
    EXPECT_FLOAT_EQ(r.map.axis("throttle"), 1.0f);
    r.touch.fingerUp(3);
    r.step();
    EXPECT_FLOAT_EQ(r.map.axis("throttle"), 0.0f);
}

// Task 131c: the game names its buttons as its prompts do ("light the
// torch"), and a new name while a finger holds a button or the stick
// changes only the words.
TEST(TouchControls, ButtonLabelsChangeWithoutLettingGo) {
    Rig r;
    const glm::vec2 jump = r.at(TouchControl::Kind::Button, "jump");
    const glm::vec2 stick = r.at(TouchControl::Kind::Stick);
    r.touch.fingerDown(1, jump);
    r.touch.fingerDown(2, stick);
    r.touch.fingerMove(2, stick + glm::vec2(500.0f, 0.0f));
    r.step();
    EXPECT_TRUE(r.map.pressed("jump"));
    r.touch.setButtonLabels({ { "jump", "Drop a crate" } });
    r.step();
    EXPECT_TRUE(r.map.held("jump"));
    EXPECT_FALSE(r.map.released("jump"));
    EXPECT_GT(r.touch.stick(0).x, 0.9f);
    EXPECT_EQ(r.touch.layout()[static_cast<size_t>(indexOf(r.touch, TouchControl::Kind::Button, "jump"))].label, "Drop a crate");
    EXPECT_EQ(find(r.touch.defaults(), TouchControl::Kind::Button, "jump")->label, "Drop a crate");
    EXPECT_EQ(find(r.touch.defaults(), TouchControl::Kind::Button, "fire")->label, ""); // not named: its action's own
    // A new guess (a script added actions) keeps the names.
    r.touch.setDefaults(TouchControls::autoLayout(r.map));
    EXPECT_EQ(find(r.touch.layout(), TouchControl::Kind::Button, "jump")->label, "Drop a crate");
    // Left out of a later list: back to the action's own label.
    r.touch.setButtonLabels({ { "fire", "Throw" } });
    EXPECT_EQ(find(r.touch.layout(), TouchControl::Kind::Button, "jump")->label, "");
    EXPECT_EQ(find(r.touch.layout(), TouchControl::Kind::Button, "fire")->label, "Throw");
}

TEST(TouchControls, LatchedButtonsToggle) {
    Rig r;
    const glm::vec2 crouch = r.at(TouchControl::Kind::Button, "crouch");
    r.touch.fingerDown(1, crouch);
    r.touch.fingerUp(1);
    r.step();
    r.step();
    EXPECT_TRUE(r.map.held("crouch"));
    r.touch.fingerDown(1, crouch);
    r.touch.fingerUp(1);
    r.step();
    EXPECT_FALSE(r.map.held("crouch"));
}

TEST(TouchControls, TheLookDragTurnsAsFastAsTheFinger) {
    Rig r;
    const glm::vec2 free(1100.0f, 300.0f); // no control here
    EXPECT_EQ(r.touch.controlAt(free), -1);
    EXPECT_TRUE(r.touch.wouldTake(free));
    EXPECT_TRUE(r.touch.fingerDown(4, free));
    r.touch.fingerMove(4, free + glm::vec2(54.0f, -27.0f)); // right and up
    r.step(0.05f);
    const glm::vec2 look = r.map.axis2("look.rate");
    EXPECT_NEAR(look.x, 54.0f / (1080.0f * 0.05f), 1e-4f);
    EXPECT_NEAR(look.y, 27.0f / (1080.0f * 0.05f), 1e-4f); // drag up looks up
    r.step(0.05f); // the finger stays still: no turning
    EXPECT_EQ(r.map.axis2("look.rate"), glm::vec2(0.0f));
    r.touch.fingerUp(4);
    // Without a look drag, free space isn't the controls'.
    khy::TouchLayoutOptions o;
    o.look = khy::TouchLayoutOptions::Look::None;
    r.touch.setDefaults(TouchControls::autoLayout(r.map, o));
    EXPECT_FALSE(r.touch.wouldTake(free));
    EXPECT_FALSE(r.touch.fingerDown(5, free));
}

// 218-6a: ten fingers at once. Each finger the controls take is counted and kept apart (the stick, each button, a look drag),
// the ones they leave go to the game, and letting go one by one in any order frees everything with no stuck button or stick.
TEST(TouchControls, TenFingersAreTrackedAndAllLetGo) {
    Rig r;
    std::vector<int> taken;
    int id = 100;
    auto put = [&](glm::vec2 at) {
        if (r.touch.fingerDown(uint64_t(id), at)) taken.push_back(id);
        ++id;
    };
    put(r.at(TouchControl::Kind::Stick));
    put(r.at(TouchControl::Kind::Button, "jump"));
    put(r.at(TouchControl::Kind::Button, "fire"));
    put(r.at(TouchControl::Kind::Button, "crouch"));
    put(glm::vec2(1100.0f, 300.0f)); // a look drag
    for (int i = 0; i < 5; ++i) put(glm::vec2(1000.0f + 20.0f * float(i), 200.0f + 10.0f * float(i))); // five more in free space
    EXPECT_EQ(id, 110); // ten fingers were put down
    EXPECT_EQ(int(r.touch.fingerCount()), int(taken.size()));
    EXPECT_GE(taken.size(), 5u); // at least the stick, three buttons and the first look drag
    r.step();
    EXPECT_TRUE(r.map.held("jump"));
    EXPECT_TRUE(r.map.held("fire"));
    // Lift them in a scrambled order, stepping a frame between: the others stay as they were.
    std::vector<int> order = taken;
    std::rotate(order.begin(), order.begin() + 2, order.end());
    std::reverse(order.begin(), order.end());
    for (size_t i = 0; i < order.size(); ++i) {
        r.touch.fingerUp(uint64_t(order[i]));
        r.step();
        EXPECT_EQ(int(r.touch.fingerCount()), int(order.size() - i - 1));
    }
    EXPECT_EQ(r.touch.fingerCount(), 0u);
    EXPECT_EQ(r.touch.stick(0), glm::vec2(0.0f));
    EXPECT_FALSE(r.map.held("jump"));
    EXPECT_FALSE(r.map.held("fire"));
    // (crouch is a latched button: it stays on until pressed again, by design)
    // And a fresh finger works as before.
    EXPECT_TRUE(r.touch.fingerDown(500, r.at(TouchControl::Kind::Button, "jump")));
    r.step();
    EXPECT_TRUE(r.map.held("jump"));
    r.touch.fingerUp(500);
}

TEST(TouchControls, PauseButtonAsksOnce) {
    Rig r;
    EXPECT_TRUE(r.touch.fingerDown(1, r.at(TouchControl::Kind::Pause)));
    EXPECT_TRUE(r.touch.takePause());
    EXPECT_FALSE(r.touch.takePause());
}

TEST(TouchControls, EditingMovesResizesAndRebinds) {
    Rig r;
    r.touch.setEditing(true);
    const int jump = indexOf(r.touch, TouchControl::Kind::Button, "jump");
    const glm::vec2 from = r.at(TouchControl::Kind::Button, "jump");
    EXPECT_TRUE(r.touch.fingerDown(1, from));
    EXPECT_EQ(r.touch.selected(), jump);
    r.touch.fingerMove(1, { 300.0f, 200.0f }); // to the top left
    r.touch.fingerUp(1);
    r.step();
    EXPECT_FALSE(r.map.held("jump")); // editing presses nothing
    const TouchControl& moved = r.touch.layout()[static_cast<size_t>(jump)];
    EXPECT_EQ(moved.anchor, glm::vec2(0.0f, 0.0f));
    EXPECT_NEAR(r.touch.centre(moved).x, 300.0f, 1e-3f);
    EXPECT_NEAR(r.touch.centre(moved).y, 200.0f, 1e-3f);
    // Empty space while editing isn't taken (the edit bar is there).
    EXPECT_FALSE(r.touch.fingerDown(2, { 960.0f, 540.0f }));
    const float before = moved.size;
    r.touch.resize(jump, 1.5f);
    EXPECT_NEAR(r.touch.layout()[static_cast<size_t>(jump)].size, before * 1.5f, 1e-5f);
    r.touch.resize(jump, 100.0f);
    EXPECT_LE(r.touch.layout()[static_cast<size_t>(jump)].size, 0.42f + 1e-5f);
    r.touch.setAction(jump, "fire");
    r.touch.setEditing(false);
    r.touch.fingerDown(3, { 300.0f, 200.0f });
    r.step();
    EXPECT_TRUE(r.map.held("fire"));
    EXPECT_FALSE(r.map.held("jump"));
    // Reset brings the game's layout back.
    r.touch.resetToDefaults();
    EXPECT_EQ(r.touch.layout(), r.touch.defaults());
}

TEST(TouchControls, SavesOnlyWhatThePlayerChanged) {
    Rig r;
    nlohmann::json j = r.touch.save();
    EXPECT_FALSE(j.contains("controls")); // the game's defaults may still change
    const int jump = indexOf(r.touch, TouchControl::Kind::Button, "jump");
    r.touch.resize(jump, 1.25f);
    r.touch.opacity = 0.3f;
    j = r.touch.save();
    ASSERT_TRUE(j.contains("controls"));
    // A renamed action is dropped on load, the rest comes back.
    j["controls"].push_back({ { "kind", "button" }, { "action", "gone" } });
    TouchControls other;
    other.setDefaults(TouchControls::autoLayout(r.map));
    ASSERT_TRUE(other.load(j, r.map));
    EXPECT_EQ(other.layout(), r.touch.layout());
    EXPECT_FLOAT_EQ(other.opacity, 0.3f);
    EXPECT_FALSE(other.load(nlohmann::json::array(), r.map));
}

// Task 218-6: one thumb on the stick and another on a button, at once: moving the stick does not
// let the button go, and letting the button go does not stop the stick.
TEST(TouchControls, AStickAndAButtonWorkTogether) {
    Rig r;
    const glm::vec2 stick = r.at(TouchControl::Kind::Stick);
    const float rad = r.touch.radius(r.touch.layout()[static_cast<size_t>(indexOf(r.touch, TouchControl::Kind::Stick))]);
    const glm::vec2 fire = r.at(TouchControl::Kind::Button, "fire");
    EXPECT_TRUE(r.touch.fingerDown(1, stick));
    EXPECT_TRUE(r.touch.fingerDown(2, fire));
    r.step();
    EXPECT_TRUE(r.map.held("fire"));
    for (int i = 0; i < 30; ++i) { // the stick thumb wanders about while the other holds the button
        r.touch.fingerMove(1, stick + glm::vec2(rad * static_cast<float>(i % 3 - 1), -rad));
        r.step();
        EXPECT_TRUE(r.map.held("fire")) << "frame " << i;
    }
    EXPECT_NE(r.touch.stick(0), glm::vec2(0.0f));
    r.touch.fingerUp(2);
    r.step();
    EXPECT_FALSE(r.map.held("fire"));
    EXPECT_NE(r.touch.stick(0), glm::vec2(0.0f)); // the stick still holds
    r.touch.fingerUp(1);
    EXPECT_EQ(r.touch.stick(0), glm::vec2(0.0f));
}

// Task 218-6 (Kees 2026-11-22): a touch screen reports as many fingers as it has (10 and more), and the engine takes them all:
// the stick, every button and the look drag at once, in any order of lifting.
TEST(TouchControls, TakesAsManyFingersAsTheScreenReports) {
    Rig r;
    uint64_t id = 100;
    std::vector<std::pair<uint64_t, std::string>> buttons;
    EXPECT_TRUE(r.touch.fingerDown(id++, r.at(TouchControl::Kind::Stick)));
    for (const TouchControl& c : r.touch.layout()) {
        if (c.kind != TouchControl::Kind::Button || c.action.empty() || c.action == "menu" || c.latch) continue; // a latched button is a toggle, not held
        EXPECT_TRUE(r.touch.fingerDown(id, r.touch.centre(c))) << c.action;
        buttons.emplace_back(id++, c.action);
    }
    ASSERT_GE(buttons.size(), 3u); // the stick and at least three buttons: five fingers
    for (int extra = 0; extra < 5; ++extra) // and five fingers on the free screen (look drags, a hand resting on the glass)
        r.touch.fingerDown(id++, glm::vec2(900.0f + 20.0f * static_cast<float>(extra), 500.0f));
    r.step();
    for (const auto& b : buttons) EXPECT_TRUE(r.map.held(b.second)) << b.second << " with " << id - 100 << " fingers down";
    // Lifted in an order that is not the order they came: each lets go of its own button only.
    for (size_t i = buttons.size(); i-- > 0;) {
        r.touch.fingerUp(buttons[i].first);
        r.step();
        for (size_t j = 0; j < buttons.size(); ++j) EXPECT_EQ(r.map.held(buttons[j].second), j < i) << buttons[j].second << " after lifting " << buttons[i].second;
    }
}

// Kees 2026-11-26 (b42 on his phone): small buttons along the top for the item and the scene before and after, the
// camera view and the demo's menu. Upright and on its side they stay on the screen and clear of the pause button
// and of each other.
TEST(TouchControls, TheSmallRowSitsAlongTheTopClearOfPauseAndEachOther) {
    khy::InputMap m = characterMap();
    for (const char* a : { "item.prev", "item.next", "scene.prev", "scene.next", "camera.toggle", "panel.toggle" }) m.defineAction({ a, a, "Demo" });
    khy::TouchLayoutOptions o;
    o.small = { "item.prev", "item.next", "scene.prev", "scene.next", "camera.toggle", "panel.toggle" };
    TouchControls t;
    t.setDefaults(TouchControls::autoLayout(m, o));
    for (glm::vec2 size : { glm::vec2(1080, 2400), glm::vec2(2400, 1080) }) {
        t.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
        std::vector<std::pair<glm::vec2, float>> top;
        for (const TouchControl& c : t.layout()) {
            const glm::vec2 p = t.centre(c);
            const float rad = t.radius(c);
            if (c.kind == TouchControl::Kind::Pause || (c.kind == TouchControl::Kind::Button && c.anchor.y == 0.0f)) top.emplace_back(p, rad);
            if (c.kind == TouchControl::Kind::Look) continue;
            EXPECT_GE(p.x - rad, -0.01f) << c.action;
            EXPECT_LE(p.x + rad, size.x + 0.01f) << c.action;
        }
        ASSERT_EQ(top.size(), 7u) << "the pause button and six small ones";
        for (size_t i = 0; i < top.size(); ++i)
            for (size_t j = i + 1; j < top.size(); ++j)
                EXPECT_GT(glm::length(top[i].first - top[j].first), top[i].second + top[j].second) << i << " and " << j << " overlap";
    }
}

// CB's phone HUD (Kees 2026-12-14): seven buttons beside the stick (maxButtons 7), upright with the stick and buttons
// raised for a row of menu buttons under the stick (portraitLift 0.10) and on its side: all on the screen, none over
// another or over the stick.
TEST(TouchControls, SevenButtonsBesideTheStickFitUprightRaisedAndOnItsSide) {
    khy::InputMap m = characterMap();
    const std::vector<std::string> seven = { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
    for (const std::string& a : seven) m.defineAction({ a, a, "Game" });
    khy::TouchLayoutOptions o;
    o.buttons = seven;
    o.maxButtons = 7;
    TouchControls t;
    t.setDefaults(TouchControls::autoLayout(m, o));
    t.setPortraitLift(0.10f);
    for (glm::vec2 size : { glm::vec2(1080, 2400), glm::vec2(2400, 1080) }) {
        t.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
        std::vector<std::pair<glm::vec2, float>> round;
        int buttons = 0;
        for (const TouchControl& c : t.layout()) {
            if (c.kind == TouchControl::Kind::Look || c.kind == TouchControl::Kind::Pause) continue;
            const glm::vec2 p = t.centre(c);
            const float rad = t.radius(c);
            EXPECT_GE(p.x - rad, -0.01f) << c.action;
            EXPECT_LE(p.x + rad, size.x + 0.01f) << c.action;
            EXPECT_GE(p.y - rad, -0.01f) << c.action;
            EXPECT_LE(p.y + rad, size.y + 0.01f) << c.action;
            if (c.kind == TouchControl::Kind::Button) ++buttons;
            round.emplace_back(p, rad);
        }
        EXPECT_EQ(buttons, 7);
        for (size_t i = 0; i < round.size(); ++i)
            for (size_t j = i + 1; j < round.size(); ++j)
                EXPECT_GT(glm::length(round[i].first - round[j].first), round[i].second + round[j].second)
                    << i << " and " << j << " overlap at " << size.x << " x " << size.y;
    }
}

// stickBottomGap (CB's phone HUD, Kees 2026-12-14 21:45: the stick and the buttons aligned to the bottom): the left
// stick's bottom edge that far over the screen's bottom, upright and on its side, still whole on screen and clear of
// every button; without it the stick stays where it was.
TEST(TouchControls, StickBottomGapPutsTheStickLowLevelWithTheButtons) {
    khy::InputMap m = characterMap();
    const std::vector<std::string> seven = { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
    for (const std::string& a : seven) m.defineAction({ a, a, "Game" });
    khy::TouchLayoutOptions o;
    o.buttons = seven;
    o.maxButtons = 7;
    for (const float gap : { -1.0f, 0.02f }) {
        o.stickBottomGap = gap;
        TouchControls t;
        t.setDefaults(TouchControls::autoLayout(m, o));
        for (glm::vec2 size : { glm::vec2(1080, 2400), glm::vec2(2400, 1080) }) {
            t.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
            const float shortSide = std::min(size.x, size.y);
            const TouchControl* stick = nullptr;
            for (const TouchControl& c : t.layout())
                if (c.kind == TouchControl::Kind::Stick && c.stick == 0) stick = &c;
            ASSERT_NE(stick, nullptr);
            const float bottomGap = (size.y - (t.centre(*stick).y + t.radius(*stick))) / shortSide;
            EXPECT_NEAR(bottomGap, gap < 0.0f ? 0.055f : gap, 0.002f) << size.x << " x " << size.y;
            for (const TouchControl& c : t.layout()) {
                if (c.kind != TouchControl::Kind::Button) continue;
                EXPECT_GT(glm::length(t.centre(c) - t.centre(*stick)), t.radius(c) + t.radius(*stick)) << c.action;
            }
        }
    }
}

// stickScale (CB's phone HUD, Kees 2026-12-15 07:13: the stick 25% bigger): the stick's radius x1.25, its left and
// bottom gaps to the screen's edges as before, still clear of every one of CB's 7 buttons, upright and on its side.
// scripts/hud.lua phoneStick() works out the same middle (0.21 + half the growth, bottom gap + radius) for the menu row.
TEST(TouchControls, StickScaleGrowsTheStickAwayFromItsCorner) {
    khy::InputMap m = characterMap();
    const std::vector<std::string> seven = { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
    for (const std::string& a : seven) m.defineAction({ a, a, "Game" });
    khy::TouchLayoutOptions o;
    o.buttons = seven;
    o.maxButtons = 7;
    o.stickBottomGap = 0.02f;
    for (glm::vec2 size : { glm::vec2(1080, 2400), glm::vec2(2400, 1080) }) {
        const float shortSide = std::min(size.x, size.y);
        float radius[2] = { 0.0f, 0.0f }, left[2] = { 0.0f, 0.0f }, bottom[2] = { 0.0f, 0.0f };
        for (int k = 0; k < 2; ++k) {
            o.stickScale = k == 0 ? 1.0f : 1.25f;
            TouchControls t;
            t.setDefaults(TouchControls::autoLayout(m, o));
            t.setScreen(size, { 0.0f, 0.0f, size.x, size.y });
            const TouchControl* stick = nullptr;
            for (const TouchControl& c : t.layout())
                if (c.kind == TouchControl::Kind::Stick && c.stick == 0) stick = &c;
            ASSERT_NE(stick, nullptr);
            radius[k] = t.radius(*stick) / shortSide;
            left[k] = (t.centre(*stick).x - t.radius(*stick)) / shortSide;
            bottom[k] = (size.y - (t.centre(*stick).y + t.radius(*stick))) / shortSide;
            EXPECT_NEAR(t.centre(*stick).x / shortSide, 0.21f + (radius[k] - 0.135f), 0.002f) << "hud.lua phoneStick's middle";
            for (const TouchControl& c : t.layout()) {
                if (c.kind != TouchControl::Kind::Button) continue;
                EXPECT_GT(glm::length(t.centre(c) - t.centre(*stick)), t.radius(c) + t.radius(*stick)) << c.action << " at " << size.x;
            }
        }
        EXPECT_NEAR(radius[1], 1.25f * radius[0], 0.002f) << size.x << " x " << size.y;
        EXPECT_NEAR(left[1], left[0], 0.002f) << "the gap to the side stays";
        EXPECT_NEAR(bottom[1], 0.02f, 0.002f) << "the gap to the bottom stays";
    }
}

// stickReach (CB's phone HUD, phone 1b4d7f313: the menu buttons stood 0.124 of the width over the stick for its 1.6
// radii): at 1.35 a finger 1.45 radii over the stick's middle is no longer the stick's, one at 1.3 radii still is.
TEST(TouchControls, StickReachIsHowFarTheStickTakesAFinger) {
    khy::InputMap m = characterMap();
    khy::TouchLayoutOptions o;
    o.stickBottomGap = 0.02f;
    o.stickScale = 1.25f;
    TouchControls t;
    t.setDefaults(TouchControls::autoLayout(m, o));
    t.setScreen({ 1080.0f, 2400.0f }, { 0.0f, 0.0f, 1080.0f, 2400.0f });
    int stick = -1;
    for (size_t i = 0; i < t.layout().size(); ++i)
        if (t.layout()[i].kind == TouchControl::Kind::Stick && t.layout()[i].stick == 0) stick = int(i);
    ASSERT_GE(stick, 0);
    const TouchControl& c = t.layout()[size_t(stick)];
    const glm::vec2 mid = t.centre(c);
    const float r = t.radius(c);
    EXPECT_NEAR(t.reach(c), 1.6f * r, 0.01f) << "the engine's default";
    EXPECT_EQ(t.controlAt(mid - glm::vec2(0.0f, 1.45f * r)), stick);
    t.setStickReach(1.35f);
    EXPECT_NEAR(t.reach(c), 1.35f * r, 0.01f);
    EXPECT_EQ(t.controlAt(mid - glm::vec2(0.0f, 1.3f * r)), stick);
    EXPECT_NE(t.controlAt(mid - glm::vec2(0.0f, 1.45f * r)), stick);
}

// CB's phone HUD (Kees 2026-12-15 10:53): the controls in the screen less an edge margin (InputModule passes that rect
// for TouchLayoutOptions::edgeDp), the stick 1.5x against its bottom left, the pause button in the top right corner.
TEST(TouchControls, EdgeMarginPutsTheStickAndPauseAgainstIt) {
    khy::InputMap m = characterMap();
    const std::vector<std::string> seven = { "b1", "b2", "b3", "b4", "b5", "b6", "b7" };
    for (const std::string& a : seven) m.defineAction({ a, a, "Game" });
    khy::TouchLayoutOptions o;
    o.buttons = seven;
    o.maxButtons = 7;
    o.edgeDp = 10.0f;
    o.stickBottomGap = 0.0f;
    o.stickSideGap = 0.0f;
    o.stickScale = 1.5f;
    for (glm::vec2 size : { glm::vec2(1080, 2400), glm::vec2(2400, 1080) }) {
        const float e = 24.0f; // 10 dp at 2.4 px a dp
        TouchControls t;
        t.setDefaults(TouchControls::autoLayout(m, o));
        t.setScreen(size, { e, e, size.x - 2.0f * e, size.y - 2.0f * e });
        t.setStickReach(1.0f);
        const TouchControl *stick = nullptr, *pause = nullptr;
        for (const TouchControl& c : t.layout()) {
            if (c.kind == TouchControl::Kind::Stick && c.stick == 0) stick = &c;
            if (c.kind == TouchControl::Kind::Pause) pause = &c;
        }
        ASSERT_NE(stick, nullptr);
        ASSERT_NE(pause, nullptr);
        const float r = t.radius(*stick);
        EXPECT_NEAR(r / (std::min(size.x, size.y) - 2.0f * e), 0.5f * 0.27f * 1.5f, 0.001f);
        EXPECT_NEAR(t.centre(*stick).x - r, e, 0.5f) << "left edge on the margin at " << size.x;
        EXPECT_NEAR(size.y - (t.centre(*stick).y + r), e, 0.5f) << "bottom edge on the margin at " << size.x;
        EXPECT_NEAR(size.x - (t.centre(*pause).x + t.radius(*pause)), e, 0.5f) << "pause right edge at " << size.x;
        EXPECT_NEAR(t.centre(*pause).y - t.radius(*pause), e, 0.5f) << "pause top edge at " << size.x;
        // reach 1.0: a finger just over the ring is not the stick's (the menu row stands 5 dp over it)
        EXPECT_NE(t.controlAt(t.centre(*stick) - glm::vec2(0.0f, r + 12.0f)), static_cast<int>(stick - t.layout().data()));
        for (const TouchControl& c : t.layout()) {
            if (c.kind != TouchControl::Kind::Button) continue;
            EXPECT_GT(glm::length(t.centre(c) - t.centre(*stick)), t.radius(c) + r) << c.action << " at " << size.x;
        }
    }
}

// input.offer: a game takes a button off while it means nothing (CB's "Set off your C4" with no C4, phone n108).
TEST(TouchControls, AButtonNotOfferedIsNotDrawnTakesNoFingerAndLetsItsActionGo) {
    Rig r;
    const int jumpAt = indexOf(r.touch, TouchControl::Kind::Button, "jump");
    const glm::vec2 jump = r.at(TouchControl::Kind::Button, "jump");
    EXPECT_TRUE(r.touch.offered("jump"));
    // Held when it goes away: the action is let go.
    ASSERT_TRUE(r.touch.fingerDown(1, jump));
    r.step();
    EXPECT_TRUE(r.map.held("jump"));
    r.touch.setOffered("jump", false);
    r.step();
    EXPECT_FALSE(r.map.held("jump"));
    r.touch.fingerUp(1);
    EXPECT_FALSE(r.touch.offered("jump"));
    EXPECT_FALSE(r.touch.shows(r.touch.layout()[static_cast<size_t>(jumpAt)]));
    EXPECT_NE(r.touch.controlAt(jump), jumpAt);
    r.touch.fingerDown(2, jump);
    r.step();
    EXPECT_FALSE(r.map.pressed("jump"));
    r.touch.fingerUp(2);
    // Other buttons stay; editing the layout shows it so it can be moved.
    EXPECT_TRUE(r.touch.shows(r.touch.layout()[static_cast<size_t>(indexOf(r.touch, TouchControl::Kind::Button, "crouch"))]));
    r.touch.setEditing(true);
    EXPECT_TRUE(r.touch.shows(r.touch.layout()[static_cast<size_t>(jumpAt)]));
    r.touch.setEditing(false);
    // Offered again: it works again.
    r.touch.setOffered("jump", true);
    ASSERT_TRUE(r.touch.fingerDown(3, jump));
    r.step();
    EXPECT_TRUE(r.map.pressed("jump"));
}
