# khy/net/EnetTransport.h

ENet's process-wide start (WSAStartup on Windows), counted: for other code using enet sockets directly (the server directory). Pair them.

- `bool enetRetain()`: ENet's process-wide start (WSAStartup on Windows), counted: for other code using enet sockets directly (the server directory). Pair them.
- `void enetRelease()`: Gives back one enetRetain(); the last one shuts ENet down.
- `void setBindAddress(const std::string& ip)`: The local IPv4 address every ENet socket binds to: empty = all interfaces (the default). The tests set "127.0.0.1", so nothing a test run opens is reachable from the network (Windows would ask to let it through the firewall). Set it before any socket opens.
- `uint32_t bindHost()`: That address as ENet's ENetAddress::host: 0 (ENET_HOST_ANY) for all.
- `uint16_t clientDiscoveryPort(uint16_t first, uint16_t last, uint32_t start, uint32_t i)`: G862: the i-th port a joining side tries in the discovery range first..last, starting at `start` (taken modulo the range) and going round: each port of the range exactly once. A random start means a game started again on the same PC rarely gets the port of the run before it, which the host may still be sending to (that session stays open 10-15 s after a kill, and its packets would mix into the new join's).
- `class EnetTransport : public ITransport, public RawSocket`: Join codes (khy/net/Relay.h) ride on the same socket too: relay datagrams (sendRaw, onRaw) share the NAT mapping players connect through.
- `struct PacketWait`: G823: how long packets waited for the frame. ENet is read when the game polls, so a packet has lain in the OS buffer since somewhere in the time between two polls; that time is an UPPER bound of its wait (the kernel's arrival time is not read). Since the last call: the packets that arrived, the average and the longest of those bounds (ms). Resets the counts.
- `PacketWait takePacketWait()`: The counts since the last call (see PacketWait).
- `std::string boundAddress() const`: The local address the socket is bound to ("0.0.0.0" = every interface); empty while none is open.
- `[[nodiscard]] bool open(std::string* error = nullptr)`: --- relay datagrams (RawSocket) A client's socket before connect(), so a join code's lookup and punches go out from the port the connection will use.
- `std::function<std::string(const std::string& host, uint16_t port)> realAddress`: Where a peer really is when it came through a relay (the relay's port for it -> the player's address): bans and logs use this.
- `struct LanGame`: --- LAN discovery
- `void setDiscoveryInfo(const std::string& info)`: What this host answers discovery queries with (name, players, ...).
- `void setDiscoveryPorts(uint16_t first, uint16_t last)`: The discovery port range. Set before host() or connect(): a client socket then takes a free port in it, starting at a random one of the first kSweepPorts (G862), and a host announces itself on tunnels to those first few ports (where clients are).
- `void avoidClientPort(uint16_t port)`: G862: the next client socket takes this port only when no other port of the range is free (a join that failed because the host was still sending an earlier session to that port tries again from another; 0 = none).
- `bool discover(uint16_t firstPort, uint16_t lastPort)`: Sends a query to every port in [firstPort, lastPort] on the LAN broadcast addresses and on localhost, and to the first few of those ports on every address of each VPN tunnel. Answers (and hosts' announcements) arrive through poll() and collect in lanGames(); a game that stops answering drops out after a while.
- `const std::vector<LanGame>& lanGames() const`: The games found so far (discover()).
- `int intercept()`: Internal: ENet's intercept callback, for a datagram on this transport's socket.
