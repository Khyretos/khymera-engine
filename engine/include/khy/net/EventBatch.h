#pragma once
// Event batches (Kontact report NET-3..6, G807 step 3b; docs/NETWORKING.md "Lanes"): the hits, dents and breaks of one net tick in
// one message, at a rate of its own (30 or 60 a second, EventBatcher), instead of one reliable message per event as it happens.
// A heap of crates landing makes dozens of hits in a frame: batched they cost one send and one header.
//
//   - a hit: which body, where on it (in the body's own space, 1 mm), how hard (impulse, log steps of ~2%), its material and who
//     made it: 11 bytes
//   - a dent: which body, the ball's centre in the body's own space (1 mm) and its radius (1 mm): ~9 bytes. In the body's own space
//     so every machine presses it into its own copy at the same place whatever that copy's pose; a dent only ever makes the
//     distance map shallower (DistanceMap::dent keeps the larger cut), so dents give the same map in any order
//     (tests/test_event_batch.cpp)
//   - a break: a BreakMsg (body, seed, borders), as the Break message has it
//
//   EventBatcher batch(60);                  // net ticks a second
//   batch.hit({body, at, impulse, material, player});
//   if (batch.due(now)) send(batch.take(tick, now)); // reliable; nothing when the tick had no events
#include "khy/net/Protocol.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy::net {

constexpr float kLocalRange = 16.0f;          // a point in a body's own space: +-16 m
constexpr float kLocalStep = 1.0f / 1024.0f;  // ~1 mm
constexpr size_t kMaxBatchHits = 255, kMaxBatchDents = 255, kMaxBatchBreaks = 15;

// A hit on a body (what makes a sound, a spark, a medal count).
struct NetHit {
    uint16_t body = 0;
    glm::vec3 at{0.0f};     // in the body's own space
    float impulse = 0.0f;   // N s, 0.01 .. 10000
    uint8_t material = 0;   // game-defined
    uint8_t by = 0;         // the player who made it (0: the world)
};
// A dent pressed into a body with an exact shape (RigidWorld::dent).
struct NetDent {
    uint16_t body = 0;
    glm::vec3 centre{0.0f}; // the ball's centre, in the body's own space
    float radius = 0.0f;    // m, up to 1
};
// One net tick's events.
struct EventBatchMsg {
    uint32_t tick = 0;
    std::vector<NetHit> hits;
    std::vector<NetDent> dents;
    std::vector<BreakMsg> breaks;
};

// Reads or writes a NetHit: the same code for both directions.
template <typename Stream> void serialize(Stream& s, NetHit& h) {
    s.integer(h.body, 0, kMaxBodyId);
    s.vec3(h.at, kLocalRange, kLocalStep);
    // log10 of the impulse in 255 steps from 0.01 to 10000 (each step ~5.6%; half a step ~2.8% off at most)
    float lg = std::log10(std::fmax(0.01f, std::fmin(10000.0f, h.impulse)));
    s.real(lg, -2.0f, 4.0f, 6.0f / 255.0f);
    if constexpr (Stream::kReading) h.impulse = std::pow(10.0f, lg);
    s.integer(h.material, 0, 255);
    s.integer(h.by, 0, kMaxPlayers);
}
// Reads or writes a NetDent: the same code for both directions.
template <typename Stream> void serialize(Stream& s, NetDent& d) {
    s.integer(d.body, 0, kMaxBodyId);
    s.vec3(d.centre, kLocalRange, kLocalStep);
    s.real(d.radius, 0.0f, 1.0f, 1.0f / 1023.0f);
}
// Reads or writes an EventBatchMsg: the same code for both directions. Counts the packet can't hold are refused first.
template <typename Stream> void serialize(Stream& s, EventBatchMsg& m) {
    s.bits(m.tick, 32);
    uint32_t hits = static_cast<uint32_t>(m.hits.size()), dents = static_cast<uint32_t>(m.dents.size()), breaks = static_cast<uint32_t>(m.breaks.size());
    s.integer(hits, 0, kMaxBatchHits);
    s.integer(dents, 0, kMaxBatchDents);
    s.integer(breaks, 0, kMaxBatchBreaks);
    if constexpr (Stream::kReading) {
        if (static_cast<size_t>(hits) * 80 + static_cast<size_t>(dents) * 70 + static_cast<size_t>(breaks) * 59 > s.bitsLeft()) s.fail();
        m.hits.resize(s.ok() ? hits : 0);
        m.dents.resize(s.ok() ? dents : 0);
        m.breaks.resize(s.ok() ? breaks : 0);
    }
    for (NetHit& h : m.hits) serialize(s, h);
    for (NetDent& d : m.dents) serialize(s, d);
    for (BreakMsg& b : m.breaks) serialize(s, b);
}

// Gathers events as they happen and hands them out once a net tick (hz a second, 1..120): one batch per tick that had any.
class EventBatcher {
public:
    // A batcher sending `hz` batches a second at most.
    explicit EventBatcher(uint16_t hz = 30) { setRate(hz); }
    // Net ticks a second (1..120).
    void setRate(uint16_t hz);
    // Net ticks a second now.
    uint16_t rate() const { return m_hz; }
    // Adds one event to the coming batch (past its limit a batch's events wait for the next tick).
    void hit(const NetHit& h) { m_hits.push_back(h); }
    // Adds a dent to the coming batch.
    void dent(const NetDent& d) { m_dents.push_back(d); }
    // Adds a break to the coming batch.
    void brk(const BreakMsg& b) { m_breaks.push_back(b); }
    // Events waiting.
    size_t pending() const { return m_hits.size() + m_dents.size() + m_breaks.size(); }
    // True when a net tick has passed since the last take() (seconds, any clock that only goes up).
    bool due(double now) const { return now >= m_next; }
    // The coming batch as one encoded message (no MessageType byte), emptied out of the waiting events; empty when nothing waits.
    // The next tick is due 1/hz after `now` (or after the last tick, when that keeps the rate without drifting).
    std::vector<uint8_t> take(uint32_t tick, double now);
    // The same as a message: false (and `out` empty) when nothing waits. take() is this, encoded.
    bool takeMsg(uint32_t tick, double now, EventBatchMsg& out);
    // Reads an encoded batch back. False when it is damaged.
    static bool read(const uint8_t* data, size_t size, EventBatchMsg& out);

private:
    uint16_t m_hz = 30;
    double m_next = 0.0;
    std::vector<NetHit> m_hits;
    std::vector<NetDent> m_dents;
    std::vector<BreakMsg> m_breaks;
};

} // namespace khy::net
