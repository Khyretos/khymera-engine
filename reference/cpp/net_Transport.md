# khy/net/Transport.h

What moves bytes between game instances, behind one small interface so the replication code (NetSession.h) never knows which one it runs on (docs/NETWORKING.md "Layers"): EnetTransport     ENet over UDP (MIT): LAN, several instances on one PC, host-a-game over the internet with a forwarded port. The default. LoopbackTransport in-process, on a manual clock, with simulated latency, jitter, loss and duplication: the tests. ConditionedTransport  wraps any transport and adds the same simulated conditions (feel 150 ms of lag on a LAN). Later backends (yojimbo for dedicated servers, GameNetworkingSockets for NAT traversal) implement the same interface.

- `enum class Channel : uint8_t`: How a message is sent: reliable (always arrives, in order) or unreliable (may be lost).
- `struct NetEvent`: Something that happened on the network: a peer connected, disconnected, or sent data.
- `enum class Type : uint8_t`: Connected, Disconnected or Received.
- `struct PeerStats`: How a connection is doing: round-trip time, loss and bytes moved.
- `struct LinkConditions`: Simulated network conditions (both directions, per packet).
- `bool active() const`: True when any condition is set.
- `class ITransport`: What moves bytes between game instances; a backend (ENet, WebSocket, loopback) implements it.
- `virtual bool host(uint16_t port, size_t maxPeers, std::string* error = nullptr) = 0`: Listen for peers on `port` (0 = any free port). False + a reason when the port is taken or the socket can't be made.
- `virtual PeerId connect(const std::string& address, uint16_t port, std::string* error = nullptr) = 0`: Start connecting; a Connected (or Disconnected) event follows from poll(). Returns the server's peer id, or kNoPeer on immediate failure.
- `virtual void send(PeerId peer, Channel channel, const uint8_t* data, size_t size) = 0`: Sends `size` bytes to a peer on a channel (queued; poll() sends them).
- `virtual void disconnect(PeerId peer) = 0`: Ends the connection to a peer; a Disconnected event follows from poll().
- `virtual void poll(std::vector<NetEvent>& out) = 0`: Non-blocking: sends what's queued, appends what arrived.
- `virtual PeerStats stats(PeerId peer) const = 0`: Round trip, loss and byte counts for a peer (PeerStats).
- `virtual std::string address(PeerId peer) const`: Where a peer is, for bans and logs ("192.168.1.20"); "" if unknown.
- `virtual uint16_t port() const = 0`: The local port it is bound to (0: none yet).
- `virtual void close() = 0`: Drops every peer and lets go of the port.
- `virtual const char* backendName() const = 0`: Which backend it is ("loopback" for the one below), for logs.
- `void send(PeerId peer, Channel channel, const std::vector<uint8_t>& data)`: Sends bytes to a peer on a channel.
- `class LoopbackNetwork`: A whole simulated network in one process: transports "bind" ports on it and exchange packets through it. Time is manual (advance()), so tests are deterministic and fast: a second of lag takes no wall time.
- `void advance(double seconds)`: Moves the network's clock forward.
- `double now() const`: The network's clock.
- `size_t packetsDropped() const`: How many packets were dropped.
- `struct Packet`: Internals, used by LoopbackTransport.
- `[[nodiscard]] bool bind(uint16_t port)`: Claims a port; false when taken.
- `void unbind(uint16_t port)`: Releases a port.
- `uint16_t freePort()`: A port nobody has.
- `void post(Packet p)`: Puts a packet in flight.
- `void take(uint16_t port, std::vector<Packet>& out)`: Takes the packets due at a port.
- `uint32_t newConnection()`: A new connection number.
- `bool bound(uint16_t port) const`: True when a port is claimed.
- `class LoopbackTransport : public ITransport`: A transport that runs inside one program, for tests and for the host's own player.
- `class ConditionedTransport : public ITransport`: Adds LinkConditions to any transport, on outgoing packets (so two conditioned peers see the sum). Real time (steady clock).
- `ITransport& inner()`: The transport it wraps.
