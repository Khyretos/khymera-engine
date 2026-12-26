# khy/server/DirectoryNet.h

The directory role on the network (khy/server/Directory.h has the rules and the datagrams). Built with KHY_ENABLE_NET.

- `class UdpSocket`: One non-blocking UDP socket (ENet's portable socket calls).
- `[[nodiscard]] bool open(uint16_t port, std::string* error = nullptr)`: Opens on `port` (0 = any free port); false (and `error`) when it can't.
- `void close()`: closes it (open() again to reuse)
- `bool isOpen() const`: open() succeeded and close() hasn't run
- `uint16_t port() const`: the port it is bound to (0 when closed)
- `bool send(const std::string& host, uint16_t port, const std::vector<uint8_t>& data)`: `host`: an IPv4 address or a name (looked up, which can block).
- `void receive(const std::function<void(const std::string& address, uint16_t port, const uint8_t* data, size_t size)>& fn)`: Every datagram waiting, then returns.
- `class DirectoryService`: Runs a directory: keeps public servers' heartbeats, answers queries.
- `[[nodiscard]] bool start(uint16_t port, std::string* error = nullptr, bool browsers = true)`: UDP `port`; browsers ask on TCP with the same number unless `browsers` is false (a TCP port that's taken only costs the browsers: see webError()).
- `void stop()`: closes the UDP socket and the browsers' port
- `bool running() const`: the UDP side is open
- `bool takesBrowsers() const`: browsers' TCP port is open
- `const std::string& webError() const`: why the browsers' port didn't open
- `void update(double now)`: Takes heartbeats and byes (rate limited per address), answers queries a page at a time, serves the browsers, and drops servers that went quiet.
- `const DirectoryRegistry& registry() const`: the servers it lists
- `DirectoryRegistry& registry()`: setLocalHost (row 83)
- `size_t refused() const`: heartbeats turned away, queries over the limit, junk
- `std::function<void(const std::string& line)> log`: 
- `class DirectoryPublisher`: A public server: heartbeats to each directory, a bye when it stops.
- `[[nodiscard]] bool start(const std::vector<std::string>& directories, std::string* error = nullptr)`: "host:port" each
- `void stop()`: says bye
- `void setEntry(const DirectoryEntry& e)`: what the heartbeats say about this server
- `void update(double now)`: sends a heartbeat to each directory when one is due
- `class DirectoryBrowser`: A game (or a tool) asking a directory for its server list.
- `bool query(const std::string& host, uint16_t port, const std::string& game, std::string* error = nullptr)`: Asks the directory for `game`'s servers ("" = all), starting over; false when it can't be reached.
- `void update()`: collects answers, asks for the next page
- `const std::vector<DirectoryEntry>& servers() const`: the servers found so far
- `bool done() const`: the last page came
