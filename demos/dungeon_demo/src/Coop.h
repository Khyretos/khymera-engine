#pragma once

// Task 179: local co-op in the dungeon, two players on one screen.
//
// Player 1 is the starter game's player (games/template/PlayerModule), on the keyboard and mouse
// or the first controller. A second controller pressing A joins during the game
// (khy::LobbyModule's "Controller connected: press A to join", docs/LOBBY.md); so does the
// keyboard's Enter when player 1 is on a controller. The partner is a second PlayerModule on its
// own InputModule player (LobbyModule::applyInput: every player reads only its own devices),
// with its own body, camera and half of the window (khy::splitScreen, Application::views()).
//
// Lua gets a `coop` table for the partner (scripts/dungeon.lua gives it its own torch):
//   coop.players()            -> 1 or 2
//   coop.position(), coop.facing(), coop.teleport(pos)
//   coop.pressed(action)      -> the partner pressed it this frame ("interact", "use", "fire", ...)
//   coop.hold(model [, {grip}]) / coop.hold(nil), coop.held() -> top, head, raise
//   coop.onHeld(fn)           -> fn(top, head, raise) after the body has placed the held item
//
// Developer switches: KHY_OPTION_COOP=2 brings the partner in at the start (on the first free
// controller, or standing still without one: screenshots); KHY_OPTION_SPLIT=stacked puts the two
// views one above the other instead of side by side.
#include "PlayerModule.h"

#include "khy/Module.h"

#include <string>

namespace khy {
class InputModule;
class LobbyModule;
} // namespace khy

namespace dungeon {

// The second player: the starter player, as a module of its own type (Application keeps one
// module per type), started when someone joins.
class PartnerModule : public starter::PlayerModule {
public:
    PartnerModule() {
        inputPlayer = 1;
        deferStart = true;
        solidToCharacters = true; // task 181b: never passes through player 1
    }
    const char* name() const override { return "Partner"; }
};

class CoopModule : public khy::Module {
public:
    const char* name() const override { return "Coop"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; the GL tier keeps it
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;

private:
    void registerLua();
    void bringPartnerIn();
    void updateViews();
    bool partnerIn() const { return m_partner && m_partner->started(); }

    khy::Application* m_app = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::LobbyModule* m_lobby = nullptr;
    starter::PlayerModule* m_player = nullptr;
    PartnerModule* m_partner = nullptr;
    bool m_firstFrame = true;
    bool m_joinPending = false;
    bool m_stacked = false;
    int m_forcedJoinIn = 0;   // KHY_OPTION_COOP=2: frames until player 2 comes in
    float m_logTimer = 0.0f;
    int m_onHeldRef = 0;
    std::string m_onHeldSource;
};

} // namespace dungeon
