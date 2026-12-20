#pragma once

#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/net/InputReplay.h"
#include "khy/net/NetSession.h"
#include "khy/net/BreakableLink.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/net/Visibility.h"
#include "khy/net/WorldMoveCheck.h"
#include "khy/server/Directory.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class RigidBodyModule;
class Locomotion;
class PhysicsModule;
namespace net { class EnetTransport; class ConditionedTransport; class SecureTransport; class TapeTransport; class RelayHost; class RelayJoin; class LocomotionReplay; }
namespace server { class DirectoryBrowser; class DirectoryWebBrowser; }

// Multiplayer for a game (docs/NETWORKING.md): host a game (your game is the
// server, you play in it), join one by address or from the LAN list, or
// stay offline. Owns the transport (ENet) and a NetServer or NetClient;
// the game tells it about its player and its bodies and draws the others.
//
//   Game each frame:  setLocalPlayer(state), then remotePlayers() to draw
//                     the others (interpolated, ~100 ms behind).
//   Bodies:           replicateBody(id) for every Jolt body that should be
//                     the same everywhere (same order on every machine).
//                     On the host they're simulated and sent; a client
//                     simulates its copies too (pushing needs no round
//                     trip) and steers them toward the host's.
//   Other players:    get a kinematic capsule in the local Jolt world, so
//                     they push crates (on the host, where it counts) and
//                     block the local player.
//   Events:           sendEvent(kind, bytes) for one-off things (a shot,
//                     a push); onEvent receives them. The host decides
//                     what to relay (relayEvent).
//   Breakables:       replicateBreakable(handle) for every FEMFX breakable
//                     of the level (same order everywhere). The host's
//                     break; a client's copies only break along the
//                     borders the host's broke, so the pieces match.
//   Spawned objects:  the host's spawn(kind, description) makes an object
//                     on every client (a server script's body or
//                     breakable: ScriptModule listens); bindSpawnedBody /
//                     bindSpawnedBreakable tie it to the local copy on
//                     both sides so it moves and breaks with the host's.
//   Movement checks:  the host refuses a client's move through a wall or
//                     a flight (khy/net/WorldMoveCheck.h) and sends it
//                     back to where it last was legitimately.
//
// Several games on one PC: hosts take the first free port from
// kDefaultPort up (16 ports), and the LAN search asks all of them.
//
//   Several players   split screen online (like Halo): addLocalPlayer(slot,
//   on one screen:    name) for each extra player at this screen, then
//                     setLocalPlayer(slot, state) each frame. Everyone else
//                     sees them as players of their own; they share this
//                     game's connection, events and voice.
//
//   Input replay:     competitive games (docs/NETWORKING.md "Input
//                     replay"): with `inputReplay` on when hosting, clients
//                     send inputs and the host runs their khy::Locomotion
//                     itself; a client's stepPlayer() predicts its own
//                     player and rewinds when the host disagrees.
//
// Every connection is encrypted (khy/net/SecureTransport.h). Join codes
// (khy/net/Relay.h): with a relay set (KHY_NET_RELAY=host[:port], or
// `relay`), hosting gets a code like K7M-Q2P that friends type instead of
// an address, and nobody has to forward a port.
//
// Internet servers: the panel asks a server directory (a khy_server with
// the directory role, docs/SERVER_HOSTING.md) for the public servers of
// this game and joins one with a click. Which directory: `directories`,
// or KHY_DIRECTORIES=host:port[,host:port].
//
// Start from the command line: KHY_NET=host | host:PORT | join:ADDRESS[:PORT] | join:CODE[@RELAY] | list | list:NAME
// (list: ask the first server directory and join the first server it lists that can be joined, or the one called NAME),
// KHY_NET_NAME=Kees, KHY_NET_PASSWORD=secret (to join one; hosting, to
// require it). Feel a bad connection on a LAN: KHY_NET_LAG=ms,
// KHY_NET_JITTER=ms, KHY_NET_LOSS=percent (also sliders in the panel).
// KHY_NET_REPLAY=1 hosts with input replay.
//
// Replays (ENG-F54, docs/DETERMINISM.md "Online games"): everything the
// session receives is recorded into the session's replay (a
// net::TapeTransport over the encrypted connection), and so is KHY_NET.
// Playing that replay, hosting and joining use the recording instead of
// the network: the other players play as they did. The clock the session
// runs on is the frames' time (Application::replayTime), so it replays too.
class NetModule : public Module {
public:
    // What this machine is in a session: on its own, hosting, or joined to a host.
    enum class Role : uint8_t { Offline, Host, Client };
    static constexpr uint16_t kDefaultPort = 27960;
    static constexpr uint16_t kPortRange = 16;

