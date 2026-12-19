#pragma once

// The `scripts` role of khy_server (issue #43, docs/SERVER_HOSTING.md
// "Scripts"): a game's server scripts run headless, with no GPU and no
// player of the server's own. The same sandboxed ScriptVM as in a game
// (khy/ScriptVM.h), with the bindings that make sense on a server:
//
//   khy.*       log, time, dt
//   physics.*   box, sphere, remove, position, velocity, setVelocity,
//               impulse, raycast, count          (a build with Jolt)
//   net.*       role() = "server", isServer() = true, connected(),
//               playerId() = 0, players(), send(name, data [, player]),
//               table(name) / watch(name, filter, fn): synced tables
//               (khy/ScriptTables.h),
//               handle(name, fn): answers the players' net.call
//               (khy/ScriptCalls.h). A handler's sends, spawns, removes,
//               kicks, scores and store writes happen only if it
//               succeeds; a refusal or an error undoes them (and its
//               synced table changes).
//   server.*    name(), say(text), kick(player, reason), score(board,
//               player, score), top(board [, n])
//   rules.*     the game's rules (khy/RulesScript.h): game_rules.json in
//               the scripts folder, plus what scripts add; a net.handle
//               handler refuses a claim with `if not rules.check(facts)`
//   store.*     save, load, add, remove, keys: the server's store, in the
//               game's own collection, as a host's scripts save
//               (khy/ScriptStore.h; docs/SCRIPTING.md "Saving")
//
// What a script spawns is replicated as the in-game host does it
// (docs/NETWORKING.md "Spawned objects"): every client builds its own
// copy from a small description, late joiners get the ones still there,
// and dynamic bodies travel in snapshots. Players are kinematic capsules
// in the server's world, so they push what scripts spawn.
//
// Which files run: sv_*.lua and sh_*.lua, in name order (the realms of
// docs/SCRIPTING.md). Other scripts are the players' (UI, camera, input)
// and don't load here. Hooks: Init, Think(dt), Tick(dt, tick),
// Contact(c), NetMessage(name, data, from), PlayerJoin(id, name),
// PlayerLeave(id, name), Shutdown, Break(id).
//
//   breakable.* box, remove, broken, pieces, count, blast: pre-cut boxes
//               that break on the server's Jolt world (khy::ScriptBreakables,
//               docs/BREAKABLES.md "Without FEMFX"); every player builds the
//               same box, and its copy breaks along the bonds the server's
//               broke (docs/NETWORKING.md "Breakables"). Players' games
//               need to be built without FEMFX for those (the FEMFX kind
//               isn't on the server).
//
// Built with KHY_ENABLE_NET and Lua.

#include "khy/RulesScript.h"
#include "khy/ScriptCalls.h"
#include "khy/ScriptStore.h"
#include "khy/ScriptTables.h"
#include "khy/ScriptVM.h"
#include "khy/net/NetSession.h"
#include "khy/net/ScriptSpawns.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {
class RigidWorld;
class ScriptBreakables;
}

namespace khy::server {

class Leaderboard;

// The scripts a game server runs, with the parts they may reach.
class ServerScripts {
// What the scripts may reach: the physics world, players and more.
public:
    // Everything else the scripts may reach; null = that part is absent.
    struct Services {
        RigidWorld* world = nullptr;             // physics.* (stepped by the caller)
        Leaderboard* leaderboards = nullptr;     // server.score / server.top
        std::string serverName;
        storage::Store* store = nullptr;         // store.* (the server's store)
        std::string game;                        // whose collection in it ("lua.<game>")
        // Called to remove a player, with a reason.
        std::function<void(uint8_t id, const std::string& reason)> kick;
    };

    ServerScripts(std::string folder, net::NetServer& net, Services services);
    ~ServerScripts();
    ServerScripts(const ServerScripts&) = delete;
    ServerScripts& operator=(const ServerScripts&) = delete;

    // Loads the folder's server scripts. A script that fails is reported
    // and skipped (the others still run); false only when the folder
    // can't be read at all.
    [[nodiscard]] bool load(std::string* error = nullptr);
    // Once per server tick, before the world steps: the Tick hook and the
    // players' capsules.
    void tick(float dt, uint64_t tickIndex);
    // After the world stepped: Contact hooks, timers, net messages, Think,
    // and the replicated bodies for the next snapshot.
    void update(double now, float dt);
    void shutdown(); // Shutdown hook, then everything the scripts made goes

    // World saves (DedicatedServer's worldSave, docs/SERVER_HOSTING.md
    // "Saves"). Each spawn has a key: its script's file name and how many
    // that script had spawned before it ("sv_level.lua#3").
    //   saveWorld()     what the scripts spawned and is still there: its
    //                   description, where it lies and how it moves, and
    //                   for a breakable the bonds that broke and where its
    //                   pieces lie (JSON).
    //   restoreWorld()  before load(): a spawn whose key is in the save
    //                   takes its saved state (the crate lies where it
    //                   lay, the wall is broken as it was); saved objects
    //                   no script spawns again by the end of Init (what
    //                   players built during play) are rebuilt for their
    //                   script, which gets the Restore(id, kind, key) hook.
    std::string saveWorld() const;
    [[nodiscard]] bool restoreWorld(const std::string& json, std::string* error = nullptr); // false: not a world save
    size_t restoredCount() const { return m_restoredCount; } // spawns that took their saved state

