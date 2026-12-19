#pragma once

// Server lists for browsers. A browser has no UDP, so a game exported to the
// web asks a directory over WebSocket instead: every directory also listens
// on TCP with the same port number (docs/SERVER_HOSTING.md "Servers helping
// each other"). The messages are the directory's own (khy/server/Directory.h):
// a query in, list pages out, one WebSocket message each.

#include "khy/net/Transport.h"
#include "khy/server/Directory.h"

#include <memory>
#include <string>
#include <vector>

namespace khy::server {

// A game (in a browser, or a desktop tool) asking a directory over WebSocket.
class DirectoryWebBrowser {
public:
    // `transport`: null = a WebSocketTransport (tests pass their own).
    explicit DirectoryWebBrowser(std::unique_ptr<net::ITransport> transport = nullptr);
    ~DirectoryWebBrowser();
    DirectoryWebBrowser(const DirectoryWebBrowser&) = delete;
    DirectoryWebBrowser& operator=(const DirectoryWebBrowser&) = delete;

    // `host`: a name or IP (ws://host:port/), or a ws:// / wss:// URL.
    bool query(const std::string& host, uint16_t port, const std::string& game, std::string* error = nullptr);
    void update(); // connects, asks, collects pages
    const std::vector<DirectoryEntry>& servers() const { return m_servers; } // the servers found so far
    bool done() const { return m_done; }                                     // the last page came, or it ended early
    const std::string& error() const { return m_error; } // why it ended early ("" = fine)

    static constexpr size_t kMaxReply = size_t{64} * 1024; // a bigger page ends the query

private:
    std::unique_ptr<net::ITransport> m_transport;
    net::PeerId m_peer = net::kNoPeer;
    std::string m_game, m_error;
    std::vector<DirectoryEntry> m_servers;
    bool m_done = true;
    void finish(const std::string& error); // done, with `error` ("" = fine); disconnects
};

// The directory's side: answers queries on TCP (DirectoryService owns one).
// Desktop builds only (a browser can't listen).
class DirectoryWebListener {
public:
    // `transport`: null = a WebSocket server transport (tests pass their own).
    explicit DirectoryWebListener(std::unique_ptr<net::ITransport> transport = nullptr);
    ~DirectoryWebListener();
    DirectoryWebListener(const DirectoryWebListener&) = delete;
    DirectoryWebListener& operator=(const DirectoryWebListener&) = delete;

    // Starts listening for browsers on a port.
    [[nodiscard]] bool start(uint16_t port, std::string* error = nullptr);
    // Stops listening.
    void stop();
    // True while it listens.
    bool running() const { return m_running; }
    // Answers what arrived from `registry`; refused (rate, junk) counts go to `refused`.
    void update(double now, const DirectoryRegistry& registry, RateLimiter& queries, size_t& refused);

    static constexpr size_t kMaxPeers = 256;

private:
    std::unique_ptr<net::ITransport> m_transport;
    bool m_running = false;
};

} // namespace khy::server
