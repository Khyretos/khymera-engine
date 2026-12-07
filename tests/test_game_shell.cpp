// The game shell's pure helpers (simple remapping, frame caps) and what a
// player may type into a Join menu.

#include "khy/InputMap.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/NetModule.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

using khy::GameShellModule;
using khy::InputModule;

namespace {

size_t countFor(const khy::InputMap& map, const std::string& action, GameShellModule::DeviceClass cls) {
    size_t n = 0;
    for (size_t i : map.bindingsFor(action))
        if (GameShellModule::sourceIs(cls, map.bindings()[i].source)) ++n;
    return n;
}

} // namespace

TEST(GameShell, RebindReplacesOnlyThatDevicesBindings) {
    khy::InputMap map;
    map.defineAction({ "jump", "Jump", "Movement" });
    map.addBinding(InputModule::bind("jump", InputModule::key(SDL_SCANCODE_SPACE)));
    map.addBinding(InputModule::bind("jump", InputModule::key(SDL_SCANCODE_W)));
    map.addBinding(InputModule::bind("jump", InputModule::pad(SDL_GAMEPAD_BUTTON_SOUTH)));
    using DC = GameShellModule::DeviceClass;

    ASSERT_TRUE(GameShellModule::rebind(map, "jump", DC::KeyboardMouse, InputModule::key(SDL_SCANCODE_J)));
    EXPECT_EQ(countFor(map, "jump", DC::KeyboardMouse), 1u);
    EXPECT_EQ(countFor(map, "jump", DC::Controller), 1u); // the pad's A stays
    const auto keyboard = map.bindingsFor("jump");
    EXPECT_TRUE(std::any_of(keyboard.begin(), keyboard.end(), [&](size_t i) {
        return map.bindings()[i].source.kind == khy::SourceKind::Key && map.bindings()[i].source.code == SDL_SCANCODE_J;
    }));

    ASSERT_TRUE(GameShellModule::rebind(map, "jump", DC::Controller, InputModule::pad(SDL_GAMEPAD_BUTTON_NORTH)));
    EXPECT_EQ(countFor(map, "jump", DC::Controller), 1u);
    EXPECT_EQ(countFor(map, "jump", DC::KeyboardMouse), 1u);

    // A key isn't a controller button; unknown actions stay unknown.
    EXPECT_FALSE(GameShellModule::rebind(map, "jump", DC::Controller, InputModule::key(SDL_SCANCODE_K)));
    EXPECT_FALSE(GameShellModule::rebind(map, "fly", DC::KeyboardMouse, InputModule::key(SDL_SCANCODE_K)));
}

TEST(GameShell, OnlyGameButtonsAreRemappable) {
    khy::InputMap map;
    map.defineAction({ "jump", "Jump", "Movement" });
    map.defineAction({ "move", "Move", "Movement", "game", khy::ActionType::Axis2D });
    map.defineAction({ "ui.accept", "Accept", "Menus", "ui" });
    map.defineAction({ "shell.pause", "Pause", "Menus", "shell" });
    map.defineAction({ "debug.fly", "Fly", "Debug" });
    EXPECT_EQ(GameShellModule::remappable(map), std::vector<std::string>{ "jump" });
    // A sent game's developer panels stay shut: their key is not offered.
    map.defineAction({ "panels", "Developer panels", "Game" });
    EXPECT_EQ(GameShellModule::remappable(map), (std::vector<std::string>{ "jump", "panels" }));
    EXPECT_EQ(GameShellModule::remappable(map, false), std::vector<std::string>{ "jump" });
}

TEST(GameShell, FrameCapsSnapToTheNearestChoice) {
    EXPECT_EQ(GameShellModule::frameCaps()[0], 0);
    EXPECT_EQ(GameShellModule::frameCapIndex(0.0f), 0);
    EXPECT_EQ(GameShellModule::frameCaps()[static_cast<size_t>(GameShellModule::frameCapIndex(60.0f))], 60);
    EXPECT_EQ(GameShellModule::frameCaps()[static_cast<size_t>(GameShellModule::frameCapIndex(143.9f))], 144);
}

