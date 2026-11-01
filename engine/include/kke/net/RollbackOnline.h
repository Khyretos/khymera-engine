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
// Built with KKE_ENABLE_NET.

#include "kke/net/Matchmaking.h"
#include "kke/net/Relay.h"
#include "kke/net/RollbackLink.h"
#include "kke/net/Transport.h"

#include <memory>
#include <string>

namespace kke::net {

class EnetTransport;
class SecureTransport;

struct RollbackOnlineConfig {
    RollbackLinkConfig link;   // the match: players, input size, game id (also the relay's game id)
    std::string relay;         // "host[:port]": join codes and matchmaking ("" = neither)
    std::string mode = "casual"; // matchmaking queue
    uint16_t firstPort = 27980;  // hosting takes the first free port from here
    uint16_t portRange = 16;
    LinkConditions simulated;  // lag, jitter and loss added to everything sent (testing)
};

class RollbackOnline {
public:
    RollbackOnline(RollbackGame game, const RollbackOnlineConfig& config);
    ~RollbackOnline();

    bool host(const std::string& name, std::string* error = nullptr);
    bool join(const std::string& addressOrCode, const std::string& name, bool spectate = false, std::string* error = nullptr);
    bool findMatch(const std::string& name, int rating, std::string* error = nullptr);
    void update(double now);
    void leave();

    // The match, once hosting or joining (nullptr while a code is looked up or a match searched).
    RollbackLink* link() { return m_link.get(); }
    const RollbackLink* link() const { return m_link.get(); }
    const std::string& status() const { return m_status; }
    std::string joinCode() const;     // hosting through a relay: what friends type ("K7M-Q2P@relay")
    uint16_t port() const;            // the UDP port in use
    bool searching() const { return m_search != nullptr; }
    bool busy() const { return m_link || m_search || m_join; } // anything going on

    RollbackOnlineConfig& config() { return m_config; }

private:
    bool openTransport(bool listen, uint16_t port, std::string* error);
    void startLink();
    void startRelayHost();
    void connectJoined();
    RollbackGame m_game;
    RollbackOnlineConfig m_config;
    std::unique_ptr<ITransport> m_transport;   // ConditionedTransport over ENet
    EnetTransport* m_enet = nullptr;
    std::unique_ptr<SecureTransport> m_secure;
    std::unique_ptr<RollbackLink> m_link;
    std::unique_ptr<RelayHost> m_relayHost;
    std::unique_ptr<RelayJoin> m_join;
    std::unique_ptr<MatchSearch> m_search;
    std::string m_name, m_status;
    bool m_spectate = false, m_matchHosting = false;
    double m_now = 0;
};

} // namespace kke::net
