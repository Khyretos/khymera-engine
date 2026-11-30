// The GL tier's crowd choices (engine/src/BigCrowdGl.h): which clip, which two poses, which mesh.
#include "../engine/src/BigCrowdGl.h"

#include <gtest/gtest.h>

using khy::CrowdAction;

namespace {
khy::CrowdBodyBake bodyWith(std::initializer_list<CrowdAction> actions) {
    khy::CrowdBodyBake body;
    uint32_t first = 0;
    for (const CrowdAction a : actions) {
        khy::CrowdClipBake& c = body.clips[static_cast<size_t>(a)];
        c.firstFrame = first;
        c.frames = 10;
        c.fps = 10.0f;
        c.duration = 1.0f;
        first += c.frames;
    }
    return body;
}
} // namespace

TEST(BigCrowdGl, AMissingClipPlaysIdleThenWalkThenAnything) {
    const khy::CrowdBodyBake all = bodyWith({ CrowdAction::Walk, CrowdAction::Idle, CrowdAction::Run });
    EXPECT_EQ(khy::crowdClipOrFallback(all, static_cast<size_t>(CrowdAction::Run)).firstFrame, 20u);
    EXPECT_EQ(khy::crowdClipOrFallback(all, static_cast<size_t>(CrowdAction::Dance)).firstFrame, 10u); // idle
    const khy::CrowdBodyBake noIdle = bodyWith({ CrowdAction::Run, CrowdAction::Walk });
    EXPECT_EQ(khy::crowdClipOrFallback(noIdle, static_cast<size_t>(CrowdAction::Dance)).firstFrame, 10u); // walk
    const khy::CrowdBodyBake onlyRun = bodyWith({ CrowdAction::Run });
    EXPECT_EQ(khy::crowdClipOrFallback(onlyRun, static_cast<size_t>(CrowdAction::Idle)).frames, 10u);
}

TEST(BigCrowdGl, FramesLoopRoundOrStopAtTheEnd) {
    khy::CrowdClipBake clip;
    clip.firstFrame = 100;
    clip.frames = 10;
    clip.fps = 10.0f;
    clip.duration = 1.0f;
    khy::CrowdFramePair f = khy::crowdFramePair(clip, 0.25f);
    EXPECT_EQ(f.first, 102u);
    EXPECT_EQ(f.second, 103u);
    EXPECT_NEAR(f.between, 0.5f, 1e-4f);
    f = khy::crowdFramePair(clip, 1.95f); // the last frame blends into the first
    EXPECT_EQ(f.first, 109u);
    EXPECT_EQ(f.second, 100u);
    clip.loop = false;
    f = khy::crowdFramePair(clip, 5.0f);
    EXPECT_EQ(f.first, 109u);
    EXPECT_EQ(f.second, 109u);
}

TEST(BigCrowdGl, FartherPeopleGetCoarserMeshes) {
    const glm::vec3 limits(0.10f, 0.045f, 0.022f);
    EXPECT_EQ(khy::crowdGlLevel(0.20f, 1.0f, limits, true), 0);
    EXPECT_EQ(khy::crowdGlLevel(0.06f, 1.0f, limits, true), 1);
    EXPECT_EQ(khy::crowdGlLevel(0.01f, 1.0f, limits, true), 2);
    EXPECT_EQ(khy::crowdGlLevel(0.06f, 2.0f, limits, true), 0); // a bias above 1 keeps finer meshes farther
    EXPECT_EQ(khy::crowdGlLevel(0.001f, 1.0f, limits, false), 0);
}
