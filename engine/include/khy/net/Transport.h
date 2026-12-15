#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace khy::net {

// What moves bytes between game instances, behind one small interface so
// the replication code (NetSession.h) never knows which one it runs on
// (docs/NETWORKING.md "Layers"):
//   EnetTransport     ENet over UDP (MIT): LAN, several instances on one
//                     PC, host-a-game over the internet with a forwarded
//                     port. The default.
//   LoopbackTransport in-process, on a manual clock, with simulated
//                     latency, jitter, loss and duplication: the tests.
//   ConditionedTransport  wraps any transport and adds the same simulated
//                     conditions (feel 150 ms of lag on a LAN).
// Later backends (yojimbo for dedicated servers, GameNetworkingSockets for
// NAT traversal) implement the same interface.
//
// Two channels, the pair every action game needs:
//   Reliable    ordered, delivered exactly once (joins, events, chat)
//   Unreliable  may be lost, never retried (snapshots, player states:
//               a late one is useless, the next one supersedes it)

using PeerId = uint32_t;
constexpr PeerId kNoPeer = 0;

// How a message is sent: reliable (always arrives, in order) or unreliable (may be lost).
enum class Channel : uint8_t { Reliable = 0, Unreliable = 1 };

// Something that happened on the network: a peer connected, disconnected, or sent data.
struct NetEvent {
    // Connected, Disconnected or Received.
    enum class Type : uint8_t { Connected, Disconnected, Received };
    Type type = Type::Received;
    PeerId peer = kNoPeer;
    Channel channel = Channel::Reliable;
    std::vector<uint8_t> data;
};

// How a connection is doing: round-trip time, loss and bytes moved.
struct PeerStats {
    float rttMs = 0.0f;
    float lossPercent = 0.0f;
    uint64_t bytesSent = 0, bytesReceived = 0;
    // Packets behind those bytes (0 where the backend doesn't count them): each carries a layer's own bytes on top,
    // such as SecureTransport::kOverhead, so a meter can tell that apart from the messages (G854).
    uint64_t packetsSent = 0, packetsReceived = 0;
};

// Simulated network conditions (both directions, per packet).
struct LinkConditions {
    float latencyMs = 0.0f;       // one way
    float jitterMs = 0.0f;        // +- uniform, per packet (reorders unreliable packets)
    float lossPercent = 0.0f;     // unreliable packets only; reliable ones arrive late instead
    float duplicatePercent = 0.0f; // unreliable packets only
    // True when any condition is set.
    bool active() const { return latencyMs > 0.0f || jitterMs > 0.0f || lossPercent > 0.0f || duplicatePercent > 0.0f; }
};

// Largest message a game should send: fits one UDP packet on any path
// (1200 bytes of payload, below every real-world MTU) so nothing is
// fragmented. Bigger reliable messages work but cost fragments.
constexpr size_t kMaxUnreliableBytes = 1200;

// What moves bytes between game instances; a backend (ENet, WebSocket, loopback) implements it.
class ITransport {
public:
    virtual ~ITransport() = default;
    // Listen for peers on `port` (0 = any free port). False + a reason when
    // the port is taken or the socket can't be made.
    virtual bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) = 0;
    // Start connecting; a Connected (or Disconnected) event follows from
    // poll(). Returns the server's peer id, or kNoPeer on immediate failure.
    virtual PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) = 0;
    // Sends `size` bytes to a peer on a channel (queued; poll() sends them).
    virtual void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) = 0;
    // Ends the connection to a peer; a Disconnected event follows from poll().
    virtual void disconnect(PeerId peer) = 0;
    // Non-blocking: sends what's queued, appends what arrived.
    virtual void poll(std::vector<NetEvent>& out) = 0;
    // Round trip, loss and byte counts for a peer (PeerStats).
    virtual PeerStats stats(PeerId peer) const = 0;
    // Where a peer is, for bans and logs ("192.168.1.20"); "" if unknown.
    virtual std::string address(PeerId peer) const { (void)peer; return {}; }
    // The local port it is bound to (0: none yet).
    virtual uint16_t port() const = 0;
    // Drops every peer and lets go of the port.
    virtual void close() = 0;
    // Which backend it is ("loopback" for the one below), for logs.
    virtual const char* backendName() const = 0;

    // Sends bytes to a peer on a channel.
    void send(PeerId peer, Channel channel, const std::vector<uint8_t>& data) { send(peer, channel, data.data(), data.size()); }
};

// ------------------------------------------------------------------ loopback

// A whole simulated network in one process: transports "bind" ports on it
// and exchange packets through it. Time is manual (advance()), so tests are
// deterministic and fast: a second of lag takes no wall time.
class LoopbackNetwork {
public:
    // An empty network; `seed` makes its random choices (lost and late packets) repeat run to run.
    explicit LoopbackNetwork(uint32_t seed = 1) : m_random(seed) {}
    LinkConditions conditions;
    // Moves the network's clock forward.
    void advance(double seconds) { m_now += seconds; }
    // The network's clock.
    double now() const { return m_now; }
    // How many packets were dropped.
    size_t packetsDropped() const { return m_dropped; }

