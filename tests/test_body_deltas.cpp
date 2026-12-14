// Body deltas (G807, NET-1 of the Kontact report, khy/net/BodyDeltas.h): the bodies lane sends what changed since the client's last
// ack. 48 bodies tumbling about in <= 450 bytes a packet at 30 Hz, the client's copy within 1 mm of the server's, through 10% loss
// on both ways; sleeping bodies cost nothing; a damaged packet or one against a lost baseline is refused, nothing changed.
#include "khy/net/BodyDeltas.h"

#include <gtest/gtest.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using khy::net::BodyDeltaReader;
using khy::net::BodyDeltaWriter;
using khy::net::NetBodyState;

struct Rng {
    uint32_t s;
    float next() {
        s = s * 1664525u + 1013904223u;
        return float(s >> 8) / float(1u << 24);
    }
};

// `n` bodies with ids 10, 12, 14 ... (gaps, as a game's ids have), spread over 20 m, each with its own drift and spin.
struct Scene {
    std::vector<NetBodyState> bodies;
    std::vector<glm::vec3> velocity, spin;
    explicit Scene(int n, uint32_t seed) {
        Rng r{seed};
        for (int i = 0; i < n; ++i) {
            NetBodyState b;
            b.id = uint16_t(10 + 2 * i);
            b.position = glm::vec3(20.0f * r.next() - 10.0f, 1.0f + 3.0f * r.next(), 20.0f * r.next() - 10.0f);
            b.rotation = glm::normalize(glm::quat(r.next() + 0.1f, r.next() - 0.5f, r.next() - 0.5f, r.next() - 0.5f));
            bodies.push_back(b);
            velocity.push_back(glm::vec3(6.0f * r.next() - 3.0f, 2.0f * r.next() - 1.0f, 6.0f * r.next() - 3.0f)); // up to 3 m/s
            spin.push_back(glm::vec3(r.next() - 0.5f, r.next() - 0.5f, r.next() - 0.5f) * 4.0f);                    // up to ~3.5 rad/s
        }
    }
    void step(float dt) {
        for (size_t i = 0; i < bodies.size(); ++i) {
            if (bodies[i].sleeping) continue;
            bodies[i].position += velocity[i] * dt;
            const glm::quat turn = glm::angleAxis(glm::length(spin[i]) * dt, glm::normalize(spin[i] + glm::vec3(1e-6f)));
            bodies[i].rotation = glm::normalize(turn * bodies[i].rotation);
        }
    }
};

// The reader's bodies against the server's at that tick: the farthest apart (m) and the largest turn between them (radians).
void compare(const std::vector<NetBodyState>& truth, const std::vector<NetBodyState>& got, float& far, float& turn) {
    far = 0.0f;
    turn = 0.0f;
    ASSERT_EQ(truth.size(), got.size());
    for (size_t i = 0; i < truth.size(); ++i) {
        ASSERT_EQ(truth[i].id, got[i].id);
        far = std::max(far, glm::length(truth[i].position - got[i].position));
        const float d = std::min(1.0f, std::fabs(glm::dot(truth[i].rotation, got[i].rotation)));
        turn = std::max(turn, 2.0f * std::acos(d));
    }
}

} // namespace

TEST(BodyDeltas, AWholePacketComesBackWithinAMillimetre) {
    Scene s(48, 1u);
    BodyDeltaWriter w;
    BodyDeltaReader r;
    const std::vector<uint8_t> p = w.write(1, s.bodies);
    ASSERT_TRUE(r.read(p.data(), p.size()));
    EXPECT_EQ(r.newestTick(), 1u);
    float far = 0.0f, turn = 0.0f;
    compare(s.bodies, r.bodies(), far, turn);
    EXPECT_LE(far, 0.001f);
    EXPECT_LE(turn, 0.003f);
    std::printf("[ deltas ] 48 bodies whole: %zu bytes (the snapshot's ~20 a body: %d)\n", p.size(), 48 * 20);
}