TEST(GameShell, TypedAddressesSplitIntoAddressAndPort) {
    std::string address;
    uint16_t port = 1;
    EXPECT_TRUE(khy::NetModule::splitTypedAddress("192.168.1.20", address, port));
    EXPECT_EQ(address, "192.168.1.20");
    EXPECT_EQ(port, 1);
    EXPECT_TRUE(khy::NetModule::splitTypedAddress(" 100.64.0.3:27961 ", address, port));
    EXPECT_EQ(address, "100.64.0.3");
    EXPECT_EQ(port, 27961);
    EXPECT_TRUE(khy::NetModule::splitTypedAddress("[fd7a::1]:27962", address, port));
    EXPECT_EQ(address, "fd7a::1");
    EXPECT_EQ(port, 27962);
    port = 5;
    EXPECT_TRUE(khy::NetModule::splitTypedAddress("fd7a::1", address, port)); // a bare IPv6 has no port
    EXPECT_EQ(address, "fd7a::1");
    EXPECT_EQ(port, 5);
    EXPECT_TRUE(khy::NetModule::splitTypedAddress("my-pc.lan", address, port));
    EXPECT_EQ(address, "my-pc.lan");
    EXPECT_FALSE(khy::NetModule::splitTypedAddress("my-pc.lan:http", address, port));
    EXPECT_FALSE(khy::NetModule::splitTypedAddress("my-pc.lan:70000", address, port));
}

// Kees, 2026-11-08: big screens get the full-screen Settings (rows left, a pane right that
// explains the focused row); phones and narrow or upright windows keep the side panel. The
// player's Menu layout setting wins either way.
TEST(GameShell, FullScreenMenuOnBigScreensSidePanelOnPhones) {
    using P = khy::UiProfile;
    // 16:9 at any size is 1600 x 900dp (the dp ratio follows the short side).
    EXPECT_TRUE(khy::GameShellModule::wideMenu("auto", P::Desktop, 1600.0f, 900.0f));
    EXPECT_TRUE(khy::GameShellModule::wideMenu("auto", P::Console, 1440.0f, 900.0f)); // Steam Deck, 16:10
    EXPECT_FALSE(khy::GameShellModule::wideMenu("auto", P::Phone, 2000.0f, 900.0f));  // a phone sideways
    EXPECT_FALSE(khy::GameShellModule::wideMenu("auto", P::Desktop, 900.0f, 1600.0f)); // upright
    EXPECT_FALSE(khy::GameShellModule::wideMenu("auto", P::Desktop, 1080.0f, 900.0f)); // a narrow window
    EXPECT_TRUE(khy::GameShellModule::wideMenu("full", P::Phone, 2000.0f, 900.0f));
    EXPECT_FALSE(khy::GameShellModule::wideMenu("side", P::Desktop, 1600.0f, 900.0f));
}

// Kees, 2026-11-08 (after Escape from Tarkov's): two keys per action and a press type.
TEST(GameShell, TwoKeysAndAPressTypePerAction) {
    using DC = GameShellModule::DeviceClass;
    khy::InputMap map;
    map.defineAction({ "jump", "Jump", "Movement" });
    map.addBinding(InputModule::bind("jump", InputModule::key(SDL_SCANCODE_SPACE)));
    map.addBinding(InputModule::bind("jump", InputModule::pad(SDL_GAMEPAD_BUTTON_SOUTH)));
    ASSERT_EQ(GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse).size(), 1u);

    // A second key goes after the first; the first stays where it was.
    ASSERT_TRUE(GameShellModule::rebindSlot(map, "jump", DC::KeyboardMouse, InputModule::key(SDL_SCANCODE_J), 1));
    std::vector<size_t> keys = GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse);
    ASSERT_EQ(keys.size(), 2u);
    EXPECT_EQ(map.bindings()[keys[0]].source, InputModule::key(SDL_SCANCODE_SPACE));
    EXPECT_EQ(map.bindings()[keys[1]].source, InputModule::key(SDL_SCANCODE_J));

    // Replacing the first keeps its place, and a pad button never lands in a keyboard slot.
    ASSERT_TRUE(GameShellModule::rebindSlot(map, "jump", DC::KeyboardMouse, InputModule::key(SDL_SCANCODE_K), 0));
    keys = GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse);
    EXPECT_EQ(map.bindings()[keys[0]].source, InputModule::key(SDL_SCANCODE_K));
    EXPECT_FALSE(GameShellModule::rebindSlot(map, "jump", DC::KeyboardMouse, InputModule::pad(SDL_GAMEPAD_BUTTON_NORTH), 0));

    // The press type is the device's: the keys hold, the pad button still presses.
    ASSERT_TRUE(GameShellModule::setPressType(map, "jump", DC::KeyboardMouse, khy::Trigger::DoubleTap));
    for (size_t i : GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse)) EXPECT_EQ(map.bindings()[i].trigger, khy::Trigger::DoubleTap);
    EXPECT_EQ(map.bindings()[GameShellModule::slotsOf(map, "jump", DC::Controller)[0]].trigger, khy::Trigger::Press);
    // A key put in later keeps the action's press type.
    GameShellModule::clearSlot(map, "jump", DC::KeyboardMouse, 1);
    ASSERT_TRUE(GameShellModule::rebindSlot(map, "jump", DC::KeyboardMouse, InputModule::key(SDL_SCANCODE_L), 1));
    keys = GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse);
    ASSERT_EQ(keys.size(), 2u);
    EXPECT_EQ(map.bindings()[keys[1]].trigger, khy::Trigger::DoubleTap);

    EXPECT_TRUE(GameShellModule::clearSlot(map, "jump", DC::KeyboardMouse, 0));
    EXPECT_FALSE(GameShellModule::clearSlot(map, "jump", DC::KeyboardMouse, 5));
    EXPECT_EQ(GameShellModule::slotsOf(map, "jump", DC::KeyboardMouse).size(), 1u);
    EXPECT_STREQ(GameShellModule::pressTypeName(khy::Trigger::DoubleTap), "Double tap");
}

