#pragma once
// Rollback over a real connection (ENG-F55, docs/NETWORKING.md "Rollback"):
// kke/Rollback.h does the guessing and re-running, this puts it on an
// ITransport so two (up to eight) machines can play, and anyone else can
// watch.
//
//   host                          guests (players)        spectators
//   ----                          ----------------        ----------
//   host(port)          <-------  join(address)           join(address, spectate)
//   seats 1.. filled -> Start --> Start (seed, names)     Start + every input so far
//   tick(input) <-- unreliable rollback packets -->       Inputs (reliable, confirmed only)
//
// Peer to peer in the sense that matters: there is no server and nobody is
// the authority. Every player runs the whole game and the host is only the
// one the others connected to; it passes the guests' packets on to each
// other (a star, so that one forwarded port or one join code is enough for
// a whole match) and sends spectators the inputs once every player's input
// for a frame is known. A spectator runs the same game on those inputs,
// never guesses, never rolls back, and can come in late: it gets every
// input from frame 0 and runs through them faster than real time.
//
// The transport is the caller's: EnetTransport (wrapped in SecureTransport:
// every packet encrypted) for real games, LoopbackTransport for tests. A
// join code works too: hosting registers with a relay (kke/net/Relay.h),
// joining looks the code up and connects where the relay says.
// kke::RollbackNet (kke/RollbackNet.h) does all of that for a game.