TEST(BodyDeltas, FortyEightMovingBodiesFitIn450BytesThroughTenPercentLoss) {
    Scene s(48, 7u);
    BodyDeltaWriter w;
    BodyDeltaReader r;
    Rng loss{99u};
    const float dt = 1.0f / 30.0f;
    size_t packets = 0, delivered = 0, bytes = 0, most = 0, steadyBytes = 0, steadyPackets = 0;
    float worstFar = 0.0f, worstTurn = 0.0f;
    std::vector<std::vector<NetBodyState>> truth(1); // the server's bodies per tick (index = tick)
    for (uint32_t tick = 1; tick <= 300; ++tick) {
        s.step(dt);
        truth.push_back(s.bodies);
        const std::vector<uint8_t> p = w.write(tick, s.bodies);
        ++packets;
        bytes += p.size();
        if (tick > 10) { // after the first whole packet and its ack
            most = std::max(most, p.size());
            steadyBytes += p.size();
            ++steadyPackets;
        }
        if (loss.next() < 0.1f) continue; // lost on the way to the client
        ASSERT_TRUE(r.read(p.data(), p.size())) << "tick " << tick;
        ++delivered;
        float far = 0.0f, turn = 0.0f;
        compare(truth[r.newestTick()], r.bodies(), far, turn);
        worstFar = std::max(worstFar, far);
        worstTurn = std::max(worstTurn, turn);
        if (loss.next() < 0.1f) continue; // the ack lost on the way back
        w.ack(r.newestTick());
    }
    std::printf("[ deltas ] 48 moving bodies, 300 ticks at 30 Hz, 10%% loss both ways: %zu of %zu delivered, %.0f bytes a packet (%.0f once "
                "acked, most %zu), %.0f bytes/s, worst %.2f mm, %.4f rad\n",
                delivered, packets, double(bytes) / double(packets), double(steadyBytes) / double(steadyPackets), most,
                double(bytes) / double(packets) * 30.0, double(worstFar) * 1000.0, double(worstTurn));
    EXPECT_LE(worstFar, 0.001f) << "within a millimetre";
    EXPECT_LE(worstTurn, 0.003f);
    EXPECT_LE(double(steadyBytes) / double(steadyPackets), 450.0) << "48 bodies in <= 450 bytes once acked";
    EXPECT_GE(delivered, 250u);
}

TEST(BodyDeltas, SleepingBodiesCostNothingOnceTheClientHasThem) {
    Scene s(48, 3u);
    for (auto& b : s.bodies) b.sleeping = true;
    BodyDeltaWriter w;
    BodyDeltaReader r;
    std::vector<uint8_t> p = w.write(1, s.bodies);
    ASSERT_TRUE(r.read(p.data(), p.size()));
    w.ack(r.newestTick());
    p = w.write(2, s.bodies);
    EXPECT_EQ(p.size(), 7u) << "the head only: tick, baseline, no bodies";
    ASSERT_TRUE(r.read(p.data(), p.size()));
    EXPECT_EQ(r.bodies().size(), 48u) << "the client still holds them all";
    s.bodies[5].sleeping = false; // one wakes and moves
    s.bodies[5].position.x += 0.05f;
    p = w.write(3, s.bodies);
    EXPECT_LE(p.size(), 12u) << "one body's change";
    ASSERT_TRUE(r.read(p.data(), p.size()));
    EXPECT_NEAR(r.bodies()[5].position.x, s.bodies[5].position.x, 0.001f);
    EXPECT_FALSE(r.bodies()[5].sleeping);
}

TEST(BodyDeltas, ADamagedPacketOrALostBaselineChangesNothing) {
    Scene s(8, 5u);
    BodyDeltaWriter w;
    BodyDeltaReader r;
    std::vector<uint8_t> p = w.write(1, s.bodies);
    ASSERT_TRUE(r.read(p.data(), p.size()));
    w.ack(1);
    s.step(0.1f);
    p = w.write(2, s.bodies);
    std::vector<uint8_t> cut(p.begin(), p.begin() + std::ptrdiff_t(p.size() / 2));
    EXPECT_FALSE(r.read(cut.data(), cut.size())) << "cut short";
    EXPECT_EQ(r.newestTick(), 1u);
    BodyDeltaReader fresh; // never read tick 1: the delta against it can't be read
    EXPECT_FALSE(fresh.read(p.data(), p.size()));
    EXPECT_TRUE(fresh.bodies().empty());
    ASSERT_TRUE(r.read(p.data(), p.size()));
    EXPECT_EQ(r.newestTick(), 2u);
}
