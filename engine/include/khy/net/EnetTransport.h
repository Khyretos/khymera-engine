#pragma once

#include "khy/net/LocalNetworks.h"
#include "khy/net/Relay.h"
#include "khy/net/Transport.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy::net {

// ENet's process-wide start (WSAStartup on Windows), counted: for other
// code using enet sockets directly (the server directory). Pair them.
bool enetRetain();
// Gives back one enetRetain(); the last one shuts ENet down.
void enetRelease();

// The local IPv4 address every ENet socket binds to: empty = all
// interfaces (the default). The tests set "127.0.0.1", so nothing a test
// run opens is reachable from the network (Windows would ask to let it
// through the firewall). Set it before any socket opens.
void setBindAddress(const std::string& ip);
// That address as ENet's ENetAddress::host: 0 (ENET_HOST_ANY) for all.
uint32_t bindHost();
// G862: the i-th port a joining side tries in the discovery range first..last, starting at `start` (taken modulo the
// range) and going round: each port of the range exactly once. A random start means a game started again on the same PC
// rarely gets the port of the run before it, which the host may still be sending to (that session stays open 10-15 s
// after a kill, and its packets would mix into the new join's).
uint16_t clientDiscoveryPort(uint16_t first, uint16_t last, uint32_t start, uint32_t i);

// ITransport over ENet (MIT, http://enet.bespin.org): reliable ordered and
// unreliable sequenced channels over one UDP socket, with RTT and loss
// measurement and its own keep-alive/timeout. Built when KHY_ENABLE_NET is
// on (the default).
//
// LAN discovery rides on the same socket: a searcher sends a small query
// datagram to the discovery port range (broadcast and localhost), and
// every host's socket answers with its info string. The query can't be
// mistaken for an ENet packet: its first two bytes read as peer id 2891,
// far above any peer count we allow, and ENet's intercept hook sees it
// first. Several hosts on one PC each have their own port in the range,
// so all of them answer.
//
// VPNs need no setup either (docs/NETWORKING.md "Finding games"): a
// tunnel such as WireGuard carries no broadcast, so a search also asks
// every address of each tunnel network (khy/net/LocalNetworks.h), a few
// hundred tiny datagrams spread over the next frames. A host's firewall
// may drop those questions (Windows puts a WireGuard tunnel on the Public
// profile), so a host also announces itself to every tunnel address now
// and then. With discoveryPorts set, a client's socket takes a port in
// that range, the announcements reach it, and each side has sent to the
// other first: both firewalls let the answer and the join through, the
// same way hole punching gets through a NAT.
//
// Join codes (khy/net/Relay.h) ride on the same socket too: relay
// datagrams (sendRaw, onRaw) share the NAT mapping players connect through.
class EnetTransport : public ITransport, public RawSocket {
public:
    EnetTransport();
    ~EnetTransport() override;

    // Listens on UDP `port` for up to maxPeers peers.
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override;
    // Starts connecting to address:port; the Connected event says when it is up.
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override;
    // Sends on the reliable or unreliable channel to one peer.
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;
    // (A peer with more than kMaxWaiting of reliable messages it never confirmed is hung up on; poll() then says Disconnected.)
    // Disconnects a peer after what is queued for it.
    void disconnect(PeerId peer) override;
    // Sends LAN announcements and queued datagrams, then collects every event without blocking.
    void poll(std::vector<NetEvent>& out) override;
    // G823: how long packets waited for the frame. ENet is read when the game polls, so a packet has lain in the OS buffer since
    // somewhere in the time between two polls; that time is an UPPER bound of its wait (the kernel's arrival time is not read).
    // Since the last call: the packets that arrived, the average and the longest of those bounds (ms). Resets the counts.
    struct PacketWait {
        uint64_t packets = 0;
        double averageMs = 0.0, maxMs = 0.0;
    };
    // The counts since the last call (see PacketWait).
    PacketWait takePacketWait();
    // A peer's round trip, loss and traffic; zeros for an unknown peer.
    PeerStats stats(PeerId peer) const override;
    // A peer's address as text ("" for an unknown one).
    std::string address(PeerId peer) const override;
    // The local port its socket is bound to (0 while none is open).
    uint16_t port() const override { return m_port; }
    // Disconnects every peer gracefully (up to a quarter second), then closes the socket.
    void close() override;
    // "ENet".
    const char* backendName() const override { return "ENet"; }
    // The local address the socket is bound to ("0.0.0.0" = every
    // interface); empty while none is open.
    std::string boundAddress() const;
    // The vector send() from ITransport.
    using ITransport::send;

    // Biggest message sent or taken, as over WebSocket: ENet makes room for a whole message at its first piece, and takes
    // 32 MB from anyone when nothing is said.
    static constexpr size_t kMaxMessage = size_t{1} << 20;
    // Messages of one peer that wait for a missing earlier one, above which no new ones are taken until it comes.
    static constexpr size_t kMaxReceiveWaiting = size_t{2} << 20;
    // Reliable bytes one peer may leave unconfirmed: they can't be dropped, so above this it is hung up on.
    static constexpr size_t kMaxWaiting = size_t{8} << 20;

