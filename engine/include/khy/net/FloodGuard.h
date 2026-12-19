#pragma once
// Per-connection limits (row 81, network scale-up): a server holding hundreds of players must not let one connection's flood
// cost more than a counter. Each connection has two token buckets, one of packets and one of bytes, refilled at its rate and
// holding at most `burstSeconds` of it; a packet that finds either empty is dropped before it is read (no decode, no checks).
// A connection that keeps flooding for `kickAfterSeconds` is dropped (the storm test's bad peers end in a Disconnected event
// either way: by these limits or by NetConfig::maxBadPackets).
//
//   FloodGuard g;                         // one per connection
//   if (!g.admit(now, packet.size(), limits)) { ++dropped; if (g.persistent(limits)) kick(); return; }
//
// tests/test_net_scale.cpp: a 100x flood keeps about one second of the allowance and is kicked; a legal client never loses one.

#include <cstddef>

namespace khy::net {

// What one connection may send the server (NetConfig::flood).
struct FloodLimits {
    double packetsPerSecond = 600.0;       // a screen of 8 players sending states (30/s each), inputs, voice and events stays under it
    double bytesPerSecond = 128.0 * 1024.0; // voice (~13 KB/s) plus 8 players' states with extra and anim bytes
    double burstSeconds = 1.0;             // how much of the rates a connection may save up and spend at once
    double kickAfterSeconds = 5.0;         // flooding this long (drops with no calm second between) drops the connection; 0 = never
};

// One connection's buckets: admits packets within the limits, drops the rest at the cost of a few sums.
class FloodGuard {
public:
    // True: read this packet. False: drop it unread (counted in dropped()).
    bool admit(double now, size_t bytes, const FloodLimits& limits);
    // True once the connection has been flooding for limits.kickAfterSeconds: no second without a drop in between.
    bool persistent(const FloodLimits& limits) const;
    // Packets dropped so far on this connection.
    size_t dropped() const { return m_dropped; }

private:
    double m_packets = -1.0, m_bytes = -1.0; // tokens left (-1: not started, full at the first packet)
    double m_last = 0.0;                     // when the buckets were last filled
    double m_floodSince = -1.0;              // first drop of the current flood (-1: calm)
    double m_lastDrop = -1.0;
    size_t m_dropped = 0;
};

} // namespace khy::net
