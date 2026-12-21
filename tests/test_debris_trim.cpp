// G1029 (KD phone P41, 40992f280): during a sledge hit on the shed, the big roof slab of the house wreck next door vanished
// between two frames and its four skylight panes stayed in the air. The live-piece cap (performance.maxLivePieces, 250 on
// a phone; RigidBreakables::maxDebris) took the oldest resting piece whatever its size, and a baked wreck starts near the
// cap with every piece as old as the bake. Now a cap never takes a piece 1 m long or more, and takes pieces out of view,
// then small ones, first.
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

// Loose whole boxes (no two touch, so no bonds): each its own body, debris from the start (a wreck's pieces).
khy::RigidFracture boxes(const std::vector<std::pair<glm::vec3, glm::vec3>>& centreAndSize) {
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("concrete", mats[0]);
    std::vector<khy::StructurePart> parts;
    for (const auto& [c, s] : centreAndSize) {
        khy::StructurePart p;
        p.centre = c;
        p.size = s;
        p.material = 0;
        p.chunk = 0.0f; // whole
        p.seed = uint32_t(parts.size() + 1);
        parts.push_back(p);
    }
    khy::StructureOptions so;
    so.cell = 0.05f;
    return khy::makeStructure(parts, mats, so);
}

struct Field {
    khy::RigidWorld world{ single() };
    khy::RigidBreakables rb{ world };
    khy::RigidBreakables::ObjectId slab = 0, bits = 0;
    Field() {
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        rb.maxDebris = 100;
        khy::RigidBreakables::Options o;
        o.debris = true;
        o.armAfterSeconds = 100.0f; // nothing breaks here: only the cap is tested
        // The wreck's roof slab, made first (the oldest piece), in front of the eye.
        slab = rb.add(boxes({ { glm::vec3(0.0f), glm::vec3(2.4f, 0.2f, 1.2f) } }), glm::vec3(6.0f, 0.1f, 0.0f), glm::quat(1, 0, 0, 0), o);
        step(5);
        // Ten 20 cm bits: five behind the eye (x -8), five in front of it (x +8).
        std::vector<std::pair<glm::vec3, glm::vec3>> b;
        b.reserve(5);
        for (int i = 0; i < 5; ++i) b.push_back({ glm::vec3(-8.0f, 0.0f, float(i) - 2.0f), glm::vec3(0.2f) });
        for (int i = 0; i < 5; ++i) b.push_back({ glm::vec3(8.0f, 0.0f, float(i) - 2.0f), glm::vec3(0.2f) });
        bits = rb.add(boxes(b), glm::vec3(0.0f, 0.1f, 0.0f), glm::quat(1, 0, 0, 0), o);
        step(120); // all at rest
        rb.setTrimView(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), 0.5f); // looking along +x, 60 degrees each way
    }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            world.step(1.0f / 60.0f);
            rb.step(1.0f / 60.0f, world.takeContacts());
        }
    }
    size_t present(khy::RigidBreakables::ObjectId id, float side) const { // its chunks still there on one side of x = 0
        size_t n = 0;
        const khy::RigidFracture* f = rb.fracture(id);
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            if ((f->chunks[c].centre.x > 0.0f) == (side > 0.0f) && rb.chunkPresent(id, c)) ++n;
        return n;
    }
};

} // namespace

TEST(DebrisTrim, TheCapTakesSmallPiecesOutOfViewFirstAndNeverABigOne) {
    Field f;
    ASSERT_NE(f.slab, 0u);
    ASSERT_NE(f.bits, 0u);
    ASSERT_EQ(f.rb.debrisCount(), 11u) << "the slab and ten bits are all loose debris";
    f.rb.maxDebris = 6;
    f.step(2);
    EXPECT_TRUE(f.rb.chunkPresent(f.slab, 0)) << "the slab is the oldest resting piece, but too big for a cap to take";
    EXPECT_EQ(f.present(f.bits, -1.0f), 0u) << "the five bits behind the eye go first";
    EXPECT_EQ(f.present(f.bits, 1.0f), 5u) << "the five in view stay";
    EXPECT_EQ(f.rb.debrisCount(), 6u);
}

TEST(DebrisTrim, BigPiecesStayOverTheCapWhenNothingElseMayGo) {
    Field f;
    f.rb.maxDebris = 1;
    f.step(2);
    EXPECT_TRUE(f.rb.chunkPresent(f.slab, 0)) << "over the cap by one big piece rather than a hole in the wreck";
    EXPECT_EQ(f.present(f.bits, -1.0f) + f.present(f.bits, 1.0f), 0u) << "every bit went";
    EXPECT_EQ(f.rb.debrisCount(), 1u);
    EXPECT_GT(f.rb.keptForSize(), 0u);
    // With no size kept (debrisKeepSize 0), the slab may go too.
    f.rb.debrisKeepSize = 0.0f;
    f.rb.maxDebris = 0;
    f.step(2);
    EXPECT_FALSE(f.rb.chunkPresent(f.slab, 0));
}