    explicit NetModule(const net::NetConfig& config = {});
    // Which transport carries the game (khy/net/TransportRegistry.h): "enet" by default. LAN search and the relay need ENet and are
    // off with another one.
    void setTransport(const std::string& name) { m_transportName = name; }
    // The transport's name now.
    const std::string& transport() const { return m_transportName; }
    ~NetModule() override;

    // "Network".
    const char* name() const override { return "Network"; }
    // Runs on the GL tier too: draws only its ImGui panel, which the GL tier shows too.
    bool drawsOnGlTier() const override { return true; }
    // Rigid bodies (replicated bodies, players' capsules) and, with FEMFX, physics (breakables); both optional.
    std::vector<ModuleDependency> dependencies() const override;
    // Finds those modules and reads the KHY_NET_* settings (name, password, relay, lag, replay, directories).
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override; // KHY_NET, once every module is ready; the LAN search (runs while paused)
    // A client steers its copies of the host's bodies; remote players' capsules follow them.
    void fixedUpdate(const FixedUpdateContext& ctx) override;
    // Runs the server list, relay and session: sends this player, receives the others, applies breaks and spawns.
    void update(const UpdateContext& ctx) override;
    // The Network panel: host, join, LAN search, the server list and the session's state.
    void renderUi() override;
    // Leaves the session.
    void shutdown() override;

    // --- sessions
    bool host(uint16_t port = 0, std::string* error = nullptr); // 0 = first free from kDefaultPort
    // `address`: an address, or a join code ("K7M-Q2P", or "K7M-Q2P@relay.example.org").
    bool join(const std::string& address, uint16_t port = kDefaultPort, std::string* error = nullptr);
    // What a player typed into a Join menu: a join code, a name or an IP,
    // with or without ":port" ("192.168.1.20:27961", "[::1]:27961",
    // "my-pc.lan"). Without a port, `port`. Empty is an error.
    bool joinTyped(const std::string& typed, uint16_t port = kDefaultPort, std::string* error = nullptr);
    // The address and port in what was typed (the code itself for a join
    // code). False when the port isn't a number from 1 to 65535.
    static bool splitTypedAddress(const std::string& typed, std::string& address, uint16_t& port);
    // Ends hosting or leaves the game (and its join code); back to offline.
    void leave();
    // Offline, Host or Client.
    Role role() const { return m_role; }
    bool authority() const { return m_role != Role::Client; } // offline or host: this game's physics is the truth
    // True while hosting, or joined and connected.
    [[nodiscard]] bool connected() const;
    // True while hosting, joining, connected or waiting to try a join again:
    // the game must keep running (a frozen game never sends or tries again).
    [[nodiscard]] bool busy() const { return m_role != Role::Offline || m_joinAgainAt >= 0.0; }
    // What the network is doing, in words (the panel's status line).
    const std::string& statusText() const { return m_status; }
    // This game's player id from the host (0: the host itself, or offline).
    uint8_t localPlayerId() const;
    // The game's id (NetConfig::gameId): only games with the same id join each other.
    const std::string& gameId() const { return m_config.gameId; }