    // From the server: a player came or went; a script message or call
    // arrived (kinds script_net::kScriptEvent, kScriptCall, and the synced
    // tables' net::kTableSubscribe / kTableUnsubscribe).
    void playerJoined(uint8_t id, const std::string& name);
    // Drops the player's watches and capsule, then runs PlayerLeave(id, name).
    void playerLeft(uint8_t id);
    // Routes a call or table message; a script message (name \0 value) waits for the NetMessage hook.
    void netMessage(const net::GameEventMsg& e);

    // Console: "scripts" (their state), "reload [file]", "lua <code>".
    std::string command(const std::string& cmd, const std::string& arg);

    // What the server's log shows (print, khy.log, errors).
    std::function<void(const std::string& line)> log;
    std::function<void(const std::string& line)> warn;

    size_t maxBodiesPerScript = 2000;
    size_t maxMessagesWaiting = 256;
    int maxContactsPerTick = 32;

    // The script engine.
    ScriptVM& vm() { return *m_vm; }
    // How many bodies there are.
    size_t bodyCount() const { return m_bodies.size(); }
    ScriptBreakables* breakables() { return m_breakables.get(); } // null without a world
    std::vector<std::string> scripts() const; // loaded file names

private:
    // A body a script spawned: who made it, its net id, save key and spawn description.
    struct Body {
        uint32_t id;
        std::string source;
        uint16_t netId = 0;
        bool dynamic = true;
        std::string key;              // world saves
        std::vector<uint8_t> desc;    // script_net::BodySpawn
        uint16_t group = 0;
    };
    // Adds the body to the world (its saved state when the key is in the
    // save) and spawns it on every client; 0 when it can't.
    uint32_t spawnBody(const script_net::BodySpawn& d, uint16_t group, const std::string& source, const std::string& key);
    // The save key of the script's next spawn: "<file>#<count>".
    std::string nextKey(const std::string& source);
    // Gives a body or breakable box its saved state (place and speed; broken bonds), once.
    void applySaved(uint32_t boxOrBody, bool box, const std::string& key);
    void rebuildRestLeft();                  // after Init: saved objects no script spawned again
    void bind();           // khy.log/time/dt, net.* and server.*
    void bindPhysics();    // physics.* and character.* (needs the world)
    void bindBreakables(); // breakable.*, its boxes spawned and saved like bodies
    void sendBreaks();                       // borders the server's boxes broke since last time
    void release(const std::string& source); // everything `source` made
    // Runs a net.call handler all or nothing (ScriptCalls::Link::atomically).
    bool runAtomically(const std::function<bool()>& run);
    // What a script does to the world outside: now, or, inside a call,
    // once the call succeeded.
    void effect(std::function<void()> f);
    // A kinematic capsule follows each solid player, so script bodies bump into them.
    void syncCapsules(float dt);
    void report();                           // new VM errors -> warn
    // A free spawn id from 0x8000 up (wraps, skipping ids in use); 0 when all are taken.
    uint16_t nextNetId();

    std::string m_folder;
    net::NetServer& m_net;
    Services m_services;
    ScriptRules m_rules; // rules.*: game_rules.json and what the scripts add (before m_vm: its unload hook reaches them)
    std::unique_ptr<ScriptVM> m_vm;
    std::unique_ptr<ScriptStore> m_store;
    std::unique_ptr<ScriptCalls> m_calls;
    std::unique_ptr<ScriptTables> m_tables;
    // Inside a net.call handler (runAtomically): what waits for success,
    // and what to undo on failure.
    bool m_inCall = false;
    std::vector<std::function<void()>> m_held;
    std::vector<uint32_t> m_spawnedInCall;
    std::vector<uint32_t> m_boxesInCall;
    std::unique_ptr<ScriptBreakables> m_breakables;
    std::map<uint16_t, size_t> m_sentBorders; // box network id -> broken bonds sent
    std::map<uint32_t, std::string> m_boxKeys;  // box id -> world save key
    std::map<std::string, uint32_t> m_spawnCount; // script file -> spawns so far (the keys)
    std::map<std::string, std::string> m_restore; // key -> its saved state (JSON), until a spawn takes it
    size_t m_restoredCount = 0;
    std::string m_pendingKey;                     // a rebuilt box keeps its old key
    std::unique_ptr<Leaderboard> m_boardsBefore;
    std::vector<std::string> m_files;
    std::vector<Body> m_bodies;
    struct Walker { uint32_t id; std::string source; }; // character.spawn (RigidWorld::CharacterId)
    std::vector<Walker> m_walkers;
    size_t maxCharactersPerScript = 64; // budget: a spawn loop can't take down the server
    std::map<uint8_t, std::string> m_names;   // players here
    std::map<uint8_t, uint32_t> m_capsules;   // player -> kinematic capsule body
    struct Message { std::string name, data; uint8_t from; }; // a script message waiting for NetMessage
    std::vector<Message> m_inbox;
    uint16_t m_nextNet = 0x8000;              // spawn ids, as NetModule::kFirstSpawnId
    size_t m_errorsSeen = 0;
    double m_time = 0.0;
    float m_dt = 0.0f;
    bool m_inited = false;
};

} // namespace khy::server
