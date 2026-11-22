#pragma once

// The heart of kke_server (docs/SERVER_HOSTING.md): a headless game server
// with the roles its ServerConfig names, its access list, leaderboards and
// console commands. kke_server's main() adds the config layers, signals
// and stdin; tests drive this class directly over a LoopbackTransport.
// Built with KKE_ENABLE_NET.

#include "kke/net/NetSession.h"
#include "kke/net/Relay.h"
#include "kke/net/SecureTransport.h"
#include "kke/server/CrashInbox.h"
#include "kke/server/DirectoryNet.h"
#include "kke/server/Leaderboard.h"
#include "kke/server/RunVerifier.h"
#include "kke/server/ServerAccess.h"
#include "kke/server/ServerConfig.h"
#include "kke/storage/Store.h"

#include <functional>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace kke {
class RigidWorld;
namespace net {
class WorldMoveCheck;
class Visibility;
}
} // namespace kke

namespace kke::server {

class ServerScripts;
class RelayService;

// A game server with no window, plus the roles it can have: directory, leaderboard and relay.
class DedicatedServer {
public:
    // `transport`: the game socket (an EnetTransport in kke_server);
    // unused by a directory-only server. `assetsDir`: where the scene's
    // models are (the physics role).
    DedicatedServer(ServerConfig config, net::ITransport& transport, std::string assetsDir = {});
    ~DedicatedServer();

    // The game socket's side door for join codes (config().relay): the
    // EnetTransport in kke_server. Set before start().
    void setRawSocket(net::RawSocket* socket) { m_raw = socket; }
    // How this server reaches a shared leaderboard server
    // (config().leaderboardServer): a fresh client socket (an EnetTransport
    // in kke_server, a LoopbackTransport in tests). Set before start().
    std::function<std::unique_ptr<net::ITransport>()> serviceTransport;
    // Linked to the shared leaderboard server (config().leaderboardServer).
    bool leaderboardLinked() const { return m_linked; }
    size_t serviceCount() const { return m_services.size(); } // leaderboard server: game servers linked to it

    // Loads the save folder's files and the scene, opens the sockets.
    // false: it can't run; `errors` says why. Problems it can run with
    // (a damaged ban entry) are logged as warnings.
    bool start(std::vector<std::string>& errors);
    void update(double now);
    // Tells the players, saves, closes. Safe to call twice.
    void stop(const std::string& reason = "the server is stopping");
    bool stopRequested() const { return m_stopRequested; }

    // One console line ("help" lists them); what to print back.
    std::string command(const std::string& line);
    bool save(std::string* error = nullptr);
    // A copy of the store in <saveDir>/backups now, keeping the newest
    // config().backups; the file's path, or "" with `error`.
    std::string backup(std::string* error = nullptr);

    // What the server remembers of each player who has been here
    // (collection "players", key: the folded name; docs/SERVER_HOSTING.md "Saves").
    struct PlayerRecord {
        std::string name;               // as they last spelled it
        uint64_t firstSeen = 0, lastSeen = 0; // seconds since 1970
        uint32_t visits = 0;
        double playSeconds = 0;
        bool hasPosition = false;
        glm::vec3 position{ 0.0f };     // where they were when they left
    };
    // The record of a player by name, if one exists.
    std::optional<PlayerRecord> playerRecord(const std::string& name);

    std::function<void(const std::string& line)> log;  // info
    std::function<void(const std::string& line)> warn; // something to look at

    // The settings.
    const ServerConfig& config() const { return m_config; }
    // The game server, or null when it has none.
    net::NetServer* game() { return m_net.get(); }
    // Who may enter.
    ServerAccess& access() { return m_access; }
    // The leaderboards.
    Leaderboard& leaderboards() { return m_leaderboards; }
    RunVerifier* verifier() { return m_verifier.get(); } // verified boards (config.verify), else null
    const DirectoryService* directory() const { return m_directory.get(); }
    size_t collisionBodies() const { return m_collisionBodies; }
#if KKE_ENABLE_LUA
    ServerScripts* scripts() { return m_scripts.get(); } // the scripts role (null without it)
#endif
    RigidWorld* world() { return m_world.get(); }        // physics and scripts roles
    // Where this server keeps data (config().storage); games and future roles (#45) use it.
    storage::Store* store() { return m_store.get(); }
    DirectoryEntry directoryEntry() const; // what it tells directories
    // Every connection is encrypted (kke/net/SecureTransport.h) with this
    // server's key, kept in saveDir/server.key.
    const net::ServerIdentity& identity() const { return m_identity; }
    // "K7M-Q2P@relay.example.org" once a relay gave one; "" before.
    std::string joinCode() const;
    // A relayed player's real address, by the relay port they come from.
    std::string relayedAddress(const std::string& host, uint16_t port) const;
    const RelayService* relay() const { return m_relayService.get(); } // the relay role

private:
    void onEvent(const net::GameEventMsg& e);
    void onRunUpload(const net::GameEventMsg& e);
    void collectVerifiedRuns();
    void onCrashUpload(const net::GameEventMsg& e);
    void dropStalledCrashUploads();
    std::string playerName(int id) const;
    std::string accessPath() const;
    std::string leaderboardPath() const;
    std::string backupDir() const;
    void pruneBackups();
    void seePlayer(uint8_t id);                // joined: counts the visit
    bool saveWorld();
    void returnPlayer(uint8_t id);
    void updateLink(double now);              // game server: the shared leaderboard link
    void dropLink(double retryIn, const std::string& why);
    void sendLink(uint16_t kind, const std::vector<uint8_t>& payload);
    void onLinkEvent(const net::GameEventMsg& e);
    bool onServiceEvent(const net::GameEventMsg& e); // leaderboard server: from game servers; true = handled
    void savePlayer(uint8_t id, bool leaving); // play time and position so far
    void trackPositions();
    int findPlayer(const std::string& idOrName) const; // -1: none
    void info(const std::string& s) const { if (log) log(s); }
    void warning(const std::string& s) const { if (warn) warn(s); else info(s); }

