# khy/net/BodyDeltas.h

Body deltas (G807, NET-1 of the Kontact report; Kees 2026-12-14: network, physics and gameplay as lanes that are not tightly coupled, every client playing on its own copy). The bodies lane sends, per client, only what changed since the last packet that client confirmed (its ack), not every body in full every time:

- `struct QuantBody`: A body as the bodies lane holds it: whole numbers, the same on both sides.
- `QuantBody quantize(const NetBodyState& b)`: A NetBodyState as whole numbers (velocity is not carried).
- `NetBodyState unquantize(const QuantBody& q)`: Whole numbers back to a NetBodyState (velocity 0).
- `class BodyDeltaWriter`: The server's side for one client: writes each tick's packet as deltas against the newest state that client acked.
- `std::vector<uint8_t> write(uint32_t tick, const std::vector<NetBodyState>& bodies)`: The packet for this tick (ticks start at 1 and rise by 1 or more each call). `bodies` are every body the client should hold now; one missing from it that was in the baseline is not touched (Despawn removes bodies, not this lane).
- `void ack(uint32_t tick)`: The client confirmed it holds `tick` (its newest read; older or unknown ticks change nothing).
- `uint32_t baseline() const`: The tick deltas are taken against now (0: none, everything goes whole).
- `class BodyDeltaReader`: The client's side: reads packets (in any order, some lost) and holds the newest bodies.
- `bool read(const uint8_t* data, size_t size)`: Reads one packet. False when it is damaged or names a baseline this reader no longer holds (then nothing changes).
- `uint32_t newestTick() const`: The newest tick read (0: none yet): what to ack.
- `std::vector<NetBodyState> bodies() const`: The bodies as of the newest tick, sorted by id.
- `const std::vector<QuantBody>& quantBodies() const`: The same as whole numbers.
