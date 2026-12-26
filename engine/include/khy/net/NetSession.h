#pragma once

#include "khy/net/Authority.h"
#include "khy/net/BodyDeltas.h"
#include "khy/net/EventBatch.h"
#include "khy/net/FloodGuard.h"
#include "khy/net/InputReplay.h"
#include "khy/net/InterestGrid.h"
#include "khy/net/PlayerDeltas.h"
#include "khy/net/Protocol.h"
#include "khy/net/Transport.h"

#include <bitset>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace khy::net {

// Replication for action games: one authoritative server (a dedicated
// process, or the host's game: "host = client + server in one process"),
// any number of clients (docs/NETWORKING.md "Model"). Pure logic over an
// ITransport: no GPU, no physics engine, so tests run a server and clients
// in one process on a LoopbackNetwork with lag and loss.
//
//   Players   each client simulates its own player right away (no input
//             lag) and sends its state 30x a second; the server checks
//             every move against speed limits (MovementLimits) and
//             corrects a client that breaks them, then shares all players
//             in its snapshots. Everyone else's players are drawn
//             interpolated ~100 ms in the past between two snapshots
//             (smooth under jitter and loss).
//   Bodies    the server's physics is the truth: snapshots carry the
//             bodies that matter most for each client (priority
//             accumulator, awake before asleep, one packet's budget), and
//             clients show them interpolated the same way.
//   Events    reliable, game-defined (a shot, a push): clients send them
//             to the server, which applies them and relays them.
//   Spawns    objects the host makes while playing (a server script's
//             bodies and breakables): each client builds its own copy
//             from a small description; late joiners get the ones still
//             there. Their bodies then travel in snapshots like any other.
//   Breaks    which borders of a breakable broke on the host (khy::
//             BreakGraph): clients break their copy along the same
//             borders, so everyone sees the same pieces. Kept for late
//             joiners too.
//   Guests    several players on one connection (split screen online,
//             like Halo): a client adds guests in slots 1..7 (addGuest),
//             the host its own (addLocalGuest). Each is a player with an
//             id, a name and states of its own, checked like any other;
//             they share the connection's events, voice and snapshots.
//
// Players come in two models (docs/NETWORKING.md "Input replay"):
//   owner-predicted (default; co-op, sandbox): the client moves its
//             player and sends where it is; the server checks every move
//             (speed limits here, and through `checkMove` whatever the
//             game adds: NetModule refuses walls and flying,
//             khy/net/WorldMoveCheck.h).
//   input replay (NetConfig::inputReplay; competitive): the client sends
//             its inputs, the server runs everyone's movement from them
//             (nextInput / setPlayerState), the client predicts and
//             rewinds (khy/net/InputReplay.h). Nothing a client says
//             about where it is counts.

// How a game session is set up: the game's id, send rates, player limit, packet size and how far behind the newest data to show.
struct NetConfig {
    std::string gameId = "khy";     // clients of another game are turned away
    uint16_t snapshotHz = 30;       // server -> each client
    uint16_t stateHz = 30;          // client -> server (its player)
    size_t maxPlayers = 8;          // including the host's own player
    size_t snapshotBytes = 1100;    // one UDP packet, whatever the MTU
    double interpolationDelay = 0.1; // seconds behind the newest data
    double maxExtrapolation = 0.25; // past the newest data, then hold
    double helloTimeout = 5.0;      // connected but silent: dropped
    // Server (G1009): connections that haven't said hello yet wait in a room of their own, this many places on top of the
    // players', so silent ones never take a player's place. 0 = maxPlayers + 32. Full: the one waiting longest goes.
    size_t waitingRoom = 0;
    double connectTimeout = 10.0;   // client: no Welcome by then: give up
    size_t maxBadPackets = 20;      // malformed packets before a kick
    size_t maxEventsPerSecond = 60; // per client; more are dropped
    std::string password;           // server: required to join ("" = none); client: what it sends
    bool dedicated = false;         // server: no player of its own (khy_server), all slots for clients
    bool inputReplay = false;       // server: players send inputs and the server moves them (the client learns it at Welcome)
    uint16_t tickHz = 60;           // server: input ticks per second under inputReplay
    // Server: bodies go to each client as deltas against what it acked (BodyDeltas, khy/net/BodyDeltas.h; Kontact lanes G807)
    // instead of whole in the snapshots. Every body the client may see goes, changed ones only: no per-packet body budget.
    bool bodyDeltas = false;
    uint16_t eventHz = 30;          // server: event batches (batchHit, batchDent, batchBreak) a second, 1..120
    // Row 81 (network scale-up), server side; all off by default but the flood limits.
    // > 0: each client is sent only the players and bodies within this many metres of one of its screen's players
    // (khy/net/InterestGrid.h); one already sent stays until it is interestKeep times as far, so the edge doesn't flicker.
    // A screen with no position yet is sent everyone. Fog of war and groups still apply. 0 = everyone, as before.
    float interestRadius = 0.0f;
    float interestKeep = 1.25f;     // a player already sent stays until it is this many times interestRadius away
    // Players go to each client as deltas against the snapshot it acked (khy/net/PlayerDeltas.h, Snapshot::playerDeltas):
    // only what changed, in fewer bits.
    bool playerDeltas = false;
    // G813 (Kontact NET-7, docs/NETWORKING.md "Same shapes everywhere"): this game's shipped collision shapes, sent at join
    // (khy::shapefit::shippedShapesNumber; 0 = none, nothing is compared). Host and joiner with different numbers would
    // stand on slightly different cranes: both log it, and a joiner learns it (NetClient::shapesDiffer).
    uint32_t shapes = 0;
    // Server: turn away a joiner whose shapes differ (both numbers set), instead of only saying so.
    bool sameShapes = false;
    // What one connection may send (khy/net/FloodGuard.h): more is dropped unread (NetServer::floodDropped), and a
    // connection that keeps flooding is dropped.
    FloodLimits flood;
};

