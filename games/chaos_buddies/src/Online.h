#pragma once

// Chaos Buddies online: a friend on another PC plays against you (docs/NETWORKING.md).
// Learned from the dungeon demo's online co-op (demos/dungeon_demo/src/Online.*, task 181) and
// trimmed to what a match needs; the engine's khy::NetModule carries everything.
//
// Host from the title menu (Play > Host online; friends see "Join <name>" on theirs), or
// KHY_NET=host / KHY_NET=join:ADDRESS. The host plays red, everyone who joins plays blue
// (scripts/online.lua).
//
//   You         every frame your feet, speed, facing and what the body is doing go out as a
//               NetPlayerState; `extra` carries what you hold (cbnet.setHeld). Player 2 on your
//               own screen (split screen, Versus.h) goes out as a player of their own.
//   The others  each gets a CB body here (RemoteBody: PlayerModule driven by `drive`), walking
//               where the network says at that speed; more than 2.5 m off it jumps there.
//   The host    owns the bases' walls and houses (cbnet.replicate): their pieces break along
//               the host's cuts everywhere. Slaps, shots and blasts go to every PC as messages
//               (scripts/online.lua), each PC moves its own people.
//
// Lua gets a `cbnet` table (not `online`: that one is the dungeon demo's) (scripts/online.lua):
//   cbnet.state()                 -> "offline" | "host" | "client", connected
//   cbnet.playerId([slot])        -> this screen's player's id in the game (0 offline)
//   cbnet.setHeld(kind [, flags [, slot]])  what this screen's player 1 (slot 0) or 2 holds (an
//                                     item number the script picks, 0 nothing)
//   cbnet.remotes()               -> { {id, name, pos, facing, speed, held, flags, top, head, body}, ... }
//   cbnet.hold(id, model [, {grip, radius}]) / cbnet.hold(id, nil)
//   cbnet.strike(id, clips [, {rate, mirror, hitAt}]), cbnet.endStrike(id)
//   cbnet.stepAside([slot])       this screen's player was just put somewhere: a free spot beside
//                                     it if someone stands there. A joiner calls it once it stands
//                                     at its spawn (the host sees it from then on, else after 10 s)
//   cbnet.replicate(ids)          the shared breakables, in the same order on every PC
//
// Developer switches: KHY_NET_NAME=<name>; KHY_OPTION_NETLOG=1 logs every friend's body error
// against the network once a second.
#include "ChaosPlayer.h"
#include "LocalPlayers.h"
#include "PlayerModule.h"

#include "khy/Module.h"
#include "khy/net/Protocol.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace khy {
class NetModule;
class ScriptModule;
} // namespace khy

namespace chaos {

using BlueModule = starter::LocalPlayer<2>; // player 2 on this screen (the same alias as Versus.h)

// A friend's player on another PC, drawn here (one module type per slot: Application keeps one
// module per type).
class RemoteBody : public starter::PlayerModule {
public:
    RemoteBody() {
        inputPlayer = 99; // no devices and no screen of its own: `drive` moves it
        deferStart = true;
        solidToCharacters = true; // bodies bump, never pass through
        chaos::tuneChaosPlayer(*this);
    }
};
template <int N>
class RemoteBodySlot : public RemoteBody {
public:
    const char* name() const override {
        if constexpr (N == 0) return "Remote 1";
        else if constexpr (N == 1) return "Remote 2";
        else return "Remote 3";
    }
};

class OnlineModule : public khy::Module {
public:
    static constexpr int kBodies = 3; // others drawn here: 4 PCs
    const char* name() const override { return "Online"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing itself
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void shutdown() override;

private:
    struct Remote {
        uint8_t id = 0;
        int body = -1; // index into m_bodies, -1 none free
        std::string name, character;
        khy::net::NetPlayerState state;
        uint8_t held = 0, flags = 0;
        bool fresh = true;
        khy::ModelModule::ModelId holding = 0;
        khy::ModelModule::InstanceId tinted = 0; // the body given its team's colour
        glm::vec3 tintedMain{-1.0f};             // and that colour (the host's colours can come after: paint again)
    };
    struct Local {
        uint8_t held = 0, flags = 0;
        glm::vec3 last{0.0f};
        bool hasLast = false;
        bool added = false;      // slot 1: NetModule knows player 2
        bool checkClear = true;  // a teleport (or the start): move off anyone standing there
    };
    void registerLua();
    void setupMenus();
    static bool away(const glm::vec3& feet);
    void sendLocal(float dt);
    void receiveRemotes();
    void drive(int body, khy::Locomotion::Input& in);
    Remote* remoteOf(uint8_t id);
    std::vector<glm::vec3> othersThan(const void* self) const;
    bool clearOfOthers(const glm::vec3& at, const void* self) const;
    std::optional<glm::vec3> freeSpotNear(const glm::vec3& at, const glm::vec3& facing, const void* self) const;
    void settle(starter::PlayerModule& p, Local& l, int slot);
    void keepClear(float dt);
    void logErrors(float dt);
    void goneOffline();
    void tintTeams(bool online);
    void showJoinCode(); // hosting with a relay: the code under the lobby's title
    void paintSide(khy::ModelModule& models, khy::ModelModule::InstanceId body, bool blue);

    khy::Application* m_app = nullptr;
    khy::NetModule* m_net = nullptr;
    khy::ScriptModule* m_scripts = nullptr;
    starter::PlayerModule* m_player = nullptr;
    BlueModule* m_p2 = nullptr;
    std::array<RemoteBody*, kBodies> m_bodies{};
    std::array<int, kBodies> m_bodyOwner{}; // remote id + 1 using the body, 0 free
    std::map<uint8_t, Remote> m_remotes;
    std::array<Local, 2> m_local{};
    bool m_wasOnline = false;
    bool m_placed = false;       // a joiner: the host sees it (cbnet.stepAside, or after 10 s)
    bool m_scriptPlaced = false;
    float m_placeWait = 0.0f;
    khy::ModelModule::InstanceId m_tintedSelf = 0;
    bool m_selfBlue = false;
    glm::vec3 m_selfMain{-1.0f};
    glm::vec3 sideMain(bool blue) const; // the team's main colour now (Versus), or -1s without Versus
    static constexpr uint8_t kHostId = 0; // the host's own player is id 0 (khy/net/NetSession.h): its body is red here
    std::string m_shownCode; // the join code the lobby shows ("" none)
    bool m_logErrors = false;
    float m_logTimer = 0.0f;
};

} // namespace chaos
