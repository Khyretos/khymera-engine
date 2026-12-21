#pragma once

// Network storm test (row 80, docs/NETWORKING.md "Storm test"): the pure
// logic behind tools/khy_storm, which hosts game servers and throws
// thousands of headless bot players and bad traffic at them. Here: what a
// bot does at any moment, the tick meter that says whether a server keeps
// its budget, the garbage datagrams of the bad-traffic mode, and the
// report lines. No sockets: tests run all of it.

#include "khy/net/Protocol.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace khy::net {

// How the bots move. Every bot walks between points of its own inside a
// circle, at its own pace, jumps now and then and plays an animation state
// to match (idle, walk, run, jump, emote). All of it follows from the
// seed and the time, so a run can be repeated exactly.
struct StormBotSettings {
    float areaRadius = 120.0f;    // metres around the origin the bots spread over
    float walkSpeed = 1.6f;       // m/s
    float runSpeed = 5.5f;        // m/s; each bot picks a pace between the two per leg
    float jumpSpeed = 5.0f;       // m/s up at the start of a jump (the server allows 12)
    float gravity = 9.81f;
    double jumpEvery = 4.0;       // seconds between jumps, on average
    double pauseEvery = 9.0;      // seconds between stops to stand or emote, on average
    size_t extraBytes = 0;        // NetPlayerState::extra each state carries (stands in for animation layers), 0..kMaxPlayerExtraBytes
};

// Animation states a bot reports in NetPlayerState::state.
enum class StormAnim : uint8_t { Idle = 0, Walk = 1, Run = 2, Jump = 3, Emote = 4 };
constexpr uint8_t kStormJumped = 1u << 0; // NetPlayerState::flags: in the air

// Where bot `seed` is and what it is doing at `t` seconds since it joined.
// Positions, velocities and yaw agree with each other (velocity is the
// path's own slope), so the server's movement check never refuses one.
NetPlayerState stormBotState(uint32_t seed, double t, const StormBotSettings& settings = {});

// Tick times of a server against its budget (1000 / tick rate ms).
class TickMeter {
public:
    struct Summary {
        size_t ticks = 0;
        double averageMs = 0.0, p50Ms = 0.0, p99Ms = 0.0, maxMs = 0.0;
        size_t overBudget = 0;    // ticks longer than the budget
        double budgetMs = 0.0;
    };
    explicit TickMeter(double budgetMs = 1000.0 / 60.0) : m_budgetMs(budgetMs) {}
    // One tick took `ms`.
    void add(double ms) { m_ms.push_back(ms); }
    // The ticks since the last take(), summed up; starts a new window.
    Summary take();
    double budgetMs() const { return m_budgetMs; }

private:
    double m_budgetMs;
    std::vector<double> m_ms;
};

// One junk datagram for the bad-traffic mode, number `n` of a run with
// `seed`: random lengths between minBytes and maxBytes (capped at 1400),
// and the first byte walks through every value so every message parser
// on the far side gets its turn. Some are all zeros, some all 0xFF.
std::vector<uint8_t> stormGarbage(uint32_t seed, uint32_t n, size_t minBytes = 1, size_t maxBytes = 600);

// What the bots saw in one report window.
struct StormBotWindow {
    size_t bots = 0;              // asked for
    size_t connected = 0;         // in the game now
    size_t connecting = 0;
    size_t refused = 0;           // turned away (full, wrong game, password), since the start
    size_t dropped = 0;           // were in, then lost the server, since the start
    double seconds = 0.0;         // length of the window
    uint64_t bytesUp = 0, bytesDown = 0; // all connected bots together, in the window
    double rttMs = 0.0, lossPercent = 0.0; // averages over connected bots
    size_t badPackets = 0;        // unreadable packets from the server, since the start
    double playersSeen = 0.0;     // others each connected bot was shown, on average
};

// Report lines, one JSON object each (the --report file) and a short line
// for the console. No addresses: the reports get posted.
std::string stormBotJson(const std::string& label, double time, const StormBotWindow& w);
std::string stormBotText(const StormBotWindow& w);
// What one server saw in a report window: its ticks and players.
struct StormServerWindow {
    int server = 0;               // which of the hosted servers (0 = the first port)
    size_t players = 0;
    size_t badPackets = 0;        // unreadable packets from players, since the start
    size_t refusedMoves = 0;      // player states the world check refused (physics role), since the start
    size_t corrections = 0;       // players put back for moving too fast or too far, since the start
    size_t floodDropped = 0;      // packets dropped unread by the per-connection limits (NetConfig::flood), since the start
    TickMeter::Summary ticks;
};
// The window as one line of JSON, for the report file.
std::string stormServerJson(const std::string& label, double time, const StormServerWindow& w);
// The window as one line of text, for the log.
std::string stormServerText(const StormServerWindow& w);

} // namespace khy::net