// How far a player may move between two of its states (server check). The speeds also hold over many states together: each
// player has a travel budget in seconds that grows with the server's clock, and every accepted move spends its distance / speed.
struct MovementLimits {
    float horizontalSpeed = 15.0f;  // m/s (sprint is ~6.5)
    float riseSpeed = 12.0f;        // m/s up (jumps, climbs)
    float fallSpeed = 60.0f;        // m/s down
    float slack = 1.0f;             // metres of tolerance per check
    double teleportCooldown = 2.0;  // seconds between accepted teleports
    double budgetSeconds = 1.0;     // most travel time a player can save up: covers late packets and short shoves over the speed
};

// What the game sees of another player.
struct RemotePlayer {
    uint8_t id = 0;
    std::string name, character;
    NetPlayerState state;           // interpolated for "now"
    bool hasState = false;          // false too while the server keeps it hidden (fog of war)
};

// A sender's 32-bit millisecond clock as seconds that keep counting: the 32 bits start again at 0 after 49.7 days, and a
// server that ran that long froze everyone for the players connected then (G1047). Each packet's time is taken as the one
// nearest the last (a packet up to 24 days late or early still lands right).
class MsClock {
public:
    // The seconds of a packet's time `ms`.
    double seconds(uint32_t ms) {
        if (!m_any) {
            m_any = true;
            m_total = ms;
        } else {
            m_total += static_cast<int32_t>(ms - m_last);
        }
        m_last = ms;
        return static_cast<double>(m_total) / 1000.0;
    }
    // Forgets the count (a new connection).
    void reset() { m_any = false; }

private:
    int64_t m_total = 0;
    uint32_t m_last = 0;
    bool m_any = false;
};

// Maps a sender's clock onto ours: offset = arrival - sent, following the
// fastest packets (the least-delayed estimate) and drifting up slowly when
// the path gets slower.
class ClockOffset {
public:
    // Takes one packet's send and arrival times into the estimate.
    void observe(double senderTime, double localTime);
    // True once a packet has been observed.
    bool valid() const { return m_valid; }
    // Our time `localTime` on the sender's clock.
    double senderNow(double localTime) const { return localTime - m_offset; }
    // Forgets the estimate (a new connection).
    void reset() { m_valid = false; }

private:
    double m_offset = 0.0;
    bool m_valid = false;
};

// Time-stamped samples of one thing (a player, a body), sampled between
// the two around the render time, or extrapolated a little past the newest.
template <typename T>
class Timeline {
public:
    // Adds a sample at `time` (out-of-order ones are put in their place).
    void push(double time, const T& value) {
        if (!m_samples.empty() && time <= m_samples.back().first) {
            // Out of order or duplicate: keep order; an older one fills a gap.
            for (auto it = m_samples.begin(); it != m_samples.end(); ++it) {
                if (it->first == time) return;
                if (it->first > time) { m_samples.insert(it, { time, value }); trim(); return; }
            }
            return;
        }
        m_samples.push_back({ time, value });
        trim();
    }
    // True when no data has arrived.
    bool empty() const { return m_samples.empty(); }
    // The newest item.
    const T& newest() const { return m_samples.back().second; }
    // The time of the newest item.
    double newestTime() const { return m_samples.back().first; }
    // Forgets everything.
    void clear() { m_samples.clear(); }
    // a, b and t with a + (b - a) * t = the value at `time`; t > 1 past the
    // newest (extrapolate), a == b before the oldest.
    bool bracket(double time, const T*& a, const T*& b, double& t, double& dtAB) const {
        if (m_samples.empty()) return false;
        if (time <= m_samples.front().first || m_samples.size() == 1) {
            a = b = &m_samples.front().second;
            t = 0.0;
            dtAB = 0.0;
            if (time > m_samples.front().first) { t = time - m_samples.front().first; dtAB = -1.0; } // seconds past, single sample
            return true;
        }
        for (size_t i = 1; i < m_samples.size(); ++i) {
            if (m_samples[i].first >= time) {
                a = &m_samples[i - 1].second;
                b = &m_samples[i].second;
                dtAB = m_samples[i].first - m_samples[i - 1].first;
                t = dtAB > 0.0 ? (time - m_samples[i - 1].first) / dtAB : 1.0;
                return true;
            }
        }
        a = b = &m_samples.back().second;
        t = time - m_samples.back().first;
        dtAB = -1.0; // past the newest by t seconds
        return true;
    }

private:
    // Keeps the newest 32 samples.
    void trim() {
        while (m_samples.size() > 32) m_samples.pop_front();
    }
    std::deque<std::pair<double, T>> m_samples;
};

