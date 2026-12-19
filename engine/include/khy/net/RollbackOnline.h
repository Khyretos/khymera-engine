#pragma once
// A rollback match over the internet in a few calls (ENG-F55, F58;
// docs/NETWORKING.md "Rollback"). It puts RollbackLink on a real socket:
// ENet over UDP, every packet encrypted (SecureTransport), lag and loss to
// try it with (ConditionedTransport), and the relay for the three ways in:
//
//   host(name)                      a port of its own (27980 and up); with a relay set, a join code too
//   join("192.168.1.20", name)      an address (and :port), or a code: "K7M-Q2P" or "K7M-Q2P@relay"
//   findMatch(name, rating)         the relay's matchmaker: seat 0 hosts, the others join its code
//
// Then each frame update(now), and each fixed tick link().tick(input).
// Built with KHY_ENABLE_NET.
//
// Replays (ENG-F54, docs/DETERMINISM.md "Online games"): give config().tape
// a writer and everything the match receives is recorded (a TapeTransport
// over the encrypted connection), with the host's seed and the
// matchmaker's choices; give it a reader instead and host, join and
// findMatch play that recording back with no network.

#include "khy/net/Matchmaking.h"
#include "khy/net/Relay.h"
#include "khy/net/RollbackLink.h"
#include "khy/net/TapeTransport.h"
#include "khy/net/Transport.h"

#include <memory>
#include <string>

namespace khy::net {

class EnetTransport;
class SecureTransport;

// The settings of an online match: the link, the relay and matchmaking.
struct RollbackOnlineConfig {
    RollbackLinkConfig link;   // the match: players, input size, game id (also the relay's game id)
    std::string relay;         // "host[:port]": join codes and matchmaking ("" = neither)
    std::string mode = "casual"; // matchmaking queue
    uint16_t firstPort = 27980;  // hosting takes the first free port from here
    uint16_t portRange = 16;
    LinkConditions simulated;  // lag, jitter and loss added to everything sent (testing)
    TapeIo tape;               // replays: write = record the match, next/take = play one back (no network)
};

// A rollback match over the internet in a few calls.
class RollbackOnline {
public:
    RollbackOnline(RollbackGame game, const RollbackOnlineConfig& config);
    ~RollbackOnline();

    // Hosts a match.
    bool host(const std::string& name, std::string* error = nullptr);
    // Joins a match by address or code, to play or watch.
    bool join(const std::string& addressOrCode, const std::string& name, bool spectate = false, std::string* error = nullptr);
    // Looks for a match with a player of a similar rating.
    bool findMatch(const std::string& name, int rating, std::string* error = nullptr);
    // Keeps it running; call every frame with the time.
    void update(double now);
    // Leaves the match.
    void leave();

    // The match, once hosting or joining (nullptr while a code is looked up or a match searched).
    RollbackLink* link() { return m_link.get(); }
    const RollbackLink* link() const { return m_link.get(); } // the match (read only)
    const std::string& status() const { return m_status; }    // a line for the UI: hosting, searching, why it failed
    std::string joinCode() const;     // hosting through a relay: what friends type ("K7M-Q2P@relay")
    uint16_t port() const;            // the UDP port in use
    bool searching() const { return m_search != nullptr || m_tapeMatch; } // looking for a match (findMatch)
    bool busy() const { return m_link || m_search || m_join || m_tapeJoin || m_tapeMatch; } // anything going on
    bool playingTape() const { return static_cast<bool>(m_config.tape.next); } // playing a replay back (no network)

    // The settings, to change.
    RollbackOnlineConfig& config() { return m_config; }

private:
    // ENet, with the simulated conditions, encryption and the replay tape over it (or the tape alone, playing a
    // replay); listening on `port` when hosting. False (and `error`) when the port can't be had.
    [[nodiscard]] bool openTransport(bool listen, uint16_t port, std::string* error);
    // Makes the match's link over the tape, with a seed: the config's, the replay's, or a fresh random one (noted).
    void startLink();
    // Hosting with a relay: asks it for a join code (status says why when there is none).
    void startRelayHost();
    // A code was looked up: joins the address the relay gave, trusting only the key it vouched for.
    void connectJoined();
    void note(const std::string& line);              // recording: a line of the replay
    const std::string* tapeLine(const char* prefix); // playing: the next line if it starts with prefix
    // Playing: the matchmaker's choices (host, search again, join, stop) as the recording made them.
    void updateFromTape();
    RollbackGame m_game;
    RollbackOnlineConfig m_config;
    std::unique_ptr<ITransport> m_transport;   // ConditionedTransport over ENet
    EnetTransport* m_enet = nullptr;
    std::unique_ptr<SecureTransport> m_secure;
    std::unique_ptr<TapeTransport> m_tape;     // over m_secure, or alone playing a replay: what the link uses
    bool m_tapeJoin = false;                   // playing: joined by code, the connection comes when the recording made it
    bool m_tapeMatch = false;                  // playing: the matchmaker's choices come from the recording
    std::unique_ptr<RollbackLink> m_link;
    std::unique_ptr<RelayHost> m_relayHost;
    std::unique_ptr<RelayJoin> m_join;
    std::unique_ptr<MatchSearch> m_search;
    std::string m_name, m_status;
    bool m_spectate = false, m_matchHosting = false;
    double m_now = 0;
};

} // namespace khy::net
