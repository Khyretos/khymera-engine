// GeometryArena: the GPU-culled meshes' shared buffers. Its copies are replayed here on byte vectors, as the GPU
// would run them, and every part must read back exactly its own bytes wherever the arena says it is, through
// growths (one or several before a record), new levels of detail and parts placed between records.
#include "khy/GeometryArena.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <random>
#include <vector>

namespace {

using Bytes = std::vector<uint8_t>;
using BufferPtr = std::shared_ptr<Bytes>;
using Arena = khy::GeometryArena<BufferPtr, const Bytes*>;
constexpr uint32_t kStride = 12;

Arena makeArena(uint64_t minBytes) {
    return Arena([](uint64_t bytes, bool) { return std::make_shared<Bytes>(bytes, uint8_t(0xEE)); },
                 [](const BufferPtr& b) { return static_cast<const Bytes*>(b.get()); }, kStride, minBytes);
}

// Runs the copies the way recordArenaCopies does: each into the arena's buffer as it is now.
void replay(Arena& a, std::vector<BufferPtr>& retired) {
    for (const Arena::Copy& c : a.takeCopies(&retired)) {
        Bytes& dst = *(c.index ? a.indices() : a.vertices());
        ASSERT_LE(c.to + c.bytes, dst.size());
        ASSERT_LE(c.bytes, c.src->size());
        std::memcpy(dst.data() + c.to, c.src->data(), c.bytes);
    }
}

Bytes filled(size_t n, std::mt19937& rng) {
    Bytes b(n);
    for (uint8_t& x : b) x = static_cast<uint8_t>(rng());
    return b;
}

struct Mesh {
    std::unique_ptr<Bytes> vertices, indices;
    std::vector<std::unique_ptr<Bytes>> lods;
};

} // namespace

TEST(GeometryArena, EveryPartReadsBackItsOwnBytesThroughGrowths) {
    std::mt19937 rng(11);
    Arena arena = makeArena(256); // small, so it grows often
    std::map<uint64_t, Mesh> meshes;
    std::vector<BufferPtr> retired;
    int growths = 0;
    uint64_t lastCapacity = 0;
    for (int step = 0; step < 300; ++step) {
        const uint64_t key = rng() % 40;
        Mesh& m = meshes[key];
        if (!m.vertices) {
            m.vertices = std::make_unique<Bytes>(filled(kStride * (1 + rng() % 50), rng));
            m.indices = std::make_unique<Bytes>(filled(4 * (3 + rng() % 90), rng));
        } else if (m.lods.size() < 4 && rng() % 2) {
            m.lods.push_back(std::make_unique<Bytes>(filled(4 * (3 + rng() % 40), rng))); // it gained a level
        }
        std::vector<Arena::Source> lods;
        lods.reserve(m.lods.size());
        for (const auto& l : m.lods) lods.push_back({ l.get(), l->size() });
        ASSERT_TRUE(arena.place(key, { m.vertices.get(), m.vertices->size() }, { m.indices.get(), m.indices->size() }, lods));
        if (arena.capacity(true) != lastCapacity) ++growths;
        lastCapacity = arena.capacity(true);
        // Sometimes several placements (and growths) before the copies are recorded.
        if (rng() % 3 == 0) replay(arena, retired);
    }
    replay(arena, retired);
    EXPECT_GT(growths, 4);
    EXPECT_FALSE(retired.empty());
    const Bytes& vb = *arena.vertices();
    const Bytes& ib = *arena.indices();
    for (const auto& [key, m] : meshes) {
        const Arena::Part* p = arena.find(key);
        ASSERT_NE(p, nullptr);
        EXPECT_EQ(0, std::memcmp(vb.data() + uint64_t(p->vertexBase) * kStride, m.vertices->data(), m.vertices->size())) << key;
        EXPECT_EQ(0, std::memcmp(ib.data() + uint64_t(p->fullFirst) * 4, m.indices->data(), m.indices->size())) << key;
        ASSERT_EQ(p->lodFirst.size(), m.lods.size());
        for (size_t l = 0; l < m.lods.size(); ++l)
            EXPECT_EQ(0, std::memcmp(ib.data() + uint64_t(p->lodFirst[l]) * 4, m.lods[l]->data(), m.lods[l]->size())) << key << " level " << l;
    }
}

TEST(GeometryArena, PlacingAgainCopiesNothingAndOddSizesStayOut) {
    std::mt19937 rng(3);
    Arena arena = makeArena(1024);
    Bytes v = filled(kStride * 4, rng), i = filled(4 * 6, rng);
    ASSERT_TRUE(arena.place(1, { &v, v.size() }, { &i, i.size() }, {}));
    std::vector<BufferPtr> retired;
    EXPECT_EQ(arena.takeCopies(&retired).size(), 2u);
    ASSERT_TRUE(arena.place(1, { &v, v.size() }, { &i, i.size() }, {}));
    EXPECT_FALSE(arena.pending()); // the same part again: already there
    Bytes odd(kStride * 2 + 1);
    EXPECT_FALSE(arena.place(2, { &odd, odd.size() }, { &i, i.size() }, {})); // not whole vertices
    EXPECT_EQ(arena.find(2), nullptr);
    arena.forget(1);
    EXPECT_EQ(arena.find(1), nullptr);
}