    // --- relay datagrams (RawSocket)
    // A client's socket before connect(), so a join code's lookup and
    // punches go out from the port the connection will use.
    [[nodiscard]] bool open(std::string* error = nullptr) { return ensureClientHost(error); }
    // One datagram from the game's own socket; false when not open, the address is unknown, or the send failed.
    bool sendRaw(const std::string& host, uint16_t port, const std::vector<uint8_t>& data) override;
    // A host name as an IPv4 address ("" when it can't be found; may block on DNS).
    std::string resolve(const std::string& host) override;
    // Where a peer really is when it came through a relay (the relay's
    // port for it -> the player's address): bans and logs use this.
    std::function<std::string(const std::string& host, uint16_t port)> realAddress;

    // --- LAN discovery
    struct LanGame {
        std::string address;   // "192.168.1.20"
        // The port its game listens on.
        uint16_t port = 0;
        std::string info;      // what the host set with setDiscoveryInfo
        double seenAt = 0.0;   // when it last answered or announced (steady clock, s)
    };
    // What this host answers discovery queries with (name, players, ...).
    void setDiscoveryInfo(const std::string& info) { m_discoveryInfo = info; }
    // The discovery port range. Set before host() or connect(): a client
    // socket then takes a free port in it, starting at a random one of the
    // first kSweepPorts (G862), and a host announces itself on tunnels to
    // those first few ports (where clients are).
    void setDiscoveryPorts(uint16_t first, uint16_t last);
    // G862: the next client socket takes this port only when no other port of the range is free (a join that failed because
    // the host was still sending an earlier session to that port tries again from another; 0 = none).
    void avoidClientPort(uint16_t port) { m_avoidClientPort = port; }
    // Sends a query to every port in [firstPort, lastPort] on the LAN
    // broadcast addresses and on localhost, and to the first few of
    // those ports on every address of each VPN tunnel. Answers (and
    // hosts' announcements) arrive through poll() and collect in
    // lanGames(); a game that stops answering drops out after a while.
    bool discover(uint16_t firstPort, uint16_t lastPort);
    // The games found so far (discover()).
    const std::vector<LanGame>& lanGames() const { return m_lanGames; }
    // Ports asked on each tunnel address (a PC rarely hosts more games).
    static constexpr uint16_t kSweepPorts = 4;
    static constexpr double kAnnounceEvery = 4.0; // s, while hosting
    static constexpr double kForgetAfter = 10.0;  // s without an answer
    static constexpr size_t kMaxLanGames = 256;   // the list grows no further (anyone on the network can send answers)
    // The networks searches and announcements go to (tests point it at
    // a pretend tunnel on loopback).
    std::function<std::vector<LocalNetwork>()> listNetworks = localNetworks;

    // Internal: ENet's intercept callback, for a datagram on this
    // transport's socket.
    int intercept();

private:
    // Opens a client socket when there is none yet (in the discovery range when there is one); false with the reason when it can't.
    bool ensureClientHost(std::string* error);
    struct Datagram { uint32_t host = 0; uint16_t port = 0; bool announce = false; }; // host byte order
    // Hosting: when few places are left, frees those held by connections that never answered or that we hung up on (G1009).
    void freeHeldPlaces(double t);
    static constexpr double kHeldAtLeast = 0.5; // s: such a place is never taken back sooner
    double m_heldAt = 0.0;                      // the last freeHeldPlaces()
    // Queues a query (or an announcement) to every address of each local network on those ports.
    void queueSweep(uint16_t firstPort, uint16_t lastPort, bool announce);
    // Sends the next slice of queued datagrams.
    void sendQueued();
    // Queues the next LAN announcement sweep and schedules the one after.
    void announceNow(double t);
    uint16_t m_discoveryFirst = 0, m_discoveryLast = 0;
    uint16_t m_avoidClientPort = 0; // avoidClientPort
    std::vector<Datagram> m_outbox; // a sweep, sent a slice each poll()
    double m_announceAt = 0.0;
    double m_searchedAt = -1e9; // the last discover()
    bool m_hosting = false;     // host() opened the socket, not a client
    double m_lastPollAt = 0.0, m_waitSumMs = 0.0, m_waitMaxMs = 0.0; // takePacketWait
    uint64_t m_waitPackets = 0;
    // ENet's host and peers, kept out of this header: ENet's own struct
    // tags (_ENetHost) are names reserved to the implementation.
    struct Enet;
    std::unique_ptr<Enet> m_enet;
    bool m_initialized = false;
    uint16_t m_port = 0;
    PeerId m_nextPeer = 1;
    std::string m_discoveryInfo;
    std::vector<LanGame> m_lanGames;
};

} // namespace khy::net
