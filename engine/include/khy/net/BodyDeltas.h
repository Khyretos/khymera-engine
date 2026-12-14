#pragma once
// Body deltas (G807, NET-1 of the Kontact report; Kees 2026-12-14: network, physics and gameplay as lanes that are not tightly
// coupled, every client playing on its own copy). The bodies lane sends, per client, only what changed since the last packet that
// client confirmed (its ack), not every body in full every time:
//
//   - each body as whole numbers: position in 1/1024 m (the snapshot's own ~1 mm step), rotation as smallest-three at 11 bits a
//     component (the snapshot's own); both sides hold exactly the same numbers, so a delta never drifts
//   - against the baseline (the newest state the client acked): a body that did not change is not sent at all; one that did sends
//     its position change and its rotation change, each in the fewest bits of four sizes; a body the baseline lacks goes whole
//   - no velocity: the client takes it from two states (the receiving side's interpolation needs positions only)
//   - ids by their gaps (sorted ids: a run of bodies costs a bit or two each)
//
//   BodyDeltaWriter w;                       // server, one per client
//   std::vector<uint8_t> packet = w.write(tick, bodies);
//   w.ack(tickTheClientConfirmed);           // from the client's next packet
//   BodyDeltaReader r;                       // client
//   if (r.read(packet.data(), packet.size())) { ack r.newestTick(); for (auto& b : r.bodies()) ... }
//
// Loss: the writer keeps what it sent per tick and deltas against the newest acked one; packets lost on either way only make the
// next delta a little bigger. tests/test_body_deltas.cpp: 48 moving bodies in <= 450 bytes a packet, within 1 mm, 10% loss.
#include "khy/net/Protocol.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace khy::net {

// A body as the bodies lane holds it: whole numbers, the same on both sides.
struct QuantBody {
    uint16_t id = 0;
    int32_t p[3] = {0, 0, 0};  // position in 1/1024 m
    uint8_t largest = 3;       // which rotation component was left out (smallest three)
    int16_t r[3] = {0, 0, 0};  // the other three, -1023..1023 (11 bits)
    bool sleeping = false;
    bool operator==(const QuantBody& o) const;
    bool operator!=(const QuantBody& o) const { return !(*this == o); }
};

// A NetBodyState as whole numbers (velocity is not carried).
QuantBody quantize(const NetBodyState& b);
// Whole numbers back to a NetBodyState (velocity 0).
NetBodyState unquantize(const QuantBody& q);

// The server's side for one client: writes each tick's packet as deltas against the newest state that client acked.
class BodyDeltaWriter {
public:
    // The packet for this tick (ticks start at 1 and rise by 1 or more each call). `bodies` are every body the client should hold now; one missing
    // from it that was in the baseline is not touched (Despawn removes bodies, not this lane).
    std::vector<uint8_t> write(uint32_t tick, const std::vector<NetBodyState>& bodies);
    // The client confirmed it holds `tick` (its newest read; older or unknown ticks change nothing).
    void ack(uint32_t tick);
    // The tick deltas are taken against now (0: none, everything goes whole).
    uint32_t baseline() const { return m_acked; }
    // Ticks kept to delta against (older acks are too late: the next packet goes whole).
    static constexpr size_t kKeep = 64;

private:
    // One tick's packet as the client will hold it once read.
    struct Sent {
        uint32_t tick;
        std::vector<QuantBody> bodies; // sorted by id: what the client holds once it reads that tick
    };
    std::deque<Sent> m_sent;
    uint32_t m_acked = 0;
};

// The client's side: reads packets (in any order, some lost) and holds the newest bodies.
class BodyDeltaReader {
public:
    // Reads one packet. False when it is damaged or names a baseline this reader no longer holds (then nothing changes).
    bool read(const uint8_t* data, size_t size);
    // The newest tick read (0: none yet): what to ack.
    uint32_t newestTick() const { return m_held.empty() ? 0 : m_held.back().tick; }
    // The bodies as of the newest tick, sorted by id.
    std::vector<NetBodyState> bodies() const;
    // The same as whole numbers.
    const std::vector<QuantBody>& quantBodies() const;

private:
    // One tick as read: every body held then.
    struct Held {
        uint32_t tick;
        std::vector<QuantBody> bodies;
    };
    std::deque<Held> m_held; // sorted by tick, at most BodyDeltaWriter::kKeep
};

} // namespace khy::net
