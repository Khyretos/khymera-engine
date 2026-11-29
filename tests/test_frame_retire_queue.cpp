// FrameRetireQueue: GPU resources of removed objects are kept until the
// frames that may still draw them have completed (the fix for the
// "vkDestroyBuffer ... currently in use by VkCommandBuffer" validation
// error when a breakable split in khy_demo's stress test).

#include "khy/FrameRetireQueue.h"
#include <gtest/gtest.h>

using khy::FrameRetireQueue;

namespace {
struct Tracked {
    explicit Tracked(int* counter) : alive(counter) { ++*alive; }
    ~Tracked() { --*alive; }
    int* alive;
};
} // namespace

TEST(FrameRetireQueue, KeepsResourceUntilItsFrameCompletes) {
    int alive = 0;
    FrameRetireQueue q;
    q.retire(5, std::make_shared<Tracked>(&alive)); // frame 5 may still reference it
    EXPECT_EQ(q.releaseCompleted(4), 0u);
    EXPECT_EQ(alive, 1);
    EXPECT_EQ(q.releaseCompleted(5), 1u);
    EXPECT_EQ(alive, 0);
    EXPECT_EQ(q.pending(), 0u);
}

TEST(FrameRetireQueue, ReleasesOnlyCompletedFramesAndKeepsOrder) {
    int alive = 0;
    FrameRetireQueue q;
    for (uint64_t f = 1; f <= 6; ++f) q.retire(f, std::make_shared<Tracked>(&alive));
    EXPECT_EQ(q.releaseCompleted(3), 3u);
    EXPECT_EQ(alive, 3);
    EXPECT_EQ(q.releaseCompleted(3), 0u); // nothing twice
    EXPECT_EQ(q.releaseCompleted(10), 3u);
    EXPECT_EQ(alive, 0);
}

TEST(FrameRetireQueue, IgnoresNullAndReleasesAllOnShutdown) {
    int alive = 0;
    FrameRetireQueue q;
    q.retire(1, nullptr);
    EXPECT_EQ(q.pending(), 0u);
    q.retire(100, std::make_shared<Tracked>(&alive));
    q.releaseAll();
    EXPECT_EQ(alive, 0);
}

TEST(FrameRetireQueue, TakesOwnershipFromUniquePtr) {
    int alive = 0;
    FrameRetireQueue q;
    auto owned = std::make_unique<Tracked>(&alive);
    q.retire(2, std::shared_ptr<Tracked>(std::move(owned)));
    EXPECT_EQ(owned, nullptr);
    EXPECT_EQ(alive, 1);
    q.releaseCompleted(2);
    EXPECT_EQ(alive, 0);
}

// A resource whose destructor retires its own parts (TerrainLook, OceanRenderer): the parts must
// stay queued and go later, never be lost while the queue walks its entries.
namespace {
struct RetiresParts {
    FrameRetireQueue* q;
    int* alive;
    uint64_t frame;
    RetiresParts(FrameRetireQueue* queue, int* count, uint64_t partsFrame) : q(queue), alive(count), frame(partsFrame) {}
    RetiresParts(const RetiresParts&) = delete;
    RetiresParts& operator=(const RetiresParts&) = delete;
    ~RetiresParts() {
        for (int i = 0; i < 8; ++i) q->retire(frame, std::make_shared<Tracked>(alive));
    }
};
} // namespace

TEST(FrameRetireQueue, PartsRetiredWhileReleasingAreKept) {
    int alive = 0;
    FrameRetireQueue q;
    for (uint64_t f = 1; f <= 4; ++f) q.retire(f, std::make_shared<RetiresParts>(&q, &alive, 10));
    q.retire(20, std::make_shared<Tracked>(&alive));
    EXPECT_EQ(q.releaseCompleted(4), 4u);
    EXPECT_EQ(alive, 33);           // 4 x 8 parts and the later one, none lost
    EXPECT_EQ(q.pending(), 33u);
    EXPECT_EQ(q.releaseCompleted(10), 32u);
    EXPECT_EQ(alive, 1);
}

TEST(FrameRetireQueue, ReleaseAllAlsoReleasesWhatItsResourcesRetire) {
    int alive = 0;
    FrameRetireQueue q;
    q.retire(50, std::make_shared<RetiresParts>(&q, &alive, 60));
    q.releaseAll();
    EXPECT_EQ(alive, 0);
    EXPECT_EQ(q.pending(), 0u);
}
