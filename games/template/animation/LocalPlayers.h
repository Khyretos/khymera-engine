#pragma once
// Several players on one screen (G517): players 2 to 4 as more of the shared player (PlayerModule), each on its own
// input devices with its own camera, the window split for them (khy::splitScreen), and the Lua `players` table.
// Generalises the two-player code of the dungeon demo (Coop.cpp, task 179) and Chaos Buddies (Versus.cpp).
//
// A game adds them after its PlayerModule:   starter::addLocalPlayers(app, 4);
// With a khy::LobbyModule in the game, a controller pressing A (or Enter, when player 1 took a controller) joins as
// the next player; without one, players.join() (Lua) or join() (C++) brings one in on no device (it stands still).
//
// Lua:
//   players.count()            -> how many play now (1 .. 4)
//   players.max()              -> how many may play (addLocalPlayers' max)
//   players[i]                 -> player i's table, the whole player.* API (players[1] is `player`); nil until joined
//   players.view(i)            -> x, y, w, h: player i's part of the window (0..1, top left), for a HUD or a minimap
//   players.join()             -> the index of a player brought in on no device (nil: no room)
//   players.leave(i)           -> player i (2 .. count) out; the window splits again
//   players.split(on)          -> false: one view (player 1's: a lobby, a cut scene); true: split again
//   hook "PlayerJoined" (i), "PlayerLeft" (i)
// Developer switches: KHY_OPTION_PLAYERS=<n> brings n-1 players in at the start (standing, for pictures);
// KHY_OPTION_SPLIT=stacked puts two players one above the other.
#include "PlayerModule.h"

#include "khy/Module.h"
#include "khy/Viewports.h"

#include <array>
#include <functional>

namespace khy {
class InputModule;
class LobbyModule;
} // namespace khy

namespace starter {

// Players 2 to 4: the shared player as a type of its own each (the app keeps one module per type).
template <int N>
class LocalPlayer : public PlayerModule {
public:
    static_assert(N >= 2 && N <= 4, "players 2 to 4");
    LocalPlayer() {
        inputPlayer = N - 1;
        deferStart = true; // made when they join
        solidToCharacters = true;
    }
    const char* name() const override {
        static const char* const names[] = { "Player2", "Player3", "Player4" };
        return names[N - 2];
    }
};

// Joins, leaves, the split views and the `players` Lua table for the players on this screen.
class LocalPlayersModule : public khy::Module {
public:
    static constexpr int kMax = 4; // khy::splitScreen's and the renderer's views (kMaxViews)

    explicit LocalPlayersModule(int maxPlayers = kMax);
    const char* name() const override { return "LocalPlayers"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void shutdown() override;

    // Called as a player comes in (index 1 .. 3; 0 is player 1), before the "PlayerJoined" hook: a game's own tuning,
    // its colours. Set it before the first join.
    std::function<void(PlayerModule& player, int index)> onJoin;
    // Two players one above the other (else side by side).
    bool stacked = false;

    // How many play now (1 .. maxPlayers()).
    int count() const;
    // How many may play.
    int maxPlayers() const { return m_max; }
    // Player `index` (0 = player 1); nullptr past maxPlayers().
    PlayerModule* player(int index) const;
    // Whether player `index` is in.
    bool in(int index) const;
    // Brings the next player in on `inputPlayer`'s devices (-1: a new input player on no device, standing still).
    // Returns its index, or -1 when all are in.
    int join(int inputPlayer = -1);
    // Takes player `index` (1 ..) out of the world (PlayerModule::park).
    void leave(int index);
    // false: one view, player 1's (a lobby, a cut scene); true (the default): one view per player in.
    void setSplit(bool on) { m_split = on; }
    // Player `index`'s part of the window now (the whole window while one plays or the split is off).
    khy::ViewRect view(int index) const;

private:
    void registerLua();
    void updateViews();
    glm::vec3 freeSpot(float* yaw) const;

    khy::Application* m_app = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::LobbyModule* m_lobby = nullptr;
    std::array<PlayerModule*, kMax> m_players{};
    std::array<bool, kMax> m_noDevice{}; // joined on no device (join(-1)): back in on the same input player
    int m_max = kMax;
    bool m_split = true;
    bool m_firstFrame = true;
    int m_pendingJoins = 0;   // lobby joins waiting for the next frame
    int m_forcedJoins = 0;    // KHY_OPTION_PLAYERS: standing players still to bring in
    int m_forcedIn = 0;       // frames until they come
    int m_lastViews = -1;     // how many views were set last frame
};

// Adds players 2 .. maxPlayers (LocalPlayer<2..4>) and the LocalPlayersModule to `app` (after its PlayerModule).
LocalPlayersModule& addLocalPlayers(khy::Application& app, int maxPlayers = LocalPlayersModule::kMax);

} // namespace starter