// Where a player is at a time, between the two states around it (or ahead of the newest, up to a limit).
NetPlayerState interpolate(const Timeline<NetPlayerState>& line, double time, double maxExtrapolation);
// Where a body is at a time, between the two states around it (or ahead of the newest, up to a limit).
NetBodyState interpolate(const Timeline<NetBodyState>& line, double time, double maxExtrapolation);

// Reserved event kinds (games use 0 .. 0xFEFF).
constexpr uint16_t kEventBodiesReset = 0xFF00; // the replicated body set changed: forget old bodies
constexpr uint16_t kEventServerMessage = 0xFF01; // a line from the server to show (its MOTD, "say"): UTF-8 text
constexpr uint16_t kEventLevelBreaksReset = 0xFF02; // the host built its level breakables again (a new match): forget its earlier breaks

// Who hears a voice (docs/NETWORKING.md "Voice"). The server decides, so
// a player never gets voice they shouldn't, nor anyone's address.
struct VoiceRules {
    bool enabled = true;
    float proximityRange = 40.0f;          // m: past it a proximity voice isn't even sent
    bool allowTeam = true, allowAll = true; // which channels players may use
    // A player's team; unset = everyone is on one team.
    std::function<int(uint8_t playerId)> team;
    std::set<uint8_t> muted;               // speakers the server silenced (admin mute)
    size_t maxPacketsPerSecond = 60;       // per speaker; 50 is 20 ms frames
    // `speakerPos`/`listenerPos` null: not known yet (no state), so not near.
    bool reaches(VoiceChannel channel, uint8_t speaker, const glm::vec3* speakerPos, uint8_t listener, const glm::vec3* listenerPos) const;
};

// ------------------------------------------------------------------ server

// The authoritative side: takes players' inputs, runs the game and sends each client what it needs.
class NetServer {
public:
    NetServer(ITransport& transport, const NetConfig& config = {});
    ~NetServer();

    // Opens the transport on `port`; the host's own player is id 0.
    [[nodiscard]] bool start(uint16_t port, const std::string& hostName, const std::string& hostCharacter, std::string* error = nullptr);
    // Tells every client the host ended the game, then closes the transport.
    void stop();
    // True between start() and stop().
    bool running() const { return m_running; }

    // Sets the host's own player state.
    void setLocalState(const NetPlayerState& state) { m_local = state; m_hasLocal = true; }
    // More players at the host's own screen (split screen), slots 1 ..
    // kMaxLocalPlayers - 1. Returns the player id (0: no room left).
    uint8_t addLocalGuest(uint8_t slot, const std::string& name, const std::string& character);
    // Removes the split-screen guest in that slot.
    void removeLocalGuest(uint8_t slot);
    // Sets that guest's player state.
    void setLocalGuestState(uint8_t slot, const NetPlayerState& state);
    // That guest's player id (0: no guest there).
    uint8_t localGuestId(uint8_t slot) const;
    // The host's own player (slot 0) or one of its guests picked another
    // name or look (a lobby's colour, car, outfit): everyone is told.
    void setLocalProfile(uint8_t slot, const std::string& name, const std::string& character);
    // Every replicated body as it is now (the server's physics). Ids are
    // the game's own, 0..65535, stable while the body lives.
    void setBodies(const std::vector<NetBodyState>& bodies) { m_bodies = bodies; }
    // Host -> every client (except one), e.g. "a ball was shot".
    void sendEvent(uint16_t kind, const std::vector<uint8_t>& payload, int exceptPlayer = -1);
    // A client's event to everyone else (the game decides what to relay).
    void relayEvent(const GameEventMsg& e);
    // Drops a player, telling them `reason`.
    void kick(uint8_t playerId, const std::string& reason);
    // Host -> one client (a reply: a leaderboard, a chat line to one player).
    void sendEventTo(uint8_t playerId, uint16_t kind, const std::vector<uint8_t>& payload);
    std::string address(uint8_t playerId) const; // where a client is (bans, logs)

