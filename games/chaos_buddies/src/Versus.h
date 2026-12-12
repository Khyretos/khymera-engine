#pragma once
#include <array>

// Chaos Buddies MVP 1.11b: two players on one screen, red against blue
// (docs/SPEC.md, TASKS 1.11b, DECISIONS D24). Learned from the dungeon demo's
// local co-op (demos/dungeon_demo/src/Coop.*, task 179): the same lobby join
// and split screen, but player 2 is an opponent on the blue team.
//
// Player 1 is the usual player (keyboard and mouse, or the first controller).
// A second controller pressing A joins as player 2 (blue); the rival AI then
// steps aside (scripts/rival.lua). So does Enter when player 1 took a pad.
//
// Lua gets a `p2` table, the same shape as `player` where the scripts need it:
//   p2.joined()                 -> true once player 2 is in
//   p2.position(), p2.facing()  -> their feet and flat facing (nil before)
//   p2.teleport(pos [, facing])
//   p2.pressed(action), p2.held(action) -> their own controller only
//   p2.hold(model) / p2.hold(nil)        -> an item in their hands
//   p2.speedScale([x])          -> 0.1..1, how fast they walk (carrying)
//   p2.still([on])              -> on: no walking or jumping (a menu has their pad)
//   p2.strike({clips...})       -> a swing on their arms
//   p2.camera()                 -> their camera's position and forward
//   hook "CbPlayerJoined" (2, sameTeam) when player 2 comes in (sameTeam: joined mid-match, player 1's team)
//
// Developer switch: KHY_OPTION_COOP=2 brings player 2 in at the start (on the
// first free controller, or standing still: screenshots). KHY_OPTION_SPLIT=
// stacked puts the views one above the other.
#include "ChaosPlayer.h"
#include "PlayerModule.h"

#include "khy/Module.h"

namespace khy {
class InputModule;
class LobbyModule;
} // namespace khy

namespace chaos {

// Player 2: the same player module as a type of its own (one module per type).
class BlueModule : public starter::PlayerModule {
public:
    BlueModule() {
        inputPlayer = 1;
        deferStart = true;
        solidToCharacters = true; // the two bump into each other
        tuneChaosPlayer(*this);
    }
    const char* name() const override { return "Player2"; }
};

class VersusModule : public khy::Module {
public:
    const char* name() const override { return "Versus"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;
    // G153: Play (Quick game) opens the lobby: each player picks a main and a second colour, player 1 the room.
    void openLobby();
    void defaultLooks(); // never-picked seats: the team colour on grey (before the scripts read the colours)
    // the rooms' fonts and data/lobby.rcss (the card's look per room)
    void loadLobbyLook();
    // the lobby is up, or its room's walk-out is still playing: one shared view, no split yet
    bool inLobbyView() const;
    // A team's colours (0 = player 1's / the host's team, 1 = the other), for whoever paints a body (Online.cpp)
    void teamColours(int team, glm::vec3& main, glm::vec3& trim) const;

private:
    void startFromLobby();
    void paintPlayers();
    // Each team's colours as palette indices {main, trim} (Kees 2026-12-05): team 0 (red, player 1's) the colours
    // player 1 picked; team 1 (blue) player 2's when they joined, else the lobby's "Other team" row (Auto: blue);
    // teams 2 and 3 (4-base maps) green and yellow. No team shares another's main colour: a clash takes the next free one.
    // up to 8 teams (G506): red, blue, green, yellow, orange, purple, pink, teal
    static constexpr int kMaxTeams = 8;
    std::array<std::array<int, 2>, kMaxTeams> teamPaints() const;
    // While the lobby is up: player 2 and the "Other team" row skip player 1's main colour (and player 1 skips theirs)
    void keepTeamsApart();
    void registerLua();
    void bringIn();
    void updateViews();
    bool in() const { return m_p2 && m_p2->started(); }

    khy::Application* m_app = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::LobbyModule* m_lobby = nullptr;
    starter::PlayerModule* m_p1 = nullptr;
    BlueModule* m_p2 = nullptr;
    bool m_firstFrame = true;
    bool m_joinPending = false;
    bool m_joinAtStart = false; // the pending join came with Start (or KHY_OPTION_COOP): the other team
    bool m_forcedMidMatch = false; // KHY_OPTION_COOP_AT: the forced join counts as one while the match runs
    bool m_p2SameTeam = false;  // player 2 joined while a match ran: player 1's team (Kees 2026-12-10)
    bool m_stacked = false;
    int m_forcedJoinIn = 0;
    bool m_tinted1 = false;
    int m_roomShown = -1; // the lobby room last told to the scripts (CbLobbyRoom), Versus.cpp update
    bool m_tinted2 = false;
    int m_lobbyStartIn = 0;    // KHY_OPTION_LOBBY=start: frames until Start
    bool m_fromLobby = false;  // started from the lobby: the players wear the colours they picked
    int m_rerolls = 0;    // presses of the lobby's "Roll again" (the Random map's new seed; cblobby.rerolls)
    std::array<int, 2> m_lastMain{ -1, -1 }; // the seats' main colours last frame (keepTeamsApart: which way a pick moved)
    int m_lastFoes = 0;
    int m_walkingOut = 0; // frames left for the lobby room's walk-out (cblobby.done ends it)
};

} // namespace chaos
