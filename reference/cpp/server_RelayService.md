# khy/server/RelayService.h

The relay role of khy_server (docs/SERVER_HOSTING.md "Join codes", issue #44; the protocol is in khy/net/Relay.h). Anyone can run one:

- `class RelayCore`: The relay's logic: it forwards packets between players that can't reach each other.
- `struct Limits`: The limits: how many players, servers and sessions.
- `void receive(size_t socket, const std::string& host, uint16_t port, const uint8_t* data, size_t size, double now)`: A datagram arrived on socket `socket` (0 = the relay's port, 1..slots = a player's slot) from host:port.
- `void update(double now)`: forgets silent servers and sessions
- `std::function<void(size_t socket, const std::string& host, uint16_t port, const std::vector<uint8_t>& data)> send`: Send `data` from socket `socket` to host:port.
- `std::function<uint16_t(size_t slot)> slotPort`: Port of slot i (1-based), told to servers so they can open their router to it.
- `std::function<void(const std::string& line)> log`: 
- `void setAlias(const std::string& host, uint16_t port, const std::string& who)`: A browser's bridge (RelayService): datagrams from host:port are really that player at `who` (their address, for limits and the server's logs).
- `void clearAlias(const std::string& host, uint16_t port)`: Forgets a browser's bridge alias.
- `size_t servers() const`: How many servers use it.
- `size_t sessions() const`: How many sessions are running.
- `size_t refused() const`: lookups over the limit, junk, strangers
- `uint64_t bytesRelayed() const`: Game bytes passed on so far, both ways.
- `const Limits& limits() const`: The limits it runs with.
- `Matchmaker& matchmaker()`: Players who queue for a match (khy/net/Matchmaking.h), on the relay's port.
- `const Matchmaker& matchmaker() const`: The same, read only.
- `class RelayService`: The relay as a service: it listens on a port and runs the relay logic.
- `[[nodiscard]] bool start(uint16_t port, size_t slots, std::string* error = nullptr, bool browsers = true)`: UDP `port` and `slots` ports right above it. `browsers`: also take browser players with a join code over WebSocket on TCP `port` (ws://relay:27970/join/<code>/<game>); the relay joins for them and passes the game's (still encrypted) messages on. A taken TCP port only costs the browsers: see browserError().
- `void stop()`: Closes the bridge and the sockets.
- `bool running() const`: Whether the sockets are open.
- `void update(double now)`: Call every frame: hands every datagram to the relay logic, runs the browser bridge, then forgets silent servers and sessions.
- `const RelayCore* core() const`: The relay logic; null when not running.
- `bool takesBrowsers() const`: Whether browser players are taken (the WebSocket bridge started).
- `const std::string& browserError() const`: Why the browser bridge didn't start ("" when it did or wasn't asked for).
- `size_t browsersBridged() const`: browser players passed on right now
- `std::function<void(const std::string& line)> log`: 