    // Objects made at run time (see Spawns above). `persistent`: also
    // sent to players who join later, until despawn(). Ids are the game's
    // (NetModule uses 0x8000 and up), unique among live spawns.
    void spawn(const SpawnMsg& m, bool persistent = true);
    void despawn(uint16_t id); // also forgets its breaks
    // Borders of breakable `id` that broke here, as (piece, piece) pairs;
    // ones already sent are skipped, so passing the whole set each time
    // is fine. A new `seed` for the same id starts a fresh set.
    void breakBorders(uint16_t id, uint32_t seed, const std::vector<std::pair<uint16_t, uint16_t>>& borders);
    // Forgets the borders sent for breakable `id`.
    void forgetBreaks(uint16_t id);
    // The host's own voice (player 0), routed like a client's.
    void sendVoice(const VoiceMsg& m);
    // Voice frames passed on so far.
    size_t voiceRelayed() const { return m_voiceRelayed; }
    // Spawned objects kept for players who join later.
    size_t spawnCount() const { return m_spawns.size(); }
    // A hit, dent or break for every client, sent with the others of its net tick in one EventBatch (NetConfig::eventHz).
    void batchHit(const NetHit& h) { m_batch.hit(h); }
    // A dent for every client (in the body's own space), batched like batchHit.
    void batchDent(const NetDent& d) { m_batch.dent(d); }
    // A break for every client, batched like batchHit (not kept for late joiners: breakBorders does that).
    void batchBreak(const BreakMsg& b) { m_batch.brk(b); }
    // Bytes sent so far on the bodies lane as deltas (NetConfig::bodyDeltas), to all clients.
    size_t bodyDeltaBytes() const { return m_bodyDeltaBytes; }
    // Bytes sent so far as snapshots (players, and the bodies when NetConfig::bodyDeltas is off), to all clients.
    size_t snapshotBytes() const { return m_snapshotBytes; }
    // The part of snapshotBytes() that is bodies (0 with bodyDeltas on: they go on their own lane), so the bodies' bytes
    // compare with bodyDeltaBytes() run for run (G807).
    size_t snapshotBodyBytes() const { return m_snapshotBodyBytes; }
    // Bytes sent so far as event batches (each batch counted once, whatever the number of clients), and how many batches.
    size_t eventBatchBytes() const { return m_eventBatchBytes; }
    // Event batches sent so far.
    size_t eventBatches() const { return m_eventBatches; }
    // Packets dropped unread by the per-connection limits (NetConfig::flood), since start.
    size_t floodDropped() const { return m_floodDropped; }

    // Call every frame with the time.
    void update(double now);

    // The other players (clients and their guests), interpolated for `now`.
    std::vector<RemotePlayer> players(double now) const;
    size_t clientCount() const; // players on clients, guests included (the host's own are not)
    // A client's connection numbers (round trip, loss, bytes).
    PeerStats stats(uint8_t playerId) const;
    // Packets from clients that were damaged or broke the rules, since start.
    size_t badPackets() const { return m_badPackets; }
    // Times a client was sent back to its last accepted position (at most twice a second each).
    size_t corrections() const { return m_corrections; }
    // Starts player `id` at `position` (a returning player where they left):
    // the client is told (a Correction) and its states are refused until it
    // reports being there, at most for `seconds`. False for an unknown player.
    bool placePlayer(uint8_t id, const glm::vec3& position, double seconds = 10.0);
    size_t refusedMoves() const { return m_refusedMoves; } // by checkMove
    // Joiners whose shipped shapes differed from this server's (NetConfig::shapes), let in or turned away.
    size_t shapesDiffered() const { return m_shapesDiffered; }
    // Seconds since the server started: the session's shared clock (clients read it as NetClient::serverTime).
    double sessionTime() const { return m_now - m_start; }
    size_t refusedEvents() const { return m_refusedEvents; } // by authority or checkEvent

    // Who decides what, per player role (khy/net/Authority.h,
    // docs/ANTI_CHEAT.md): a Server-authority move or event from a client
    // is dropped, a Client-authority move skips the checks, Checked is
    // the speed limits + checkMove / checkEvent. Roles are forgotten when
    // a player leaves.
    AuthorityPolicy authority;
    // An event from a player whose events are Checked: may it happen?
    // false = dropped (onEvent never sees it). Unset = allowed.
    std::function<bool(uint8_t id, const GameEventMsg&)> checkEvent;
    // Fog of war (khy/net/Visibility.h, docs/ANTI_CHEAT.md): may player
    // `viewer` be sent player `subject` (0 = the host) in its snapshots?
    // Unset = everyone sees everyone. A client drops a player the moment
    // it's left out (RemotePlayer::hasState false) and starts it fresh
    // when it's back.
    std::function<bool(uint8_t viewer, uint8_t subject)> sendPlayer;