#include "kke/Rollback.h"
#include "kke/net/Transport.h"

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace kke::net {

// The settings of the link: the rollback settings and the connection.
struct RollbackLinkConfig {
    RollbackConfig rollback;   // players, input size, delay, prediction (the host's are used by everyone)
    std::string game;          // only peers of the same game ("local.rollback_duel") and version may join
    uint32_t gameVersion = 1;
    int maxSpectators = 8;
    uint64_t seed = 0;         // host: handed to every player and spectator with Start (the match's random numbers)
    int skipCooldown = 3;      // frame pacing: after skipping a tick to let the others catch up, run at least this many
    int spectatorCatchUp = 8;  // a spectator behind by more than spectatorDelay runs up to this many frames per tick
    int spectatorDelay = 6;    // frames a spectator keeps in hand against bursts (the frames it watches are this far behind)
};

// Something that happened in the match: joined, started, ended and so on.
struct RollbackLinkEvent {
    // What happened.
    enum class Kind : uint8_t {
        Joined,      // `seat` (or a spectator: seat -1) joined, `name`
        Started,     // every seat is taken: the match runs
        Left,        // `seat` left at `frame` (from then their input is zeros, on every machine)
        Desync,      // the states differ at `frame` with `seat`: the game is not deterministic
        HostLost,    // a guest or spectator lost the host
        Refused,     // joining failed: `name` holds why
    } kind = Kind::Joined;
    int seat = -1;
    int frame = 0;
    std::string name;
};

// Rollback over a real connection: it gathers the players, starts the match and swaps inputs.
class RollbackLink {
// Where the link is: idle, connecting, lobby, playing, spectating or ended.
public:
    enum class Phase : uint8_t { Idle, Connecting, Lobby, Playing, Spectating, Ended };
    // What a tick did: advanced a frame, waited, and so on.
    enum class Tick : uint8_t {
        Advanced,  // one new frame was simulated (plus any re-run)
        Waited,    // too far ahead of the others' inputs: nothing simulated, try again next tick
        Skipped,   // ahead of the others: this tick is given up so they can catch up (frame pacing)
        Watched,   // spectator: `framesWatched()` frames were run this tick (0 when none had arrived)
        NotRunning // not in a match
    };

    RollbackLink(ITransport& transport, RollbackGame game, const RollbackLinkConfig& config);
    ~RollbackLink();
    RollbackLink(const RollbackLink&) = delete;
    RollbackLink& operator=(const RollbackLink&) = delete;

    // Seat 0, waiting for config.rollback.players - 1 guests.
    bool host(uint16_t port, const std::string& name, std::string* error = nullptr);
    // Seat 0 on a transport the caller already made listen (host() it with room for
    // players - 1 + maxSpectators peers): matchmaking hosts on the socket the relay saw.
    [[nodiscard]] bool listen(const std::string& name);
    // A seat (or, with `spectate`, or when the match is full or running, a place to watch).
    bool join(const std::string& address, uint16_t port, const std::string& name, bool spectate = false, std::string* error = nullptr);
    // Every frame (or every tick): sends and receives. Cheap.
    void update();
    // One fixed tick of the game: the local input in, the game advanced (players), or the next
    // confirmed frames run (spectators). The input is ignored for spectators.
    Tick tick(const Bytes& localInput);
    // A tick without a new frame: corrections are still made and packets still sent, so the others
    // keep hearing this machine (the end of a match, a pause every player agreed on).
    void hold();
    // Says goodbye to every peer (host) or to the host (guest), sends it, and goes back to Idle. Does nothing when idle.
    void leave();
    // leave() closes the transport after the goodbyes (false: its owner closes it, and may reuse it).
    bool closesTransport = true;

    // Where the link is.
    Phase phase() const { return m_phase; }
    // True when this machine hosts.
    bool isHost() const { return m_isHost; }
    int seat() const { return m_seat; }                  // -1: spectator or not in a match
    // How many seats the match has (config.rollback.players).
    int players() const { return m_config.rollback.players; }
    // The match's random seed: the host's config.seed, handed to everyone with Start.
    uint64_t seed() const { return m_seed; }
    const std::vector<std::string>& names() const { return m_names; } // by seat, once known
    int spectators() const;                              // host: watching now
    int frame() const;                                   // the frame about to be simulated (spectator: watched)
    // Spectator: how many frames the last tick() ran.
    int framesWatched() const { return m_watchedThisTick; }
    // Spectator: how many complete frames have arrived and wait to be run.
    int spectatorBacklog() const { return static_cast<int>(m_spectatorQueue.size()); }
    float rttMs() const;                                 // to the host (guest), the slowest guest (host)
    // The rollback session of a player in a match; nullptr otherwise.
    const RollbackSession* session() const { return m_session.get(); }
    // The session's rollback stats; nullptr without a session.
    const RollbackStats* stats() const { return m_session ? &m_session->stats() : nullptr; }
    // How many ticks were given up for frame pacing (Tick::Skipped).
    uint64_t skippedTicks() const { return m_skipped; }
    // The joined/started/left/desync/... events since the last call, oldest first; the list is emptied.
    std::vector<RollbackLinkEvent> takeEvents();

    // Every frame's inputs once every player's is known (players and spectators alike), from frame 0:
    // a recording of the match. inputLog()[f][seat].
    const std::vector<std::vector<Bytes>>& inputLog() const { return m_log; }
    // The frames of inputLog() that are complete (every seat known). Frames above are partly known.
    int loggedFrames() const { return m_logComplete; }

    // The protocol version on the wire; a peer with another one is refused.
    static constexpr uint8_t kProtocol = 1;

private:
    // One connection the host knows about: its seat, name and how far a spectator has been sent.
    struct Peer {
        int seat = -1;          // -1 spectator, -2 not yet said hello
        std::string name;
        bool spectator = false;
        int sentInputs = 0;     // spectators: frames of inputLog() sent
    };
    // Passes a transport event to handleHost() or handleGuest().
    void handle(const NetEvent& e);
    // Host: a peer connected (waits for hello), said hello (seat or spectator place, or refused), left, or sent packets.
    void handleHost(const NetEvent& e);
    // Guest or spectator: sends hello once connected, then takes lobby, start, inputs and packets from the host.
    void handleGuest(const NetEvent& e);
    // Starts the match on this machine in `seat` (negative: as a spectator) with an empty input log.
    void begin(int seat);
    // Host: sends Start to every peer that said hello, then begins in seat 0.
    void startMatch();
    // Host: sends the seat count and the names so far to every peer that said hello.
    void sendLobby();
    // Sends this machine's rollback packet: host to every player (then the spectators' inputs), guest to the host.
    void sendPackets();
    // Host: sends each spectator the complete frames of the input log it does not have yet, in batches.
    void sendToSpectators();
    // Records `player`'s input for `frame` in the log; a seat that has left gets zeros.
    void logInput(int player, int frame, const Bytes& input);
    // Marks `seat` as gone from `frame` (negative: right after its last known frame); its input is zeros from then on.
    void dropPlayer(int seat, int frame);
    void pushEvent(RollbackLinkEvent::Kind kind, int seat, int frame = 0, const std::string& name = {});
    // The Start message: the seed, the seat count and the names.
    Bytes startMessage() const;

    ITransport& m_transport;
    RollbackGame m_game;
    RollbackLinkConfig m_config;
    Phase m_phase = Phase::Idle;
    bool m_isHost = false;
    int m_seat = -1;
    uint64_t m_seed = 0;
    PeerId m_hostPeer = kNoPeer;
    std::string m_name;
    bool m_wantSpectate = false;
    std::map<PeerId, Peer> m_peers;
    std::vector<std::string> m_names;
    std::unique_ptr<RollbackSession> m_session;
    std::unique_ptr<RollbackDriver> m_driver;
    std::vector<std::vector<Bytes>> m_log;
    std::vector<int> m_logCount;  // seats known, by frame
    std::vector<int> m_leftAt;    // by seat: the frame they left at (-1: still in)
    int m_logComplete = 0;
    std::deque<std::vector<Bytes>> m_spectatorQueue;
    int m_spectatorFrame = 0;
    int m_watchedThisTick = 0;
    int m_sinceSkip = 0;
    uint64_t m_skipped = 0;
    std::vector<RollbackLinkEvent> m_events;
    std::vector<NetEvent> m_scratch;
};

} // namespace kke::net