    std::string playerName = "Player";
    // Server directories ("host:port") the panel's server list asks; the
    // first is asked unless the player types another. A game can ship its own.
    std::vector<std::string> directories;
    // Asks `directory` ("host:port") for this game's public servers; the
    // answer arrives over the next frames (directoryServers()).
    bool browseDirectory(const std::string& directory, std::string* error = nullptr);
    // The servers the last browseDirectory answered with (empty until it answers).
    const std::vector<server::DirectoryEntry>& directoryServers() const;
    // What the server list is doing, in words: "asking host:port...", "2 servers", "no answer (...)", or "" before any ask.
    const std::string& serverListStatus() const { return m_browseStatus; }
    // Joins one of directoryServers() (row 83): false with `error` when it asks for a password the player hasn't set, or the
    // join can't start. The Network panel, the game menu's Play online page and KHY_NET=list all join through this.
    bool joinListed(const server::DirectoryEntry& entry, std::string* error = nullptr);
    // True when this game can join servers over UDP (desktop, phone); false in a browser build (WebSocket only).
    static bool listJoinsOverUdp();
    // True when the player set a password to join with (NetConfig::password, KHY_NET_PASSWORD, the panel).
    bool hasJoinPassword() const { return !m_config.password.empty(); }
    // Games on the LAN and on this PC (the panel's Search LAN, for a
    // game's own menu): searchLan() asks, answers come in over the next
    // second. Offline only (hosting or joining stops the search).
    struct LanGame {
        std::string address;
        uint16_t port = 0;
        std::string hostName, players; // "2/8"
        bool ours = false;             // this game (the others can't be joined)
    };
    // Starts looking for games on the local network.
    void searchLan();
    // True while looking.
    bool searchingLan() const;
    // The games found.
    std::vector<LanGame> lanGames() const;
    std::string relay;               // "host[:port]": join codes (hosting gets one; joining one asks here unless it names a relay)
    std::string joinCode() const;    // while hosting with a relay: "K7M-Q2P@relay" once it gave one
    // Browser players (cross-play, docs/NETWORKING.md "Browser players"):
    // hosting also listens for WebSocket on the same port number over TCP,
    // so a web build can join with the host's address. KHY_NET_BROWSERS=0
    // turns it off. Joining takes "ws://..." addresses too.
    bool browserPlayers = true;
    uint16_t browserPort() const { return m_browserPort; } // while hosting: the TCP port browsers join (0 = none)
    std::string playerCharacter;     // what others should draw you as ("" = the game's default)

    // --- the game's side
    void setLocalPlayer(const net::NetPlayerState& state);

    // --- more players on this screen (split screen online; docs/NETWORKING.md
    // "Several players on one screen"). Slot 1 .. kMaxLocalPlayers - 1:
    // another player here, in the game you host or join (now, or when you
    // do). Not with input replay (one player per connection there).
    static constexpr int kMaxLocalPlayers = static_cast<int>(net::kMaxLocalPlayers);
    // Adds a local player in a slot.
    void addLocalPlayer(int slot, const std::string& who, const std::string& character = "");
    // Removes a local player.
    void removeLocalPlayer(int slot);
    void setLocalPlayer(int slot, const net::NetPlayerState& state); // slot 0: the same as setLocalPlayer(state)
    // The player id that slot has in the game (slot 0: localPlayerId());
    // 0 for a guest until the host gave it one, or offline.
    uint8_t localPlayerId(int slot) const;
    bool isLocalPlayer(uint8_t playerId) const; // one of this screen's players (in a game)
    std::function<void(int slot, const glm::vec3&)> onLocalCorrection; // the host put a guest back there
    // The other players in the game now (net::RemotePlayer).
    const std::vector<net::RemotePlayer>& remotePlayers() const { return m_remote; }
    // A body the same on every machine; returns its network id. Call in
    // the same order everywhere (e.g. right after spawning a level's crates).
    uint16_t replicateBody(RigidWorld::BodyId body);
    // The set changed (a level reset): forget them all, everywhere.
    void clearBodies();
    // Host: presses a dent into replicated body `netId` here (RigidWorld::dent; `centre` world, m) and sends it, in the body's own
    // space, with the other events of its net tick to every client, which presses it into its copy (Kontact lanes, G807). False:
    // not the host, no such body, or the body takes no dents.
    bool dentBody(uint16_t netId, const glm::vec3& centre, float radius);
    // Sends a game event: the host to every player, a client to the host; nothing offline.
    void sendEvent(uint16_t kind, const std::vector<uint8_t>& payload);
    void relayEvent(const net::GameEventMsg& e); // host: pass a client's event on to the others
    void sendEventTo(uint8_t playerId, uint16_t kind, const std::vector<uint8_t>& payload); // host: to one player (a reply)
    // Host: groups and solidity (net::NetServer "groups"; docs/NETWORKING.md
    // "Groups"). No-ops elsewhere.
    void setPlayerGroup(uint8_t playerId, uint16_t group);
    // Host: the player's group (0 by default, and elsewhere).
    uint16_t playerGroup(uint8_t playerId) const;
    // Host: the other groups this player is also sent (a spectator watching a court).
    void showGroups(uint8_t playerId, std::vector<uint16_t> groups);
    // Host: the group of a replicated body (spawned ones too).
    void setBodyGroup(uint16_t netId, uint16_t group);
    // Host: whether the player's capsule pushes bodies (true by default; false for a spectator).
    void setSolid(uint8_t playerId, bool solid);