    // --- groups (docs/NETWORKING.md "Groups"): a big game in rooms, like
    // the courts of a sport center. Every player (0 = the host) and every
    // body is in a group, 0 by default. A client is sent the players and
    // bodies of its own group and of the groups it shows (showGroups: a
    // spectator in the lobby watching court 3); the rest are hidden from
    // it. Forgotten when a player leaves.
    void setGroup(uint8_t player, uint16_t group);
    // The player's group (0 by default).
    uint16_t group(uint8_t player) const;
    // The other groups this player is also sent (a spectator watching a court).
    void showGroups(uint8_t player, std::vector<uint16_t> groups);
    void setBodyGroup(uint16_t body, uint16_t group); // a replicated body's (spawned ones too)
    // Solid players push bodies (their capsule is in the world); a
    // spectator shouldn't touch the ball. True by default.
    void setSolid(uint8_t player, bool solid);
    // Whether the player pushes bodies.
    bool solid(uint8_t player) const { return !m_ghosts.count(player); }
    // When a snapshot can't hold every player: how much `subject` matters
    // to `viewer` (added up each snapshot until it's sent). Unset: the
    // same group first, then by distance.
    std::function<float(uint8_t viewer, uint8_t subject)> playerPriority;

    // --- input replay (NetConfig::inputReplay; khy/net/InputReplay.h)
    // Each server tick: inputTick() once, then for each client
    //   while (nextInput(id, in)) step its movement with `in`;
    // and setPlayerState if it moved. Usually one input a tick; none while
    // its next hasn't come; a few when late ones arrive together
    // (InputQueue).
    void inputTick();
    // Client `id`'s next input for this tick; false when none is waiting.
    bool nextInput(uint8_t id, InputFrame& out);
    // Client `id`'s player as this server's movement left it after the
    // input from nextInput: what everyone else sees, and (InputAck, with
    // each snapshot) its owner's answer.
    void setPlayerState(uint8_t id, const NetPlayerState& state);
    const InputQueue* inputs(uint8_t id) const; // null if unknown

