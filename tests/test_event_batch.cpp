// Event batches (Kontact NET-3..6, khy/net/EventBatch.h): one net tick's hits, dents and breaks in one message, at 30 or 60 a
// second; dents in the body's own space give the same distance map in any order.
#include "khy/DistanceMap.h"
#include "khy/net/EventBatch.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using khy::net::EventBatcher;
using khy::net::EventBatchMsg;
using khy::net::NetDent;
using khy::net::NetHit;

struct Rng {
    uint32_t s;
    float next() {
        s = s * 1664525u + 1013904223u;
        return float(s >> 8) / float(1u << 24);
    }
};

NetHit someHit(Rng& r) {
    NetHit h;
    h.body = uint16_t(1 + int(r.next() * 200.0f));
    h.at = glm::vec3(r.next() - 0.5f, r.next() - 0.5f, r.next() - 0.5f) * 3.0f;
    h.impulse = 0.05f + 400.0f * r.next() * r.next();
    h.material = uint8_t(r.next() * 8.0f);
    h.by = uint8_t(r.next() * 4.0f);
    return h;
}

// A 1 m cube, faces outward.
void cube(std::vector<glm::vec3>& p, std::vector<uint32_t>& i) {
    for (int k = 0; k < 8; ++k) p.push_back({(k & 1) ? 0.5f : -0.5f, (k & 2) ? 0.5f : -0.5f, (k & 4) ? 0.5f : -0.5f});
    i = {0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6};
}

} // namespace

TEST(EventBatch, ATicksHitsDentsAndABreakComeBackInOneMessage) {
    Rng r{4u};
    EventBatcher b(60);
    std::vector<NetHit> hits;
    for (int k = 0; k < 40; ++k) {
        hits.push_back(someHit(r));
        b.hit(hits.back());
    }
    std::vector<NetDent> dents;
    for (int k = 0; k < 10; ++k) {
        NetDent d;
        d.body = uint16_t(7 + k);
        d.centre = glm::vec3(0.4f, 0.1f * float(k), -0.3f);
        d.radius = 0.05f + 0.01f * float(k);
        dents.push_back(d);
        b.dent(d);
    }
    khy::net::BreakMsg br;
    br.id = 42;
    br.seed = 1234567u;
    br.borders = {{1, 2}, {2, 5}, {9, 11}};
    b.brk(br);
    ASSERT_TRUE(b.due(0.0));
    const std::vector<uint8_t> packet = b.take(17, 0.0);
    EXPECT_EQ(b.pending(), 0u);
    EXPECT_FALSE(b.due(0.01)) << "the next tick is 1/60 s on";
    EXPECT_TRUE(b.due(1.0 / 60.0));
    std::printf("[ batch ] 40 hits + 10 dents + 1 break: %zu bytes in one message (one GameEvent each: 51 messages)\n", packet.size());
    EXPECT_LE(packet.size(), 40u * 11u + 10u * 10u + 40u) << "~11 bytes a hit, ~9 a dent, ~20 the break, ~7 the head";
    EventBatchMsg m;
    ASSERT_TRUE(EventBatcher::read(packet.data(), packet.size(), m));
    EXPECT_EQ(m.tick, 17u);
    ASSERT_EQ(m.hits.size(), hits.size());
    for (size_t k = 0; k < hits.size(); ++k) {
        EXPECT_EQ(m.hits[k].body, hits[k].body);
        EXPECT_LE(glm::length(m.hits[k].at - hits[k].at), 0.001f);
        EXPECT_NEAR(m.hits[k].impulse / hits[k].impulse, 1.0f, 0.03f);
        EXPECT_EQ(m.hits[k].material, hits[k].material);
        EXPECT_EQ(m.hits[k].by, hits[k].by);
    }
    ASSERT_EQ(m.dents.size(), dents.size());
    for (size_t k = 0; k < dents.size(); ++k) {
        EXPECT_EQ(m.dents[k].body, dents[k].body);
        EXPECT_LE(glm::length(m.dents[k].centre - dents[k].centre), 0.001f);
        EXPECT_NEAR(m.dents[k].radius, dents[k].radius, 0.001f);
    }
    ASSERT_EQ(m.breaks.size(), 1u);
    EXPECT_EQ(m.breaks[0].id, 42);
    EXPECT_EQ(m.breaks[0].seed, 1234567u);
    EXPECT_EQ(m.breaks[0].borders, br.borders);
    std::vector<uint8_t> cut(packet.begin(), packet.begin() + std::ptrdiff_t(packet.size() / 2));
    EXPECT_FALSE(EventBatcher::read(cut.data(), cut.size(), m)) << "cut short";
}

