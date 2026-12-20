#pragma once

#include "khy/server/RunVerifier.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy::server {

// What a khy_server runs with (docs/SERVER_HOSTING.md "Run one"). Layers,
// later winning: defaults, server.json, KHY_SERVER_* environment
// variables (Docker), command-line flags. Nothing here ever writes the
// file back: what the owner typed stays as they typed it.
struct ServerConfig {
    std::string name = "Khymera server";
    std::string game = "khy";          // clients of another game are turned away (NetConfig::gameId)
    uint16_t port = 27960;             // UDP, the game
    uint16_t maxPlayers = 16;
    std::string password;              // "" = anyone may join
    std::string motd;                  // shown to each player who joins
    std::vector<std::string> roles{ "players" };
    std::string scene;                 // a assets/scenes/*.json whose collision the physics role loads
    std::string scripts = "scripts";   // the scripts role: folder with the game's sv_*.lua / sh_*.lua
    std::string saveDir = "save";      // access.json, leaderboards.json, saves
    std::vector<std::string> directories; // "host:port" of directories to register with (public servers)
    bool isPublic = false;             // "public": register with `directories`
    uint16_t directoryPort = 27950;    // UDP, when this server has the directory role
    std::string directoryHost;         // directory role: this machine's public name, for servers on its own network (row 83)
    std::string relay;                 // "host[:port]" of a relay: players join by code, no port forwarding
    std::string relayName;             // "host[:port]" join codes end in, when players reach the relay by another name than
                                       // this server does (the kit: relay:27970 inside, play.example.org outside); "" = relay
    uint16_t relayPort = 27970;        // UDP, when this server has the relay role
    uint16_t relaySlots = 64;          // relay role: players relayed at once, each on a port above relayPort
    uint16_t tickRate = 60;            // server updates per second
    std::string storage;               // where the server keeps data (docs/STORAGE.md); "" = sqlite:<saveDir>/server.db
    bool clientScores = false;         // leaderboard: players may send their own scores (easy to cheat; see the docs)
    bool browsers = true;              // also take browser players: WebSocket on TCP `port` (docs/SERVER_HOSTING.md "Browser players")
    uint16_t interestRadius = 0;       // metres: each player is sent only the players and bodies this near (0 = everyone; row 81)
    bool playerDeltas = false;         // players go to each client as deltas against what it acked (row 81, protocol 13)
    bool fogOfWar = false;             // physics: each player is only sent the players they could see or hear (docs/ANTI_CHEAT.md)
    bool worldSave = true;             // scripts: what they spawned (where it lies, what broke) survives a restart (docs/SERVER_HOSTING.md "Saves")
    bool returnPlayers = true;         // a returning player starts where they left
    // Shared leaderboards (docs/SERVER_HOSTING.md "Shared leaderboards"):
    // "host[:port]" of the server whose leaderboard role this one uses
    // (its scores go there, its players' questions are answered from
    // there). serviceKey: a secret both servers have; a leaderboard server
    // with one takes scores from game servers that know it. Never printed.
    std::string leaderboardServer;
    std::string serviceKey;
    uint16_t backups = 5;              // copies of the store kept in <saveDir>/backups (0 = none); the oldest goes
    uint16_t backupMinutes = 60;       // how often one is made (and one on stop)
    // leaderboard: boards that only take verified runs, and the game that
    // verifies them (server.json "verify"; docs/SERVER_HOSTING.md "Verified runs").
    VerifySettings verify;
    // crashes role: crash reports players' games send (server.json "crashes"; docs/CRASH_REPORTS.md).
    struct CrashSettings {
        size_t maxFileKB = 4096;  // one report or minidump
        size_t maxTotalMB = 1024; // all of <saveDir>/crashes: past it, new ones are refused
    } crashes;

    // True when the server has the role.
    bool hasRole(const std::string& role) const;
    // Players join (UDP `port`) when any of players, physics, leaderboard
    // scripts or crashes is on; a directory or a relay alone has no players.
    bool hasGameSocket() const;

    // Each returns false and appends "where: what" lines to `errors` for
    // what it couldn't use; what it could use is applied either way.
    [[nodiscard]] bool loadJson(const std::string& text, std::vector<std::string>& errors);
    bool loadFile(const std::string& path, std::vector<std::string>& errors); // a missing file is fine: defaults
    // KHY_SERVER_NAME, _GAME, _PORT, _MAX_PLAYERS ... from `getenv` (empty = unset).
    bool applyEnv(const std::function<const char*(const char*)>& getenv, std::vector<std::string>& errors);
    // argv without the program name: --name X --port N --max-players N
    // --password X --game X --roles a,b --scene X --save-dir X --public
    // --directory host:port (repeatable) --directory-port N --client-scores --fog-of-war --storage URL
    // --scripts DIR --relay host[:port] --relay-port N --relay-slots N --backups N --backup-minutes N
    // --no-world-save --no-return --leaderboard-server host[:port] (the key: server.json or KHY_SERVER_SERVICE_KEY only)
    // --config path
    // (read by the caller first) --help.
    bool applyArgs(const std::vector<std::string>& args, std::vector<std::string>& errors);
    // The whole thing sane together (ports, roles known, a physics role
    // with a scene that exists is the caller's to check).
    bool validate(std::vector<std::string>& errors) const;
    // Multi-line summary for the log; the password as *** .
    std::string describe() const;

    // The roles a server knows.
    static const std::vector<std::string>& knownRoles();
    // Help text for the command line.
    static std::string usage();
};

// "host:port" -> parts (IPv4, names). False when it isn't one.
bool splitHostPort(const std::string& s, std::string& host, uint16_t& port);

} // namespace khy::server
