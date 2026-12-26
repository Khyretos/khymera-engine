#pragma once

// The directory role on the network (khy/server/Directory.h has the rules
// and the datagrams). Built with KHY_ENABLE_NET.

#include "khy/server/Directory.h"
#include "khy/server/DirectoryWeb.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy::server {

// One non-blocking UDP socket (ENet's portable socket calls).
class UdpSocket {
public:
    UdpSocket() = default;
    ~UdpSocket();
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Opens on `port` (0 = any free port); false (and `error`) when it can't.
    [[nodiscard]] bool open(uint16_t port, std::string* error = nullptr);
    void close();                                     // closes it (open() again to reuse)
    bool isOpen() const { return m_socket != kNone; } // open() succeeded and close() hasn't run
    uint16_t port() const { return m_port; }          // the port it is bound to (0 when closed)
    // `host`: an IPv4 address or a name (looked up, which can block).
    bool send(const std::string& host, uint16_t port, const std::vector<uint8_t>& data);
    // Every datagram waiting, then returns.
    void receive(const std::function<void(const std::string& address, uint16_t port, const uint8_t* data, size_t size)>& fn);
    size_t maxDatagram = kMaxDatagram; // larger ones are dropped (the relay passes on whole ENet packets: 1500)

private:
    std::vector<uint8_t> m_buffer;
    static constexpr uint64_t kNone = ~0ull;
    uint64_t m_socket = kNone; // ENetSocket, widened (an int or a SOCKET)
    uint16_t m_port = 0;
    bool m_retained = false;
};

// Runs a directory: keeps public servers' heartbeats, answers queries.
class DirectoryService {
public:
    // UDP `port`; browsers ask on TCP with the same number unless `browsers`
    // is false (a TCP port that's taken only costs the browsers: see webError()).
    [[nodiscard]] bool start(uint16_t port, std::string* error = nullptr, bool browsers = true);
    void stop();                                                      // closes the UDP socket and the browsers' port
    bool running() const { return m_socket.isOpen(); }                // the UDP side is open
    bool takesBrowsers() const { return m_web && m_web->running(); } // browsers' TCP port is open
    const std::string& webError() const { return m_webError; }       // why the browsers' port didn't open
    // Takes heartbeats and byes (rate limited per address), answers queries
    // a page at a time, serves the browsers, and drops servers that went quiet.
    void update(double now);
    const DirectoryRegistry& registry() const { return m_registry; } // the servers it lists
    DirectoryRegistry& registry() { return m_registry; } // setLocalHost (row 83)
    size_t refused() const { return m_refused; } // heartbeats turned away, queries over the limit, junk
    std::function<void(const std::string& line)> log;

private:
    UdpSocket m_socket;
    std::unique_ptr<DirectoryWebListener> m_web;
    std::string m_webError;
    DirectoryRegistry m_registry;
    RateLimiter m_queries;
    RateLimiter m_heartbeats{ 20, 2 };
    double m_lastExpire = 0;
    size_t m_refused = 0;
};

// A public server: heartbeats to each directory, a bye when it stops.
class DirectoryPublisher {
public:
    ~DirectoryPublisher() { stop(); }
    [[nodiscard]] bool start(const std::vector<std::string>& directories, std::string* error = nullptr); // "host:port" each
    void stop(); // says bye
    void setEntry(const DirectoryEntry& e) { m_entry = e; } // what the heartbeats say about this server
    void update(double now);                                 // sends a heartbeat to each directory when one is due

private:
    UdpSocket m_socket;
    std::vector<std::pair<std::string, uint16_t>> m_directories;
    DirectoryEntry m_entry;
    double m_next = 0;
};

// A game (or a tool) asking a directory for its server list.
class DirectoryBrowser {
public:
    // Asks the directory for `game`'s servers ("" = all), starting over; false when it can't be reached.
    bool query(const std::string& host, uint16_t port, const std::string& game, std::string* error = nullptr);
    void update(); // collects answers, asks for the next page
    const std::vector<DirectoryEntry>& servers() const { return m_servers; } // the servers found so far
    bool done() const { return m_done; }                                     // the last page came

private:
    UdpSocket m_socket;
    std::string m_host, m_game;
    uint16_t m_port = 0;
    std::vector<DirectoryEntry> m_servers;
    uint32_t m_asked = 0; // where the page asked for last starts
    bool m_done = false;
};

} // namespace khy::server
