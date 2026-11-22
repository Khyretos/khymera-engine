#pragma once

// The live link's socket (task 227, docs/AGENT_TOOLS.md "Live link"): a TCP
// server on 127.0.0.1 only that reads one request per line and writes one
// reply per line. Non-blocking: poll() once a frame on the main thread, so a
// request runs between frames like a key press would. No threads, no
// library: the same calls WebSocketTransport.cpp uses (POSIX or Winsock).
//
// Local only on purpose: whoever can reach the port can run Lua in the game,
// so it never listens on another address, and only developer builds have it.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke::live {

inline constexpr uint16_t kDefaultPort = 7357;
inline constexpr int kPortsTried = 10; // 7357..7366: one per program open at once

struct Request {
    uint64_t client = 0; // who to answer (reply())
    std::string line;    // the request, without its newline
};

class LiveServer {
public:
    LiveServer();
    ~LiveServer();
    LiveServer(const LiveServer&) = delete;
    LiveServer& operator=(const LiveServer&) = delete;

    // Listens on the first free port of first..first+tries-1. False (and why) when none is free.
    bool listen(uint16_t first, int tries, std::string* error = nullptr);
    uint16_t port() const;
    // Accepts new clients and reads what they sent: the complete lines since the last call.
    std::vector<Request> poll();
    // Sends one line (a newline is added) to a client still connected; false when it left.
    bool reply(uint64_t client, const std::string& line);
    size_t clients() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace kke::live