    MovementLimits limits;
    // A move that passed the speed limits: may the player go from `from`
    // to `to` in `dt` seconds? false = refused (the client is corrected
    // back to `from`). Not asked for teleports the limits allow, nor for a
    // player's first state.
    std::function<bool(uint8_t id, const NetPlayerState& from, const NetPlayerState& to, double dt)> checkMove;
    std::function<void(const GameEventMsg&)> onEvent;          // from a client
    std::function<void(uint8_t id)> onProfile;                 // a client's player has a new name or look (players() has it)
    std::function<void(const VoiceMsg&)> onVoice;              // a client's voice the host should hear
    VoiceRules voice;
    // Called when a player joins (true) or leaves (false).
    std::function<void(uint8_t id, bool joined)> onPlayer;
    // Asked at every join after version, game and password: "" lets the
    // player in, anything else is the reason they're turned away (a ban,
    // an allow list; khy::ServerAccess).
    std::function<std::string(const std::string& name, const std::string& address)> admit;

private:
    // One per player: a connection's own (slot 0) and each of its guests
    // (same peer, slot 1..). Only slot 0 is sent to, polled, rate limited.
    struct Client {
        PeerId peer = kNoPeer;
        uint8_t slot = 0;             // 0: the connection's own player; 1..: a guest on it
        uint8_t id = 0;               // 0 until Hello
        std::string name, character;
        double connectedAt = 0.0;
        ClockOffset clock;
        MsClock stateTime;            // its states' times past the 32 bits
        Timeline<NetPlayerState> states;
        NetPlayerState accepted;      // the last move that passed the checks
        uint32_t acceptedTimeMs = 0;
        double acceptedAt = 0.0;
        double budget = 0.25;         // seconds of travel left at acceptedAt (MovementLimits::budgetSeconds)
        bool hasState = false;
        double lastTeleport = -1e9, lastCorrection = -1e9;
        bool placing = false;       // placePlayer(): waiting for the client to be there
        glm::vec3 placeAt{ 0.0f };
        double placeUntil = 0.0;
        size_t badPackets = 0;
        double eventWindow = 0.0;
        size_t eventsInWindow = 0;
        double voiceWindow = 0.0;
        size_t voiceInWindow = 0;
        std::map<uint16_t, float> priority; // body id -> accumulated priority
        std::map<uint8_t, float> playerPriority; // player id -> the same, when not all fit
        std::map<uint16_t, bool> sentSleeping;
        InputQueue inputs;            // input replay
        uint32_t ackTick = 0;         // input replay: the input the state is after
        bool ackPending = false;
        BodyDeltaWriter bodyDeltas;   // NetConfig::bodyDeltas: what this client holds, against its BodyAck
        PlayerDeltaWriter playerDeltas; // NetConfig::playerDeltas: the players this client holds, against its PlayerAck
        FloodGuard flood;             // NetConfig::flood: what this connection may still send
        std::bitset<256> interest;    // NetConfig::interestRadius: the players this screen is sent now
    };
    Client* byPeer(PeerId peer);                  // the connection (slot 0)
    // The guest in slot `slot` (1..) on connection `peer` that has its id, or null.
    Client* guestOf(PeerId peer, uint8_t slot);
    // The player with this id, or null.
    Client* byId(uint8_t id);
    // The lowest player id not in use (0 when all are).
    uint8_t freeId() const;
    // Player places left: the host's own player and its guests take theirs.
    size_t freeSlots() const;
    // A connection adds a guest (it gets an id or the reason it can't) or says one left.
    void handleGuest(Client& c, const GuestMsg& m);
    // A player or guest has a new name or look (a new name passes admit like a joining one).
    void handleProfile(Client& c, const ProfileMsg& m);
    // One guest leaves: everyone hears it, and its owner hears why when `tellOwner`.
    void dropGuest(Client& g, const std::string& reason, bool tellOwner);
    bool mayShow(const Client& viewer, uint8_t subject) const; // fog of war: any player on that screen sees it
    // Reads one message from a connection and hands it on (anything but Hello first is a bad packet).
    void receive(Client& c, const NetEvent& e);
    // A joining player: checks version, game, password, room and admit, then welcomes it or turns it away.
    void handleHello(Client& c, const HelloMsg& m);
    // A player's new state: checked against the movement limits and checkMove, taken or corrected.
    void handleState(Client& c, const PlayerStateMsg& m);
    // Counts a bad packet; too many drops the connection.
    void bad(Client& c, const char* what);
    // Tells the client why, closes its connection (its guests go too), and marks it for removal.
    void drop(Client& c, const std::string& reason);
    // Before one more connection comes in: a full waiting room drops the one that has been silent longest (G1009).
    void makeWaitingRoom();
    // Sends a client the players and bodies it may see, most important first.
    void sendSnapshot(Client& c);
    // Sends to every connection once (guests share their owner's), except `exceptPlayer`'s.
    void broadcastReliable(const std::vector<uint8_t>& data, int exceptPlayer);
    // Puts a client back at its last move that passed (at most twice a second).
    void correct(Client& c);
    // Sends a voice to every player the voice rules say hears it.
    void routeVoice(const VoiceMsg& m, const glm::vec3* speakerPos);
    // Sends body `id`'s break borders in as many Break messages as they need, to one peer or (kNoPeer) to all.
    void sendBreaks(PeerId peer, uint16_t id, uint32_t seed, const std::vector<std::pair<uint16_t, uint16_t>>& borders, int exceptPlayer);
    // Milliseconds since the server started (the snapshots' clock).
    uint32_t timeMs() const { return static_cast<uint32_t>(static_cast<uint64_t>((m_now - m_start) * 1000.0)); }

    ITransport& m_transport;
    NetConfig m_config;
    // How a body broke: its seed and borders, for players who join later.
    struct BreakSet { uint32_t seed = 0; std::set<std::pair<uint16_t, uint16_t>> borders; };
    std::map<uint16_t, SpawnMsg> m_spawns;  // persistent ones, for late joiners
    std::map<uint16_t, BreakSet> m_breaks;
    size_t m_refusedMoves = 0, m_refusedEvents = 0;
    size_t m_shapesDiffered = 0;
    uint32_t m_bodyTick = 0;           // BodyDeltas ticks: +1 each snapshot round
    EventBatcher m_batch;
    uint32_t m_batchTick = 0;
    size_t m_bodyDeltaBytes = 0, m_eventBatchBytes = 0, m_eventBatches = 0;
    size_t m_floodDropped = 0;            // packets dropped unread by NetConfig::flood
    InterestGrid m_playerGrid, m_bodyGrid; // NetConfig::interestRadius: where everyone is this snapshot round
    // NetConfig::playerDeltas: each player quantized once a snapshot round (by id), for every client's writer.
    std::vector<QuantPlayer> m_roundPlayers = std::vector<QuantPlayer>(256);
    std::bitset<256> m_roundQuantized; // which of m_roundPlayers this round has filled
    size_t m_snapshotBytes = 0, m_snapshotBodyBytes = 0;
    bool m_running = false, m_started = false;
    double m_now = 0.0, m_start = 0.0, m_nextSnapshot = 0.0;
    std::string m_hostName, m_hostCharacter;
    NetPlayerState m_local;
    bool m_hasLocal = false;
    // One of the host's other players (split screen): its id, name, look and state.
    struct LocalGuest {
        uint8_t id = 0;
        std::string name, character;
        NetPlayerState state;
        bool hasState = false;
    };
    std::map<uint8_t, LocalGuest> m_localGuests; // slot -> the host's other players
    std::map<uint8_t, uint16_t> m_groups;               // player -> group (absent: 0)
    std::map<uint8_t, std::vector<uint16_t>> m_showing; // player -> other groups it's sent
    std::map<uint16_t, uint16_t> m_bodyGroups;          // body -> group (absent: 0)
    std::set<uint8_t> m_ghosts;                         // players that aren't solid
    bool sees(const Client& viewer, uint16_t group) const; // any player on that screen
    // Drops what the server kept for a player that left: its group, what it was shown, ghost and priorities.
    void forgetPlayer(uint8_t id);
    const NetPlayerState* stateOf(uint8_t id) const;    // where a player is now, if known
    std::vector<NetBodyState> m_bodies;
    std::vector<Client> m_clients;
    size_t m_badPackets = 0, m_corrections = 0;
    size_t m_voiceRelayed = 0;
};

