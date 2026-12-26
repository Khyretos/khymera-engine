# khy/server/Directory.h

The directory role: a server list anyone can run (docs/SERVER_HOSTING.md "Servers helping each other"). Public servers send it a heartbeat every kHeartbeatSeconds; games ask it for the servers of their game. All of it is small JSON datagrams on one UDP port, each starting with kMagic.

- `struct DirectoryEntry`: It is built to be put on the internet: - an entry's address is where its heartbeats come from, never what the packet claims (so nobody can list someone else's machine); - at most kMaxPerAddress entries per address, kMaxEntries in all; - queries are rate-limited per address, and must be padded to kMinQueryBytes so an answer (at most kMaxDatagram) is never much bigger than the question: spoofing a query can't turn the directory into an amplifier; - heartbeats get no answer at all.
- `class DirectoryRegistry`: The list of game servers that announced themselves.
- `std::string heartbeat(DirectoryEntry e, const std::string& sourceAddress, double now)`: "" when listed (or refreshed); otherwise why not.
- `bool bye(const std::string& sourceAddress, uint16_t port)`: A server stopping: gone at once (only from its own address).
- `void expire(double now)`: drops servers with no heartbeat for kDirectoryTimeoutSeconds
- `std::vector<DirectoryEntry> list(const std::string& game) const`: Servers of `game` ("" = every game), in a stable order.
- `size_t size() const`: servers listed
- `void setLocalHost(std::string host)`: Row 83 (server kit): the public name of the directory's own machine ("" = none, the default). A server whose heartbeats come from a private or loopback address (the same machine, a Docker network, the same LAN: only the directory's own operator's network) is listed at this host instead, so a server, a relay and a directory started together (build-setup/docker/server/docker-compose.kit.yml) list a server players can reach. Public sources are still listed where they come from: nobody can list someone else's machine.
- `const std::string& localHost() const`: 
- `static bool isPrivateAddress(const std::string& address)`: 127/8, 10/8, 172.16/12, 192.168/16, 169.254/16, 100.64/10 (carrier NAT), ::1, fc00::/7, fe80::/10.
- `class RateLimiter`: Queries allowed per address: a burst of `burst`, then `perSecond`.
- `bool allow(const std::string& address, double now)`: True when the address may send another request now.
- `struct DirectoryQuery`: A question to the directory: which game and where to start.
- `struct DirectoryList`: The directory's answer: some servers and where the next page starts.
- `struct DirectoryHeartbeat`: A server announcing itself, or saying goodbye.
- `std::vector<uint8_t> encode(const DirectoryHeartbeat& m)`: Turns a DirectoryHeartbeat into bytes.
- `std::vector<uint8_t> encode(const DirectoryQuery& m)`: padded to kMinQueryBytes
- `std::vector<uint8_t> encodeList(const std::vector<DirectoryEntry>& all, uint32_t from)`: Fits as many of `all` from `from` as go in one datagram.
- `enum class DirectoryMessage : uint8_t`: The kinds of directory message.
- `struct DirectoryDecoded`: A directory message after reading it.
- `DirectoryDecoded decodeDirectory(const uint8_t* data, size_t size)`: None for anything that isn't a well-formed directory datagram (including an unpadded query).