    // Called when a game event arrives.
    std::function<void(const net::GameEventMsg&)> onEvent;
    // More receivers of the same events, for modules other than the game's
    // own (ScriptModule's net.* takes kScriptEventKind). Each sees every event.
    void addEventListener(std::function<void(const net::GameEventMsg&)> listener) { m_listeners.push_back(std::move(listener)); }
    // The same for players coming and going (onPlayer is the game's own).
    void addPlayerListener(std::function<void(uint8_t id, bool joined)> listener) { m_playerListeners.push_back(std::move(listener)); }
    static constexpr uint16_t kScriptEventKind = script_net::kScriptEvent; // Lua net.send (docs/SCRIPTING.md)
    // Called when the server moves the player back.
    std::function<void(const glm::vec3&)> onCorrection;
    // Called when a player joins or leaves.
    std::function<void(uint8_t id, bool joined)> onPlayer;

    // --- breakables (docs/NETWORKING.md "Breakables")
    // A level breakable the same on every machine; returns its network id.
    // Call in the same order everywhere, like replicateBody. `handle` is
    // the breakable's id in `link`: a khy::RigidBreakables (pieces on
    // Jolt), or without `link` a FEMFX PhysicsModule handle.
    // The same for a FEMFX breakable (a PhysicsModule handle).
    uint16_t replicateBreakable(uint32_t handle);
    // The same for a breakable in `link` (e.g. a khy::RigidBreakables).
    uint16_t replicateBreakable(uint32_t handle, net::BreakableLink& link);
    void clearBreakables(); // the level's breakables are gone (spawned ones stay)
    // `link` is going away (a game's RigidBreakables): forget its breakables.
    void forgetBreakables(const net::BreakableLink& link);