// ------------------------------------------------------------------ client

// A player's side: connects to a server, sends its own state, and shows what the server sends.
class NetClient {
// Where the connection is: idle, connecting, connected, rejected or disconnected.
public:
    enum class Status : uint8_t { Idle, Connecting, Connected, Rejected, Disconnected };

    NetClient(ITransport& transport, const NetConfig& config = {});
    ~NetClient();

    // Connects to a server; false (with a reason) when it can't start.
    [[nodiscard]] bool connect(const std::string& address, uint16_t port, const std::string& name, const std::string& character,
                 std::string* error = nullptr);
    // Leaves the server.
    void disconnect();
    // Where the connection is.
    Status status() const { return m_status; }
    // The connection's state in words, and why it failed.
    const std::string& statusText() const { return m_statusText; }
    // Rejected after we were in: the host ended the game or kicked us, and
    // said so (statusText has why). Not a lost connection.
    bool endedByServer() const { return m_endedByServer; }
    // Our player id from the server (0 until the Welcome).
    uint8_t playerId() const { return m_playerId; }
    // G862: the server time (ms) of the newest snapshot received; it stops moving when the game stops arriving (NetModule
    // leaves a join whose snapshots stopped for a while, instead of standing frozen and connected).
    uint32_t newestSnapshotMs() const { return m_lastSnapshotMs; }
    // Whether any snapshot has arrived since connecting.
    bool hasSnapshot() const { return m_haveSnapshot; }

    // Sets what this client's player is doing, to send.
    void setLocalState(const NetPlayerState& state) { m_local = state; m_hasLocal = true; }
    // More players on this screen, slots 1 .. kMaxLocalPlayers - 1 (split
    // screen online). May be called before connecting: they join right
    // after the Welcome. guestId() is 0 until the server gives one
    // (onGuest), and again after it refused or removed that player.
    void addGuest(uint8_t slot, const std::string& name, const std::string& character);
    // Removes the guest in that slot.
    void removeGuest(uint8_t slot);
    // Sets that guest's player state, to send.
    void setGuestState(uint8_t slot, const NetPlayerState& state);
    // That guest's player id (0 until the server gives one).
    uint8_t guestId(uint8_t slot) const;
    // Our own player picked another name or look (in the lobby, after
    // joining): sent now if connected, else used by the next connect().
    // A guest's goes through addGuest with the same slot.
    void setProfile(const std::string& name, const std::string& character);
    bool isOurs(uint8_t playerId) const; // our own player or one of our guests
    // Sends a game event to the server (which decides whether to relay it).
    void sendEvent(uint16_t kind, const std::vector<uint8_t>& payload);
    // Input replay: the server said (at Welcome) it moves our player from
    // our inputs. Then send inputs each tick, not states (setLocalState
    // is ignored), and correct with onInputAck (khy/net/InputReplay.h).
    bool inputReplay() const { return m_inputReplay; }
    // The server's ticks per second (from the Welcome).
    uint16_t tickHz() const { return m_tickHz; }
    // G813: the host's shipped shapes number (from the Welcome; 0 = none).
    uint32_t hostShapes() const { return m_hostShapes; }
    // True when the host and this game both ship shapes and they differ: this screen may stand on slightly other
    // collision than the host's (an older or newer build, or one cooked apart).
    bool shapesDiffer() const { return m_hostShapes && m_config.shapes && m_hostShapes != m_config.shapes; }
    // Consecutive ticks, oldest first (Prediction::unacknowledged); only
    // the newest kMaxInputsPerMsg go.
    void sendInputs(const std::vector<InputFrame>& frames);
    // Our voice: one Opus frame on `channel` (unreliable; the server decides who hears it).
    void sendVoice(VoiceChannel channel, uint16_t seq, const std::vector<uint8_t>& opusFrame);

    // Call every frame with the time.
    void update(double now);

