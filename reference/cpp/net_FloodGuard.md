# khy/net/FloodGuard.h

Per-connection limits (row 81, network scale-up): a server holding hundreds of players must not let one connection's flood cost more than a counter. Each connection has two token buckets, one of packets and one of bytes, refilled at its rate and holding at most `burstSeconds` of it; a packet that finds either empty is dropped before it is read (no decode, no checks). A connection that keeps flooding for `kickAfterSeconds` is dropped (the storm test's bad peers end in a Disconnected event either way: by these limits or by NetConfig::maxBadPackets).

- `struct FloodLimits`: What one connection may send the server (NetConfig::flood).
- `class FloodGuard`: One connection's buckets: admits packets within the limits, drops the rest at the cost of a few sums.
- `bool admit(double now, size_t bytes, const FloodLimits& limits)`: True: read this packet. False: drop it unread (counted in dropped()).
- `bool persistent(const FloodLimits& limits) const`: True once the connection has been flooding for limits.kickAfterSeconds: no second without a drop in between.
- `size_t dropped() const`: Packets dropped so far on this connection.