    // --- objects made while playing (docs/NETWORKING.md "Spawned objects")
    // Ids from here up; the level's bodies and breakables number from 0.
    static constexpr uint16_t kFirstSpawnId = 0x8000;
    // Host: every client (and, if persistent, every later one) gets
    // `kind` + `desc` in its spawn listeners. Returns the network id, or
    // 0 when not hosting (offline: nothing to tell anyone).
    uint16_t spawn(uint16_t kind, const std::vector<uint8_t>& desc, bool persistent = true);
    // Host: `id`'s description changed (a spawned body's colour or size): everyone gets it again, and players who join later get this one.
    // A client's spawn listener sees an id it already built and updates its copy.
    void respawn(uint16_t id, uint16_t kind, const std::vector<uint8_t>& desc);
    void despawn(uint16_t id); // host: gone everywhere; also unbinds it here
    // Either side: `id` is this body / breakable here (host: snapshots and
    // breaks go out for it; client: it follows the host's).
    void bindSpawnedBody(uint16_t id, RigidWorld::BodyId body);
    void bindSpawnedBreakable(uint16_t id, uint32_t handle);                            // FEMFX
    void bindSpawnedBreakable(uint16_t id, uint32_t handle, net::BreakableLink& link); // any kind
    // Client: build / remove your copy. Listeners that don't know the
    // kind ignore it.
    void addSpawnListener(std::function<void(const net::SpawnMsg&)> listener) { m_spawnListeners.push_back(std::move(listener)); }
    // Client: told when the host removes a spawned object.
    void addDespawnListener(std::function<void(uint16_t id)> listener) { m_despawnListeners.push_back(std::move(listener)); }

    // --- voice chat (docs/NETWORKING.md "Voice"; khy::VoiceModule captures and plays)
    // One Opus frame of ours; the server decides who hears it.
    void sendVoice(net::VoiceChannel channel, uint16_t seq, const std::vector<uint8_t>& opusFrame);
    // Voice for us to play (speaker = their player id).
    void addVoiceListener(std::function<void(const net::VoiceMsg&)> listener) { m_voiceListeners.push_back(std::move(listener)); }
    net::VoiceRules voiceRules; // host: proximity range, channels, team, server mutes

    // --- input replay (docs/NETWORKING.md "Input replay")
    // Host: players send inputs and this game moves them (a character
    // and a khy::Locomotion each in the RigidBodyModule world). Set
    // before host(); clients learn it when they join.
    bool inputReplay = false;
    // Host: where a joining player's character starts. Unset: beside the
    // host's own player.
    std::function<glm::vec3(uint8_t id)> replaySpawn;
    // The game's own player. With input replay a client's stepPlayer()
    // moves it; the host runs everyone else's the same way.
    void setPlayer(Locomotion* locomotion, RigidWorld::CharacterId character);
    // Each frame, instead of Locomotion::update(). True: NetModule moved
    // the player (a client of an input-replay host: predicted in fixed
    // ticks, corrected by the host). False: step it yourself as always
    // (offline, hosting, or no input replay).
    bool stepPlayer(const net::InputFrame& in, float frameDt);
    bool predicting() const { return m_prediction != nullptr; } // the host moves our player (input replay)
    // Add to the player's feet when drawing: hides a correction's jump.
    glm::vec3 playerDrawOffset() const;
    // How many times the host corrected our predicted player (input replay); 0 when not predicting.
    size_t predictionCorrections() const;

    // --- movement checks (host)
    // How fast a player may move between two states (NetServer::limits):
    // on foot by default; a game of planes or cars raises them. Set
    // before host().
    net::MovementLimits movementLimits;
    bool checkMoves = true;
    net::MoveCheckSettings moveCheckSettings;
    // How many moves the server refused.
    size_t refusedMoves() const { return m_server ? m_server->refusedMoves() : 0; }
    // The session's shared clock, seconds: the host's own session time, a client's estimate of it, offline the
    // game's own time. Everyone in a session reads (nearly) the same number at the same moment, so things computed
    // from it alone (surf waves, khy/SurfWave.h) need nothing sent. Lua net.time().
    double sharedTime() const;
    // The shared clock other players are drawn at: sharedTime() less NetConfig::interpolationDelay (remotePlayers()'
    // states are from then). What khy::net::AnimSync::apply and read take for a remote player (row 82).
    double remoteDrawTime() const;

    // --- fog of war (host; khy/net/Visibility.h, docs/ANTI_CHEAT.md): a
    // client is only sent the players its player could see (through the
    // static level) or hear. Off by default; competitive games turn it on.
    bool fogOfWar = false;
    net::VisibilitySettings visibilitySettings;

