# khy/server/DirectoryWeb.h

Server lists for browsers. A browser has no UDP, so a game exported to the web asks a directory over WebSocket instead: every directory also listens on TCP with the same port number (docs/SERVER_HOSTING.md "Servers helping each other"). The messages are the directory's own (khy/server/Directory.h): a query in, list pages out, one WebSocket message each.

- `class DirectoryWebBrowser`: A game (in a browser, or a desktop tool) asking a directory over WebSocket.
- `bool query(const std::string& host, uint16_t port, const std::string& game, std::string* error = nullptr)`: `host`: a name or IP (ws://host:port/), or a ws:// / wss:// URL.
- `void update()`: connects, asks, collects pages
- `const std::vector<DirectoryEntry>& servers() const`: the servers found so far
- `bool done() const`: the last page came, or it ended early
- `const std::string& error() const`: why it ended early ("" = fine)
- `class DirectoryWebListener`: The directory's side: answers queries on TCP (DirectoryService owns one). Desktop builds only (a browser can't listen).
- `[[nodiscard]] bool start(uint16_t port, std::string* error = nullptr)`: Starts listening for browsers on a port.
- `void stop()`: Stops listening.
- `bool running() const`: True while it listens.
- `void update(double now, const DirectoryRegistry& registry, RateLimiter& queries, size_t& refused)`: Answers what arrived from `registry`; refused (rate, junk) counts go to `refused`.
