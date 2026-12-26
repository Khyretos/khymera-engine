# khy/net/PlayerDeltas.h

Player deltas (row 81, network scale-up): snapshots that send only what changed about each player, in fewer bits. The same scheme as the bodies lane (khy/net/BodyDeltas.h, G807): per client, against the newest snapshot that client confirmed (its PlayerAck), never against one it may have lost.

- `struct QuantPlayer`: A player as the deltas hold it: whole numbers, the same on both sides.
- `QuantPlayer quantizePlayer(uint8_t id, const NetPlayerState& state)`: A NetPlayerState as whole numbers (out-of-range values are clamped, yaw wraps round).
- `NetPlayerState unquantizePlayer(const QuantPlayer& q)`: Whole numbers back to a NetPlayerState.
- `class PlayerDeltaWriter`: The server's side for one client: writes each snapshot's players as deltas against the newest one that client acked.
- `std::vector<uint8_t> write(uint32_t tick, const std::vector<SnapshotMsg::Player>& players, const std::vector<uint8_t>& present)`: The bytes for this tick (ticks start at 1 and rise each call). `players` are sent with their state now; `present` are listed as still there and keep what the client held (one the baseline lacks is left out: the client had no state for it).
- `std::vector<uint8_t> writeQuantized(uint32_t tick, std::vector<QuantPlayer> players, const std::vector<uint8_t>& present)`: The same with the players already quantized (quantizePlayer), in any order: a server quantizes each player once a snapshot round and hands the same ones to every client's writer.
- `void ack(uint32_t tick)`: The client confirmed it holds `tick` (older or unknown ticks change nothing).
- `uint32_t baseline() const`: The tick deltas are taken against now (0: none, everyone goes whole).
- `bool holds(uint8_t id) const`: True when the baseline holds player `id` (it may then be listed as present).
- `int64_t bits(const SnapshotMsg::Player& player) const`: Bits `player` takes in the next packet (against the baseline), its id included: what a snapshot's player budget counts.
- `int64_t bits(const QuantPlayer& player) const`: The same for a player already quantized.
- `class PlayerDeltaReader`: The client's side: reads packets (in any order, some lost) and holds what it read.
- `bool read(const uint8_t* data, size_t size, std::vector<SnapshotMsg::Player>& players, std::vector<uint8_t>& present, uint32_t& tick)`: Reads one packet: `players` get the players it updated (as a snapshot's players), `present` the ones it only kept, `tick` its tick. False when it is damaged, read before, or names a baseline this reader no longer holds (then nothing changes).
- `uint32_t newestTick() const`: The newest tick read (0: none yet): what to ack.
- `void reset()`: Forgets everything (a new connection).