TEST(EventBatch, OneBatchPerNetTickAtThirtyOrSixtyAndEveryEventInOrder) {
    for (uint16_t hz : {uint16_t(30), uint16_t(60)}) {
        Rng r{11u};
        EventBatcher b(hz);
        std::vector<NetHit> sent, got;
        size_t batches = 0, bytes = 0;
        uint32_t tick = 0;
        for (int frame = 0; frame < 144 * 2; ++frame) { // 2 s at 144 fps: frames faster than the net
            const double now = double(frame) / 144.0;
            const int n = int(r.next() * 6.0f); // 0..5 hits a frame (a heap landing)
            for (int k = 0; k < n; ++k) {
                sent.push_back(someHit(r));
                b.hit(sent.back());
            }
            if (!b.due(now)) continue;
            const std::vector<uint8_t> p = b.take(++tick, now);
            if (p.empty()) continue;
            ++batches;
            bytes += p.size();
            EventBatchMsg m;
            ASSERT_TRUE(EventBatcher::read(p.data(), p.size(), m));
            got.insert(got.end(), m.hits.begin(), m.hits.end());
        }
        const std::vector<uint8_t> p = b.take(++tick, 2.0);
        EventBatchMsg m;
        if (!p.empty()) {
            ASSERT_TRUE(EventBatcher::read(p.data(), p.size(), m));
            got.insert(got.end(), m.hits.begin(), m.hits.end());
            ++batches;
        }
        std::printf("[ batch ] %d Hz: %zu hits in %zu batches over 2 s (%.0f bytes/s; one message per hit would be %zu sends)\n", int(hz), sent.size(),
                    batches, double(bytes) / 2.0, sent.size());
        EXPECT_LE(batches, size_t(hz) * 2u + 2u) << "at most one batch a net tick";
        EXPECT_GE(batches, size_t(hz) * 2u * 9u / 10u) << "nearly every tick had a hit";
        ASSERT_EQ(got.size(), sent.size()) << "every hit, none twice";
        for (size_t k = 0; k < sent.size(); ++k) EXPECT_EQ(got[k].body, sent[k].body) << "in the order they came, " << k;
    }
}

TEST(EventBatch, DentsGiveTheSameMapInAnyOrder) {
    // A client gets the host's dents in its own order (two batches crossing, a late joiner's replay): the map must not care.
    std::vector<glm::vec3> p;
    std::vector<uint32_t> i;
    cube(p, i);
    const std::vector<NetDent> dents = {
        {1, {0.5f, 0.1f, 0.0f}, 0.15f}, {1, {0.5f, 0.15f, 0.05f}, 0.12f}, {1, {0.45f, 0.0f, 0.1f}, 0.2f},
        {1, {0.0f, 0.5f, 0.0f}, 0.1f},  {1, {0.1f, 0.5f, 0.1f}, 0.25f},   {1, {-0.5f, -0.5f, -0.5f}, 0.3f},
    };
    auto pressed = [&](const std::vector<size_t>& order) {
        khy::DistanceMap m = khy::DistanceMap::bake(p, i, 32);
        for (size_t k : order) m.dent(dents[k].centre, dents[k].radius);
        return m;
    };
    const khy::DistanceMap a = pressed({0, 1, 2, 3, 4, 5}), b = pressed({5, 3, 1, 4, 0, 2}), c = pressed({2, 4, 0, 5, 1, 3});
    int differ = 0, checked = 0;
    const float step = a.cellSize() * 0.37f; // between the cells too
    for (int xStep = 0; a.boxMin().x + float(xStep) * step <= a.boxMax().x; ++xStep) {
        const float x = a.boxMin().x + float(xStep) * step;
        for (int yStep = 0; a.boxMin().y + float(yStep) * step <= a.boxMax().y; ++yStep) {
            const float y = a.boxMin().y + float(yStep) * step;
            for (int zStep = 0; a.boxMin().z + float(zStep) * step <= a.boxMax().z; ++zStep) {
                const float z = a.boxMin().z + float(zStep) * step;
                float da = 0.0f, db = 0.0f, dc = 0.0f;
                if (!a.sample({x, y, z}, da) || !b.sample({x, y, z}, db) || !c.sample({x, y, z}, dc)) continue;
                ++checked;
                if (da != db || da != dc) ++differ;
            }
        }
    }
    EXPECT_GT(checked, 1000);
    EXPECT_EQ(differ, 0) << "bit for bit the same map";
    EXPECT_EQ(a.deepest(), b.deepest());
}