    // The other players as they should look at `now`.
    std::vector<RemotePlayer> players(double now) const;
    // A server body, interpolated for `now`; false if never seen.
    bool body(uint16_t id, double now, NetBodyState& out) const;
    // The ids of every server body seen so far.
    std::vector<uint16_t> bodyIds() const;
    // The connection to the server's numbers (round trip, loss, bytes).
    PeerStats stats() const { return m_transport.stats(m_server); }
    // Packets from the server that could not be read, since connecting.
    size_t badPackets() const { return m_badPackets; }

    // Called for each game event the server sends.
    std::function<void(const GameEventMsg&)> onEvent;
    std::function<void(const glm::vec3&)> onCorrection;        // the server put us here
    std::function<void(uint8_t slot, const glm::vec3&)> onGuestCorrection; // ... or that guest
    // A guest got its id (id != 0), or was refused / removed (id 0, reason).
    std::function<void(uint8_t slot, uint8_t id, const std::string& reason)> onGuest;
    std::function<void(uint8_t id, bool joined)> onPlayer;
    std::function<void(uint8_t id)> onPlayerChanged;           // someone already here has a new name or look
    std::function<void(const SpawnMsg&)> onSpawn;              // build your copy
    std::function<void(uint16_t id)> onDespawn;                // remove it
    std::function<void(const BreakMsg&)> onBreak;              // break your copy along these borders
    std::function<void(const VoiceMsg&)> onVoice;              // someone's voice for us (speaker = their id)
    std::function<void(uint32_t tick, const NetPlayerState&)> onInputAck; // input replay: our player after our input `tick`
    std::function<void(const EventBatchMsg&)> onEventBatch;    // one net tick's hits, dents and breaks from the host

    // Bytes received so far on the bodies lane as deltas, and as event batches.
    size_t bodyDeltaBytes() const { return m_bodyDeltaBytes; }
    // Bytes received so far as event batches.
    size_t eventBatchBytes() const { return m_eventBatchBytes; }
    // Bytes received so far as snapshots, and the part of them that is bodies (as NetServer::snapshotBodyBytes).
    size_t snapshotBytes() const { return m_snapshotBytes; }
    // The bodies' part of snapshotBytes().
    size_t snapshotBodyBytes() const { return m_snapshotBodyBytes; }

    // The server's session clock (NetServer::sessionTime) at our time `now`, from the snapshots' send times; -1 until
    // the first one arrived. What waves, music and anything else everyone must see the same way are computed from.
    double serverTime(double now) const { return m_clock.valid() ? m_clock.senderNow(now) : -1.0; }

private:
    // Another player as the client knows it: name, look, its states over time, and the newest snapshot that carried it.
    struct Player {
        std::string name, character;
        Timeline<NetPlayerState> states;
        uint32_t lastInMs = 0;    // newest snapshot that carried this player
        bool everIn = false;
    };
    // Reads one message from the server and hands it on.
    void receive(const NetEvent& e);
    // The server time other players are shown at: now on the server's clock, minus the interpolation delay.
    double renderTime(double now) const;
    // Milliseconds since the client started (the states' clock).
    uint32_t timeMs() const { return static_cast<uint32_t>(static_cast<uint64_t>((m_now - m_start) * 1000.0)); }

    ITransport& m_transport;
    NetConfig m_config;
    Status m_status = Status::Idle;
    std::string m_statusText;
    bool m_endedByServer = false;
    PeerId m_server = kNoPeer;
    std::string m_name, m_character;
    uint8_t m_playerId = 0;
    double m_now = 0.0, m_start = 0.0, m_connectStarted = 0.0, m_nextSend = 0.0;
    bool m_started = false;
    ClockOffset m_clock;
    MsClock m_serverMs; // the server's times past the 32 bits
    uint32_t m_lastSnapshotMs = 0;
    bool m_haveSnapshot = false;
    NetPlayerState m_local;
    bool m_hasLocal = false;
    std::map<uint8_t, Player> m_players;
    // A guest on this connection: its name, look, id once the server gives one, and state.
    struct Guest {
        std::string name, character;
        uint8_t id = 0;
        NetPlayerState state;
        bool hasState = false, asked = false;
    };
    std::map<uint8_t, Guest> m_guests; // slot -> guest
    // Asks the server for a guest's id (once, while connected).
    void askGuest(uint8_t slot, Guest& g);
    std::map<uint16_t, Timeline<NetBodyState>> m_bodies;
    BodyDeltaReader m_bodyReader;      // BodyDeltas from the server
    PlayerDeltaReader m_playerReader;  // Snapshot::playerDeltas from the server
    size_t m_bodyDeltaBytes = 0, m_eventBatchBytes = 0;
    size_t m_snapshotBytes = 0, m_snapshotBodyBytes = 0;
    size_t m_badPackets = 0;
    bool m_inputReplay = false;
    uint16_t m_tickHz = 60;
    uint32_t m_hostShapes = 0;
};

} // namespace khy::net