    ServerConfig m_config;
    net::ITransport& m_transport;
    net::RawSocket* m_raw = nullptr;
    net::ServerIdentity m_identity;
    std::unique_ptr<net::SecureTransport> m_secure;       // over m_transport; the game's connections use it
    std::unique_ptr<net::RelayHost> m_relayHost;          // our join code
    std::unique_ptr<RelayService> m_relayService;         // the relay role
    std::string m_assetsDir;
    std::unique_ptr<net::NetServer> m_net;
    ServerAccess m_access;
    Leaderboard m_leaderboards;
    std::unique_ptr<DirectoryService> m_directory;
    std::unique_ptr<storage::Store> m_store;
    std::unique_ptr<DirectoryPublisher> m_publisher;
    std::unique_ptr<RigidWorld> m_world;
    std::unique_ptr<net::WorldMoveCheck> m_moveCheck;
#if KKE_ENABLE_LUA
    std::unique_ptr<ServerScripts> m_scripts;
#endif
    std::unique_ptr<net::Visibility> m_visibility; // fogOfWar
    std::unique_ptr<RunVerifier> m_verifier;
    struct RunInbox { // one player's run coming in, part by part
        std::string name, board;
        uint32_t upload = 0;
        std::vector<std::string> parts;
        size_t received = 0, bytes = 0;
        double last = 0;
    };
    std::map<int, RunInbox> m_runInbox;
    std::map<int, uint32_t> m_runRefused; // each player's last refused upload: its later parts are dropped
    struct RunPending { // a player's run being verified: one at a time
        std::string name;
        uint32_t upload = 0;
    };
    std::map<uint32_t, std::pair<int, RunPending>> m_runPending; // by RunVerifier id
    std::unique_ptr<CrashInbox> m_crashes; // the crashes role: reports players' games send
    struct CrashInboxFile { // one player's report file coming in, part by part
        std::string name, file;
        uint32_t upload = 0;
        std::vector<std::string> parts;
        size_t received = 0, bytes = 0;
        double last = 0;
    };
    std::map<int, CrashInboxFile> m_crashInbox;
    std::map<int, uint32_t> m_crashRefused;
    size_t m_collisionBodies = 0;
    struct Present {
        std::string name;
        double since = 0; // play time counted up to here
        bool hasPosition = false;
        glm::vec3 position{ 0.0f };
    };
    std::map<uint8_t, Present> m_present;
    bool m_backups = false; // on, and the store can make them
    double m_now = 0, m_nextSave = 0, m_nextBackup = 0, m_nextTrack = 0;
    double m_tickClock = -1; // the scripts role's fixed ticks: time simulated so far
    uint64_t m_tick = 0;
    bool m_started = false, m_stopRequested = false;
    // Shared leaderboards: as a game server, the link to the leaderboard server ...
    std::unique_ptr<net::ITransport> m_linkTransport;
    std::unique_ptr<net::SecureTransport> m_linkSecure;
    std::unique_ptr<net::NetClient> m_link;
    bool m_linked = false, m_helloSent = false, m_linkWarned = false, m_linkRefused = false;
    double m_nextLinkTry = 0.0, m_nextRefresh = 0.0;
    uint32_t m_nextRequest = 1;
    std::map<uint32_t, int> m_linkRequests;     // request -> player asking (-1: a refresh)
    std::vector<ServiceSubmit> m_linkQueue;     // scores while the link is down
    // ... and as the leaderboard server, the game servers linked to it.
    std::set<uint8_t> m_services;
    bool m_worldReset = false; // console "world reset": nothing more is saved this run
};

} // namespace kke::server