    net::LinkConditions simulated; // applied to what this game sends
    // Other players get a kinematic capsule in the local Jolt world (they
    // block you and push crates). Off for a game whose players never meet
    // (Climb Race: every climber on a face of their own).
    bool standIns = true;

private:
    std::string m_envMode;  // KHY_NET, acted on in the first frameStart (after every module's init set its players up)
    // KHY_NET=list[:NAME]: waiting for the server list to join from it; the name wanted ("" = the first joinable one).
    bool m_listJoinWanted = false;
    std::string m_listJoinName;
    // Polls the server list (in frameStart: the title menu freezes the game, and the list must still arrive under it).
    void pollServerList();
    // Puts a kinematic capsule where each remote player is (removes those who left).
    void syncRemoteCapsules(float dt);
    void pollBreaks();                         // host: send what broke
    void applyBreak(const net::BreakMsg& m);   // client: break along the host's borders
    void applyFollowers();                     // client: breakables break only when told
    // Client: the host spawned something; the listeners make it (a reused id first despawns the old one).
    void onSpawnMsg(const net::SpawnMsg& m);
    // Client: the host removed something; it is forgotten and the listeners told.
    void onDespawnMsg(uint16_t id);
    void dropSpawned();                        // left a game: spawned ids mean nothing any more
    // Client: steers each copy of a host body toward the host's state carried forward to now.
    void driveClientBodies(float dt);
    // The panel's LAN search: the button and the games found.
    void lanSearchUi();
    // The panel's server list from a directory.
    void directoryUi();
    // The session's clock: the frames' time (Application::replayTime), so replays match.
    double now() const;
    // What LAN search answers: "name|players/max|game id".
    std::string discoveryInfo() const;

    Application* m_app = nullptr;
    RigidBodyModule* m_rigid = nullptr;
    net::NetConfig m_config;
    Role m_role = Role::Offline;
    std::string m_status = "offline";
    // A join that drops before it is in (the joiner was busy loading its level, the host hitched)
    // is tried again, up to kJoinTries times in all, waiting 1, 2, 4, 8 s between (a busy host or a slow
    // first connect: three tries 2 s apart all failed on a loaded cloud machine, 2026-12-01); a host's no
    // or a kick is never tried again.
    static constexpr int kJoinTries = 5;
    double m_joinAgainAt = -1.0;  // when the next try starts (now()); < 0: none waiting
    std::string m_joinAddress;
    uint16_t m_joinPort = 0;
    int m_joinTry = 0;            // this join's try, from 1; 0 = not joining
    bool m_joinedOnce = false;    // this join got in (a later drop is a real leave)
    // G862: a join counts as in only after this long connected with the game arriving; a drop before that is tried again
    // (from another port: a game killed and restarted at once may get packets of its old session, still open on the host).
    static constexpr double kSettleSeconds = 5.0;
    // G862: connected but no new snapshot for this long: the join is left with a message (and tried again if not yet in),
    // instead of standing connected and frozen.
    static constexpr double kStallSeconds = 8.0;
    // s connected on this try, counted per update with a long frame counting 0.25 s at most (a loading hitch is no stall)
    double m_connectedFor = 0.0;
    // s since the newest snapshot last moved, counted the same way
    double m_stalledFor = 0.0;
    // the newest snapshot's server time when it last moved, and whether one came at all
    uint32_t m_snapshotSeen = 0;
    // whether a snapshot has come on this try
    bool m_snapshotSeenOnce = false;
    // the client port a failed try of this join used: the next try's socket takes another (EnetTransport::avoidClientPort)
    uint16_t m_avoidPort = 0;
    std::string m_serverMessage; // the last kEventServerMessage (a dedicated server's MOTD, "say")
    std::unique_ptr<net::ConditionedTransport> m_transport;
    net::EnetTransport* m_enet = nullptr; // inside m_transport; null with another transport
    std::string m_transportName = "enet";
    std::unique_ptr<net::ITransport> makePrimaryTransport(); // by m_transportName, else ENet
    uint16_t m_browserPort = 0;           // TCP port browsers join on while hosting, 0 = none
    std::unique_ptr<net::SecureTransport> m_secure;   // over m_transport
    std::unique_ptr<net::TapeTransport> m_tape;       // over m_secure (or alone, playing a replay): what the server / client use
    // Replays: the connection is recorded / played from the replay.
    bool playingTape() const;
    std::unique_ptr<net::TapeTransport> makeTape(net::ITransport* inner); // nullptr inner: playing
    // Adds `line` to the replay's network stream (not while playing one).
    void recordNet(const std::string& line);
    bool m_tapeAwaitConnect = false;                  // playing: joined by code; the connection comes when the recording made it
    std::unique_ptr<net::RelayHost> m_relayHost;      // hosting: our join code
    std::unique_ptr<net::RelayJoin> m_relayJoin;      // joining by code, until we know where to connect
    // Joining by code: services the socket until the relay finds the server, then connects (or fails).
    void updateRelayJoin(double t);
    std::unique_ptr<net::NetServer> m_server;
    std::unique_ptr<net::NetClient> m_client;
#if KHY_NET_UDP // a browser has neither (docs/WEB.md "Online play")
    std::unique_ptr<net::EnetTransport> m_search; // LAN search while offline
    double m_searchUntil = 0.0;
    std::unique_ptr<server::DirectoryBrowser> m_browser; // the server list, while asking and after
#endif
    std::unique_ptr<server::DirectoryWebBrowser> m_webBrowser; // the server list over WebSocket (a browser, or a ws:// directory)
    bool m_browseWeb = false; // the last list came from m_webBrowser
    std::string m_browseStatus;
    double m_browseUntil = 0.0;