    // Internals, used by LoopbackTransport.
    struct Packet {
        double deliverAt;
        uint64_t order;              // FIFO among equal times
        uint16_t toPort, fromPort;
        uint32_t connection;         // which connection the packet belongs to
        NetEvent::Type type;
        Channel channel;
        std::vector<uint8_t> data;
    };
    // Claims a port; false when taken.
    [[nodiscard]] bool bind(uint16_t port);
    // Releases a port.
    void unbind(uint16_t port);
    // A port nobody has.
    uint16_t freePort();
    // Puts a packet in flight.
    void post(Packet p);
    // Takes the packets due at a port.
    void take(uint16_t port, std::vector<Packet>& out);
    // A new connection number.
    uint32_t newConnection() { return ++m_connections; }
    // True when a port is claimed.
    bool bound(uint16_t port) const;

private:
    // When a packet sent now arrives: latency plus jitter; a reliable one never before the last on its link.
    double deliveryTime(bool reliable, uint64_t linkKey);
    double m_now = 0.0;
    std::mt19937 m_random;
    std::vector<uint16_t> m_ports;
    std::vector<Packet> m_inFlight;
    std::map<uint64_t, double> m_lastReliable; // per link: reliable stays in order
    uint64_t m_order = 0;
    uint32_t m_connections = 0;
    size_t m_dropped = 0;
};

// A transport that runs inside one program, for tests and for the host's own player.
class LoopbackTransport : public ITransport {
public:
    // A transport on that network (which must outlive it).
    explicit LoopbackTransport(LoopbackNetwork& network) : m_net(network) {}
    ~LoopbackTransport() override { close(); }

    // Claims `port` on the network (0: a free one).
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override;
    // Connects to `port` on the network (the address is ignored: every port is reachable), from a free port of its own.
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override;
    // Posts the data to the peer (dropped while not connected).
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;
    // Tells the peer and forgets it.
    void disconnect(PeerId peer) override;
    // Takes the packets due at this port: connects, data and disconnects.
    void poll(std::vector<NetEvent>& out) override;
    // Bytes sent and received, with the network's latency and loss.
    PeerStats stats(PeerId peer) const override;
    // "loopback:<port>" ("" for an unknown peer).
    std::string address(PeerId peer) const override;
    // The port it has (0 before host or connect).
    uint16_t port() const override { return m_port; }
    // Disconnects every peer and gives the port back.
    void close() override;
    // "loopback".
    const char* backendName() const override { return "loopback"; }
    using ITransport::send;

private:
    // One connection: the other side's port, the connection number, stats, and whether it is up.
    struct Peer { uint16_t port; uint32_t connection; PeerStats stats; bool connected; };
    // The peer with that port and connection, or kNoPeer.
    PeerId peerFor(uint16_t port, uint32_t connection) const;
    LoopbackNetwork& m_net;
    uint16_t m_port = 0;
    size_t m_maxPeers = 0;
    bool m_listening = false;
    std::map<PeerId, Peer> m_peers;
    PeerId m_nextPeer = 1;
};

// ------------------------------------------------------------------ conditioner

// Adds LinkConditions to any transport, on outgoing packets (so two
// conditioned peers see the sum). Real time (steady clock).
class ConditionedTransport : public ITransport {
public:
    // Wraps `inner` (it owns it); `seed` makes the lost and late packets repeat.
    explicit ConditionedTransport(std::unique_ptr<ITransport> inner, uint32_t seed = 7);
    LinkConditions conditions;
    // The transport it wraps.
    ITransport& inner() { return *m_inner; }

    // The inner transport's host().
    bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) override { return m_inner->host(port, maxPeers, error); }
    // The inner transport's connect().
    PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) override {
        return m_inner->connect(address, port, error);
    }
    // Sends through the conditions: an unreliable packet may be lost, every packet delayed by latency and jitter (a reliable one in order).
    void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) override;
    // The inner transport's disconnect().
    void disconnect(PeerId peer) override { m_inner->disconnect(peer); }
    // Sends the delayed packets now due, then polls the inner transport.
    void poll(std::vector<NetEvent>& out) override;
    // The inner transport's stats, the added latency both ways on the round trip.
    PeerStats stats(PeerId peer) const override;
    // The inner transport's address().
    std::string address(PeerId peer) const override { return m_inner->address(peer); }
    // The inner transport's port().
    uint16_t port() const override { return m_inner->port(); }
    // Drops the delayed packets and closes the inner transport.
    void close() override;
    // The inner transport's name.
    const char* backendName() const override { return m_inner->backendName(); }
    using ITransport::send;

private:
    // A packet held back until `at` (steady seconds); `order` keeps sends in order at the same time.
    struct Delayed { double at; uint64_t order; PeerId peer; Channel channel; std::vector<uint8_t> data; };
    std::unique_ptr<ITransport> m_inner;
    std::mt19937 m_random;
    std::vector<Delayed> m_queue;
    std::map<PeerId, double> m_lastReliable;
    uint64_t m_order = 0;
};

} // namespace khy::net