TEST(GameShell, SearchFindsActionsByNameOrGroup) {
    EXPECT_TRUE(GameShellModule::searchMatches("Throw grenade", "Combat", ""));
    EXPECT_TRUE(GameShellModule::searchMatches("Throw grenade", "Combat", "gren"));
    EXPECT_TRUE(GameShellModule::searchMatches("Throw grenade", "Combat", "COMB"));
    EXPECT_FALSE(GameShellModule::searchMatches("Throw grenade", "Combat", "jump"));
}

TEST(GameShell, MenuDocumentHasTheFullScreenPane) {
    const std::string rml = khy::GameShellModule::menuRml();
    EXPECT_NE(rml.find("id=\"detail\""), std::string::npos);
    EXPECT_NE(rml.find("body.wide #detail"), std::string::npos);
    EXPECT_NE(rml.find(".khy-phone #menu"), std::string::npos);
}

// Task 136: on a phone the menu's bottom line read "Up choose Left change select back"
// as six coloured buttons (the pad prompts drawn as touch buttons). A finger gets words,
// with no prompt in them, on every page.
TEST(GameShell, TouchMenuHintIsWordsNotPadButtons) {
    using HD = GameShellModule::HintDevice;
    for (const bool bindings : { false, true })
        for (const bool settings : { false, true })
            for (const bool back : { false, true }) {
                const std::string touch = GameShellModule::menuHintText(HD::Touch, bindings, settings, back);
                EXPECT_EQ(touch, "Tap a row to choose it");
                EXPECT_EQ(touch.find('{'), std::string::npos);
                EXPECT_NE(GameShellModule::menuHintText(HD::Keyboard, bindings, settings, back).find("{key:"), std::string::npos);
                EXPECT_NE(GameShellModule::menuHintText(HD::Controller, bindings, settings, back).find("{ui."), std::string::npos);
            }
    // Back only where there is somewhere to go back to; tabs only on Settings.
    EXPECT_EQ(GameShellModule::menuHintText(HD::Controller, false, false, false).find("{ui.back}"), std::string::npos);
    EXPECT_NE(GameShellModule::menuHintText(HD::Controller, false, true, true).find("{ui.prev}{ui.next}"), std::string::npos);
    EXPECT_EQ(GameShellModule::menuHintText(HD::Keyboard, false, false, true).find("{key:Q}"), std::string::npos);
}

// The HUD layout editor shows the game's HUD to move: scripts hear the menu as closed while it is up, so a game whose
// cards step aside under a menu (KD's paper notes) shows them in the editor instead of empty boxes (n107).
TEST(GameShell, HudLayoutEditorDoesNotCoverTheGame) {
    EXPECT_TRUE(khy::GameShellModule::menuCoversGame(true, false));
    EXPECT_FALSE(khy::GameShellModule::menuCoversGame(true, true));
    EXPECT_FALSE(khy::GameShellModule::menuCoversGame(false, false));
    EXPECT_FALSE(khy::GameShellModule::menuCoversGame(false, true));
}
