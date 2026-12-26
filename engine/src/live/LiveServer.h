#pragma once

// The live link's socket (task 227, docs/AGENT_TOOLS.md "Live link"): a TCP
// server on 127.0.0.1 only that reads one request per line and writes one
// reply per line. Non-blocking: poll() once a frame on the main thread, so a
// request runs between frames like a key press would. No library: the same
// calls WebSocketTransport.cpp uses (POSIX or Winsock).
//
// One small thread reads the sockets, so a program that is busy (starting up
// under load, a long frame) still answers `ping` with where it is (the stage,
// the frame, how long the main thread has not looked): every other request waits
// for poll(). Without it a test could wait minutes on a program that was only slow.
//
// Local only on purpose: whoever can reach the port can run Lua in the game,
// so it never listens on another address, and only developer builds have it.
// A client whose first character is not '{' is dropped unread: that is a web
// page talking through the browser, which always sends an HTTP line first.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace khy::live {

inline constexpr uint16_t kDefaultPort = 7357;
inline constexpr int kPortsTried = 10; // 7357..7366: one per program open at once

struct Request {
    uint64_t client = 0; // who to answer (reply())
    std::string line;    // the request, without its newline
};

// Where the program is, for the early ping: any thread may set these, the live link's thread reads them.
void setStage(const char* literal); // a string literal or a name() that lives as long as the program ("loading Editor")
const char* stage();
void noteFrame(uint64_t frame);      // the main loop, once a frame
uint64_t frameNow();

// May a request write its answer to `path`? Only a file with this ending (".png", ".json"): the link's port is open to every program
// and every user of this computer, and none of them may aim a picture at a script, a program or a settings file (code review R62).
bool mayWrite(const std::filesystem::path& path, std::string_view ending, std::string* why = nullptr);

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
    // The answer to `ping` while the main thread is not polling (never yet, or not for stalledAfter seconds): built on the live
    // link's own thread, so it may read only what any thread can. {"ok":true,...} as one JSON line.
    void setEarlyPing(std::function<std::string(double stalledSeconds)> make, double stalledAfter = 0.5);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace khy::live
