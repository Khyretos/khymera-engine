#pragma once
#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Chaos Buddies MVP 1.11b: two players on one screen, red against blue
// (docs/SPEC.md, TASKS 1.11b, DECISIONS D24). Learned from the dungeon demo's
// local co-op (demos/dungeon_demo/src/Coop.*, task 179): the same lobby join
// and split screen, but player 2 is an opponent on the blue team.
//
// Player 1 is the usual player (keyboard and mouse, or the first controller).
// A second controller pressing A joins as player 2 (blue); the rival AI then
// steps aside (scripts/rival.lua). So does Enter when player 1 took a pad.
//
// Players 2 to 4 are the engine's local players (G517, games/template/animation/LocalPlayers.h): players[i] in Lua has
// the whole player.* API on that player's own devices (scripts/_people.lua makes people p2 .. p4 of them). This module
// decides when they come in and on which team:
//   * a controller joining in the lobby comes in when the match starts (one shared view until then); players 2 and 4
//     play the other team, player 3 player 1's [theory: 1+3 against 2+4]
//   * a controller joining while a match runs plays on player 1's team (Kees 2026-12-10)
//   hook "CbPlayerJoined" (i, sameTeam) as player i comes in (after the engine's "PlayerJoined" (i))
// Lua: cbplayers.sameTeam(i) -> true when player i plays on player 1's team; cbplayers.camera(i) -> position, forward.
//
// Developer switch: KHY_OPTION_COOP=<n> brings players 2 .. n in at the start (on no device: they stand still, for
// pictures). KHY_OPTION_SPLIT=stacked puts two views one above the other (LocalPlayers).
#include "ChaosPlayer.h"
#include "LocalPlayers.h"
#include "PlayerModule.h"

#include "khy/Module.h"
#include "khy/Teams.h"

namespace khy {
class InputModule;
class LobbyModule;
class TeamsModule;
} // namespace khy

namespace chaos {

// Player 2: the engine's local player 2 (G517), tuned as every Chaos Buddies body (main.cpp); Online.cpp sends it too.
using BlueModule = starter::LocalPlayer<2>;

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
    // Start in the lobby: the room's walk-out, then the match (also a friend's join code taking you there, Online.cpp)
    void startFromLobby();
    // The line under the lobby's title: the host's join code line (Online.cpp; "" when not hosting), else the
    // controller line only while a pad is plugged in (G842: a phone has none to press A on). Shown from update().
    void setHostLine(std::string line) { m_hostLine = std::move(line); }

private:
    void showTitleLine(); // the line above, when it changed
    std::string m_hostLine;
    std::string m_titleLine = "-"; // shown last ("-": nothing yet)
    size_t ownTeam() const;
    void paintPlayers();
    // Each team's colours as palette indices {main, trim} (Kees 2026-12-05): team 0 (red, player 1's) the colours
    // player 1 picked; team 1 (blue) player 2's when they joined, else the lobby's "Other team" row (Auto: blue);
    // teams 2 and 3 (4-base maps) green and yellow. No team shares another's main colour: a clash takes the next free one.
    // up to 8 teams (G506): red, blue, green, yellow, orange, purple, pink, teal
    static constexpr int kMaxTeams = 8;
    std::array<std::array<int, 2>, kMaxTeams> teamPaints() const;
    // What the lobby picked, team by team (TeamsModule's picker): team 0 player 1's, team 1 player 2's or the "Other team"
    // row; nullopt keeps a team's default from data/teams.json
    std::vector<std::optional<khy::Teams::Pick>> lobbyPicks() const;
    // While the lobby is up: player 2 and the "Other team" row skip player 1's main colour (and player 1 skips theirs)
    void keepTeamsApart();
    void registerLua();
    // Brings the next player in (fromSeat: the next joined lobby seat's devices; else on no device, standing still);
    // false when nobody came
    bool bringIn(bool fromSeat);
    void updateViews();
    static constexpr int kLocal = starter::LocalPlayersModule::kMax; // players on this screen

    khy::Application* m_app = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::LobbyModule* m_lobby = nullptr;
    starter::PlayerModule* m_p1 = nullptr;
    starter::LocalPlayersModule* m_local = nullptr;
    bool m_firstFrame = true;
    bool m_joinPending = false; // a lobby seat joined: its player comes in once the lobby's view is gone
    bool m_joinAtStart = false; // the pending joins came with Start (or KHY_OPTION_COOP): players 2 and 4 the other team
    bool m_forcedMidMatch = false; // KHY_OPTION_COOP_AT: the forced join counts as one while the match runs
    std::array<bool, kLocal> m_sameTeam{}; // player i (from 0) plays on player 1's team
    int m_forcedJoinIn = 0;
    int m_forcedJoins = 0; // KHY_OPTION_COOP: players still to bring in on no device
    std::array<khy::ModelModule::InstanceId, kLocal> m_tinted{}; // player i's body (this instance) wears its team's colours
    int m_roomShown = -1; // the lobby room last told to the scripts (CbLobbyRoom), Versus.cpp update
    int m_lobbyStartIn = 0;    // KHY_OPTION_LOBBY=start: frames until Start
    bool m_fromLobby = false;  // started from the lobby: the players wear the colours they picked
    int m_rerolls = 0;    // presses of the lobby's "Roll again" (the Random map's new seed; cblobby.rerolls)
    std::array<int, 2> m_lastMain{ -1, -1 }; // the seats' main colours last frame (keepTeamsApart: which way a pick moved)
    int m_lastFoes = 0;
    int m_walkingOut = 0; // frames left for the lobby room's walk-out (cblobby.done ends it)
    khy::TeamsModule* m_teams = nullptr; // the palette and teams; online a joiner's host colours (cblobby.setNetTeams)
};

} // namespace chaos