    net::NetPlayerState m_local;
    bool m_hasLocal = false;
    // Another player on this screen (split screen): their name, character and state.
    struct LocalGuest {
        std::string name, character;
        net::NetPlayerState state;
        bool hasState = false;
    };
    std::map<int, LocalGuest> m_localGuests; // slot -> another player on this screen
    std::vector<net::RemotePlayer> m_remote;
    std::map<uint16_t, RigidWorld::BodyId> m_bodies; // network id -> body
    // The Kontact lanes (G807; docs/NETWORKING.md "Lanes"). KHY_NET_HITS=1: the host sends each hit on a replicated body (its
    // contacts at >= 1 m/s) in the event batches; KHY_NET_DENT_EVERY=N: also dents the body at every Nth hit (5 cm). Counts for
    // the 2-PC proof, logged every 5 s as "[lanes] ...".
    bool m_netHits = false;
    int m_dentEvery = 0;
    size_t m_hitsSent = 0, m_dentsSent = 0, m_hitsGot = 0, m_dentsGot = 0, m_dentsApplied = 0;
    double m_lanesLogAt = -1.0;
    size_t m_lanesBodyBytes = 0, m_lanesEventBytes = 0; // at the last log
    size_t m_lanesSnapBytes = 0, m_lanesSnapBodyBytes = 0; // snapshot bytes, and the bodies' part of them, at the last log
    // G854: the transport's bytes and packets (host: sent to every player, client: received) at the last log, so the
    // line splits "all" over the same 5 s into messages + encryption per packet.
    uint64_t m_lanesWireBytes = 0, m_lanesWirePackets = 0;
    // KHY_NET_LANES=1: the "[lanes]" line every 5 s whatever the lanes (a run with deltas and hits off has its numbers too).
    bool m_lanesLog = false;
    // Host: the frame's contacts on replicated bodies as hits (and dents) for the event batches.
    void batchHits();
    // Client: one net tick's events from the host (hits counted, dents pressed into our copies).
    void onEventBatch(const net::EventBatchMsg& m);
    // Every 5 s: bytes a second on the bodies and events lanes, hits and dents.
    void logLanes(double t);
    // G854: the transport's bytes and packets so far, in the [lanes] line's direction (host: sent, client: received).
    std::pair<uint64_t, uint64_t> lanesWire() const;
    uint16_t m_nextLevelBody = 0;
    // A replicated breakable: its handle, what breaks it here, and the borders already sent.
    struct NetBreakable {
        uint32_t handle = 0;
        net::BreakableLink* link = nullptr; // null: nothing here can break it (no FEMFX in this build)
        size_t sentBorders = 0;  // host: broken borders already handed to the server
        bool seedWarned = false;
    };
    std::map<uint16_t, NetBreakable> m_breakables; // network id -> breakable
    uint16_t m_nextLevelBreakable = 0;
    std::map<uint16_t, std::vector<net::BreakMsg>> m_pendingBreaks; // client: for breakables not bound yet
    // Client: every break of the host's level heard so far, by network id. A level this screen
    // builds again (the host's dungeon, once a joiner learns it differs from its own: task 181b)
    // gets them again through m_pendingBreaks; the breaks heard while the wrong level stood here
    // went nowhere.
    std::map<uint16_t, std::vector<net::BreakMsg>> m_levelBreaksHeard;
    bool m_replayingBreaks = false; // bindSpawnedBreakable is applying pending breaks
    std::set<uint16_t> m_spawned;               // host: live spawn ids
    uint16_t m_nextSpawn = kFirstSpawnId;
    std::vector<std::function<void(const net::SpawnMsg&)>> m_spawnListeners;
    std::vector<std::function<void(uint16_t)>> m_despawnListeners;
    std::unique_ptr<net::WorldMoveCheck> m_moveCheck;
    std::unique_ptr<net::Visibility> m_visibility;
    std::map<uint8_t, double> m_moveLogAt;      // player -> when a refusal was last logged
    net::BreakableLink* m_femfx = nullptr;     // PhysicsModule's breakables (null without FEMFX)
    std::vector<std::function<void(const net::GameEventMsg&)>> m_listeners;
    std::vector<std::function<void(uint8_t, bool)>> m_playerListeners;
    std::vector<std::function<void(const net::VoiceMsg&)>> m_voiceListeners;
    // Hands a game event to onEvent and every listener.
    void dispatchEvent(const net::GameEventMsg& e);
    std::map<uint8_t, RigidWorld::BodyId> m_capsules; // remote player -> kinematic capsule

