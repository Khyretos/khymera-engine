#pragma once
// Limb hits on the wire (G811, khy/LimbHits.h): a client's claim to the host, and the judged hit the host sends everyone.
// Points are in the struck piece's rest space, so every machine marks the same spot on the skin in any pose.
//
//   claim:  target 16 bits, piece 8, by 8, tick 32 + 1/16 (4 bits), rest point 3 x 15 bits (1 mm in +-16 m),
//           seen point 3 x 23 bits (1 mm in +-4096 m): about 24 bytes, once a hit
//   judged: target, piece, by and the rest point: about 10 bytes
#include "khy/LimbHits.h"
#include "khy/net/EventBatch.h"
#include "khy/net/Protocol.h"

#include <cmath>
#include <cstdint>

namespace khy::net {

constexpr float kWorldRange = 4096.0f; // a world point: +-4096 m
constexpr float kWorldStep = 1.0f / 1024.0f;
constexpr uint32_t kTickFractions = 16; // a claimed tick in 1/16 steps

// A hit the host judged: which character, which bone piece, the point in its rest space, who struck.
struct NetLimbHit {
    uint16_t target = 0;
    uint8_t piece = 0;
    glm::vec3 rest{0.0f};
    uint8_t by = 0;
};

// Reads or writes a client's claim: the same code for both directions.
template <typename Stream> void serialize(Stream& s, LimbHitClaim& c) {
    s.integer(c.target, 0, kMaxBodyId);
    s.integer(c.piece, 0, 255);
    s.integer(c.by, 0, kMaxPlayers);
    uint32_t whole = 0, part = 0;
    if constexpr (!Stream::kReading) {
        const float t = std::fmax(0.0f, c.tick);
        whole = static_cast<uint32_t>(t);
        part = static_cast<uint32_t>(std::lround((t - static_cast<float>(whole)) * static_cast<float>(kTickFractions)));
        if (part >= kTickFractions) { whole += 1; part = 0; }
    }
    s.bits(whole, 32);
    s.integer(part, 0, kTickFractions - 1);
    if constexpr (Stream::kReading) c.tick = static_cast<float>(whole) + static_cast<float>(part) / static_cast<float>(kTickFractions);
    s.vec3(c.rest, kLocalRange, kLocalStep);
    s.vec3(c.seen, kWorldRange, kWorldStep);
}

// Reads or writes a judged hit: the same code for both directions.
template <typename Stream> void serialize(Stream& s, NetLimbHit& h) {
    s.integer(h.target, 0, kMaxBodyId);
    s.integer(h.piece, 0, 255);
    s.vec3(h.rest, kLocalRange, kLocalStep);
    s.integer(h.by, 0, kMaxPlayers);
}

} // namespace khy::net
