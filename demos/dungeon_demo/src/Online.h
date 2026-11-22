#pragma once

// Task 181: online co-op in the dungeon, a friend on another PC (docs/NETWORKING.md, README.md
// "Online").
//
// The engine's networking does the carrying (kke::NetModule): host or join from the title menu
// (Play > Host online; friends hosting show up there as "Join <name>"), or KKE_NET=host /
// KKE_NET=join:ADDRESS. This module only says what a dungeon player is on the wire and draws the
// others:
//
//   You         every frame your feet, speed, facing and what the body is doing (walking, in the
//               air, climbing) go out as a NetPlayerState; `extra` carries what you hold (the
//               torch, a weapon) and the script's own bits (torch out, guard up and its side).
//               A second player on your screen (task 179's split screen) goes out as a player of
//               their own (NetModule's local players).
//   The others  each gets a starter body here (RemoteBody: games/template/PlayerModule driven by
//               `drive`): it walks, runs and jumps to where the network says, at that speed, so
//               its feet plant and it climbs stairs like yours. More than 2.5 m off (a respawn, a
//               lost second) it jumps there. Up to three others: four players.
//   The host    owns the world. The script (scripts/dungeon.lua, "online") sends the host's world
//               (layout, seed, which lamps burn, the door, the gems, the torch) to a joiner, asks
//               the host before lighting, opening or picking anything up, and the host's word goes
//               out to everyone. The crates break along the host's cuts (replicateCrates); the
//               sparring partner is the host's (scripts/sparring.lua): it goes out as one of the
//               host's players (a bot slot, like the sea demo's enemy ships), its hits are decided
//               there, with a short history of where it stood for a friend's lag.
//
// Lua gets an `online` table (dungeon.lua and sparring.lua use it):
//   online.state()                  -> "offline", "host" or "client" (and connected or not)
//   online.setHeld(kind, flags [, slot])  what this screen's player 1 (slot 0) or 2 (slot 1) holds
//                                    (0 nothing, 1 the torch, 2 a weapon) and 8 bits of the script's own
//   online.remotes()                -> { {id, name, pos, facing, speed, held, flags, top, head, body, character}, ... }
//   online.hold(id, model [, {grip}]) / online.hold(id, nil)   the remote body's hand
//   online.strike(id, clips [, {rate, mirror, hitAt}]), online.endStrike(id)   its arms
//   online.option(name)             -> has, value: the host's world option (layout, seed, spar) once joined
//   online.adopt(options [, force]) client: build the host's world (the scripts load again when it differs,
//                                    or the first time with force)
//   online.setWorld(options)        host: the options this world was built with
//   online.replicateCrates(ids)     the level's breakable boxes, in the same order everywhere
//   online.bot(slot, {pos, facing, state, flags, speed} | nil)   host: one of the host's own characters
//                                    (the sparring partner) as a network player, slot 2..7
//   online.playerId([slot])         -> this screen's player's id in the game (0 offline)
//   online.stepAside([slot])        this screen's player was just put somewhere: a free spot beside it if
//                                    someone stands there (teleports do it by themselves). A joiner calls
//                                    it once it stands in the host's world: until then the host doesn't
//                                    see it (else after 10 s)
//   online.onHeld(fn)               fn(id, top, head, raise) each frame a friend's body holds something,
//                                    right after the body placed it (as player.onHeld: their torch's flame
//                                    sits on it, not where the hand was a frame ago); nil stops it
//
// Developer switches: KKE_NET_NAME=<name>; KKE_OPTION_NETLOG=1 logs every remote body's error
// against the network once a second.
#include "PlayerModule.h"

#include "kke/Module.h"
#include "kke/net/Protocol.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kke {
class NetModule;
class ScriptModule;
class GameShellModule;
} // namespace kke

namespace dungeon {

class PartnerModule;

// A friend's player on another PC, drawn here (one module type per slot: Application keeps one
// module per type).
class RemoteBody : public starter::PlayerModule {
public:
    RemoteBody() {
        inputPlayer = 99; // no devices of its own: `drive` moves it
        deferStart = true;
        solidToCharacters = true; // task 181b: friends bump into each other, never pass through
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

class OnlineModule : public kke::Module {
public:
    static constexpr int kBodies = 3; // others drawn here: 4 players in all
    const char* name() const override { return "Online"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing itself
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void shutdown() override;

private:
    struct Remote {
        uint8_t id = 0;
        int body = -1; // index into m_bodies, -1 none free
        std::string name, character;
        kke::net::NetPlayerState state;
        uint8_t held = 0, flags = 0, health = 0;
        bool fresh = true; // not placed yet
        kke::ModelModule::ModelId holding = 0;
    };
    void registerLua();
    void sendLocal(float dt);
    void receiveRemotes();
    void drive(int body, kke::Locomotion::Input& in, float dt);
    Remote* remoteOf(uint8_t id);
    void setupMenus();
    void logErrors(float dt);
    // Task 181b: nobody stands in anybody. Where every other body is on this screen (the friends'
    // bodies, the network's word for them, your split-screen partner), and a free spot near `at`
    // (`self` left out) that is at least kApart from all of them, on the floor, not through a wall.
    std::vector<glm::vec3> othersThan(const void* self) const;
    bool clearOfOthers(const glm::vec3& at, const void* self) const;
    std::optional<glm::vec3> freeSpotNear(const glm::vec3& at, const glm::vec3& facing, const void* self) const;
    void keepClear(float dt);

    kke::Application* m_app = nullptr;
    kke::NetModule* m_net = nullptr;
    kke::ScriptModule* m_scripts = nullptr;
    starter::PlayerModule* m_player = nullptr;
    PartnerModule* m_partner = nullptr;
    std::array<RemoteBody*, kBodies> m_bodies{};
    std::array<int, kBodies> m_bodyOwner{}; // remote id + 1 using the body, 0 free
    std::map<uint8_t, Remote> m_remotes;
    struct Local {
        uint8_t held = 0, flags = 0;
        glm::vec3 last{0.0f};
        bool hasLast = false;
        bool added = false; // slot 1: NetModule knows the second player
        bool checkClear = true; // a teleport (or the start): move off anyone standing there
    };
    std::array<Local, 2> m_local{};
    std::map<int, bool> m_bots; // slot -> in use
    std::map<std::string, std::string> m_world; // host: the options this world was built with
    std::map<std::string, std::string> m_hostWorld; // client: the host's (once adopted)
    bool m_adopted = false;
    bool m_reloadPending = false;
    bool m_wasOnline = false;
    // Task 181b: a joiner sends nothing until it stands in the host's world, clear of everyone
    // already in (the host makes its body where the first state says): placed once the script says
    // so (online.stepAside), or after 10 s.
    bool m_placed = false;
    bool m_scriptPlaced = false; // online.stepAside was called (the script stands in the host's world)
    float m_placeWait = 0.0f;
    float m_logTimer = 0.0f;
    bool m_logErrors = false;
    float m_closest = 1e9f; // NETLOG: the two bodies closest together since the last line
    int m_onHeldRef = 0; // online.onHeld
    std::string m_onHeldSource;
};

} // namespace dungeon
