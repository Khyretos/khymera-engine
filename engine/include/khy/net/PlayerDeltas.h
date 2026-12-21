#pragma once
// Player deltas (row 81, network scale-up): snapshots that send only what changed about each player, in fewer bits. The same
// scheme as the bodies lane (khy/net/BodyDeltas.h, G807): per client, against the newest snapshot that client confirmed (its
// PlayerAck), never against one it may have lost.
//
//   - each player as whole numbers, the snapshot's own steps: position 1/1024 m, velocity 1/128 m/s, yaw 1/1024 turn, speed,
//     progress and aux in the snapshot's steps, state, flags, extra and anim bytes as they are; both sides hold the same numbers
//   - against the baseline: a player that did not change costs its id and 2 bits; one that did sends only the fields that
//     changed, a position or yaw change in a few bits when it is small; one the baseline lacks goes whole
//   - "present" players (still there, left out of this packet by the snapshot's budget) cost their id and 2 bits and keep
//     what the client held
//   - the packet lists every player the client should see: one it held before that is not listed is hidden from it now
//     (fog of war, another group, out of its interest area), as with a plain snapshot
//
//   PlayerDeltaWriter w;                            // server, one per client
//   snapshot.playerDeltas = w.write(tick, sentPlayers, presentIds);
//   w.ack(tickTheClientConfirmed);                  // PlayerAck
//   PlayerDeltaReader r;                            // client
//   if (r.read(bytes.data(), bytes.size(), players, present, tick)) { ack tick; use players and present as a snapshot's }
//
// tests/test_net_scale.cpp: a still player costs 2 bits plus its id, a running one under half its whole size, 10% loss.
#include "khy/net/Protocol.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace khy::net {

// A player as the deltas hold it: whole numbers, the same on both sides.
struct QuantPlayer {
    uint8_t id = 0;             // the player's id
    int32_t p[3] = {0, 0, 0};   // position in 1/1024 m
    int16_t v[3] = {0, 0, 0};   // velocity in 1/128 m/s, -8192..8192
    uint16_t yaw = 0;           // 0..1023 (1024 = a whole turn)
    uint8_t state = 0;          // 0..15
    uint8_t flags = 0;          // as they are
    uint8_t speed = 0;          // 0..255 over 0..20 m/s
    uint8_t progress = 0;       // 0..63 over 0..1
    uint8_t aux = 0;            // 0..255 over 0..32
    std::vector<uint8_t> extra; // at most kMaxPlayerExtraBytes
    std::vector<uint8_t> anim;  // at most kMaxPlayerAnimBytes
    // Every field the same.
    bool operator==(const QuantPlayer& o) const;
    // Some field differs.
    bool operator!=(const QuantPlayer& o) const { return !(*this == o); }
};

// A NetPlayerState as whole numbers (out-of-range values are clamped, yaw wraps round).
QuantPlayer quantizePlayer(uint8_t id, const NetPlayerState& state);
// Whole numbers back to a NetPlayerState.
NetPlayerState unquantizePlayer(const QuantPlayer& q);

// The server's side for one client: writes each snapshot's players as deltas against the newest one that client acked.
class PlayerDeltaWriter {
public:
    // The bytes for this tick (ticks start at 1 and rise each call). `players` are sent with their state now; `present` are
    // listed as still there and keep what the client held (one the baseline lacks is left out: the client had no state for it).
    std::vector<uint8_t> write(uint32_t tick, const std::vector<SnapshotMsg::Player>& players, const std::vector<uint8_t>& present);
    // The same with the players already quantized (quantizePlayer), in any order: a server quantizes each player once a
    // snapshot round and hands the same ones to every client's writer.
    std::vector<uint8_t> writeQuantized(uint32_t tick, std::vector<QuantPlayer> players, const std::vector<uint8_t>& present);
    // The client confirmed it holds `tick` (older or unknown ticks change nothing).
    void ack(uint32_t tick);
    // The tick deltas are taken against now (0: none, everyone goes whole).
    uint32_t baseline() const { return m_acked; }
    // True when the baseline holds player `id` (it may then be listed as present).
    bool holds(uint8_t id) const;
    // Bits `player` takes in the next packet (against the baseline), its id included: what a snapshot's player budget counts.
    int64_t bits(const SnapshotMsg::Player& player) const;
    // The same for a player already quantized.
    int64_t bits(const QuantPlayer& player) const;
    // Ticks kept to delta against (an older ack is too late: the next packet goes whole).
    static constexpr size_t kKeep = 64;

private:
    // One tick's players as the client holds them once it read that tick.
    struct Sent {
        uint32_t tick;                    // the snapshot round it was written for
        std::vector<QuantPlayer> players; // sorted by id
    };
    // The players of the acked tick, or null.
    const std::vector<QuantPlayer>* base() const { return m_baseAt < m_sent.size() ? &m_sent[m_baseAt].players : nullptr; }
    // Finds the acked tick's players again after m_sent or m_acked changed.
    void findBase();
    std::deque<Sent> m_sent; // the last kKeep ticks written, oldest first
    uint32_t m_acked = 0;    // the newest tick the client confirmed (0: none)
    // Where base() is in m_sent (past the end: none), kept so a snapshot's many bits() calls don't search m_sent. An index,
    // not a pointer, so a copied writer (a server's clients live in a vector) points into its own m_sent.
    size_t m_baseAt = SIZE_MAX;
};

// The client's side: reads packets (in any order, some lost) and holds what it read.
class PlayerDeltaReader {
public:
    // Reads one packet: `players` get the players it updated (as a snapshot's players), `present` the ones it only kept, `tick`
    // its tick. False when it is damaged, read before, or names a baseline this reader no longer holds (then nothing changes).
    bool read(const uint8_t* data, size_t size, std::vector<SnapshotMsg::Player>& players, std::vector<uint8_t>& present, uint32_t& tick);
    // The newest tick read (0: none yet): what to ack.
    uint32_t newestTick() const { return m_held.empty() ? 0 : m_held.back().tick; }
    // Forgets everything (a new connection).
    void reset() { m_held.clear(); }

private:
    // One tick as read: every player held then.
    struct Held {
        uint32_t tick;                    // the snapshot round
        std::vector<QuantPlayer> players; // sorted by id
    };
    std::deque<Held> m_held; // sorted by tick, at most PlayerDeltaWriter::kKeep
};

} // namespace khy::net