    // Input replay.
    struct ReplayedPlayer {                     // host: a client's player, moved here
        RigidWorld::CharacterId character = 0;
        std::unique_ptr<Locomotion> locomotion;
        std::unique_ptr<net::LocomotionReplay> mover;
    };
    std::map<uint8_t, ReplayedPlayer> m_replayed;
    double m_replayClock = 0.0;                 // host: time not yet run as ticks
    bool m_hostingReplay = false;
    // Host: runs each client's inputs on its own character, one 60 Hz tick at a time.
    void runReplayedPlayers(double frameDt);
    // Host: removes a client's replayed character.
    void dropReplayed(uint8_t id);
    Locomotion* m_player = nullptr;             // the game's own
    RigidWorld::CharacterId m_playerCharacter = 0;
    std::unique_ptr<net::LocomotionReplay> m_predictedMover; // client
    std::unique_ptr<net::Prediction> m_prediction;
    double m_tickClock = 0.0;
    bool m_pendingUp = false;                   // "go up" pressed on a frame with no tick
    size_t m_loggedCorrections = 0;
    double m_correctionLogAt = -1e9;
    // Client: ends input prediction (logs its counts) and hands the character back to the physics step.
    void stopPredicting();

    // Panel
    char m_nameInput[32] = "Player";
    char m_passwordInput[65] = "";
    char m_addressInput[128] = "127.0.0.1";
    char m_directoryInput[128] = "";
    int m_portInput = kDefaultPort;
    double m_statTime = 0.0;
    uint64_t m_lastSent = 0, m_lastReceived = 0;
    float m_upKbps = 0.0f, m_downKbps = 0.0f;
};

} // namespace khy
