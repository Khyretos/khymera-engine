// The breaking waves' own surface (G370, khy/SurfBreakers.h): a ribbon along each near crest whose lip is thrown
// forward over the face (a height field can't do that), whitewater foam only where the wave has broken, sane
// normals, and cheap enough to rebuild every frame.
#include "khy/SurfBreakers.h"

#include "TimingBudget.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

// A time when wave 0 has just started peeling at the peak (the barrel is there and on the shoulder ahead).
double justBroken(const khy::SurfWaves& w) { return w.crest(0, 0.0).breaksAt + 1.5; }

} // namespace

TEST(SurfBreakers, TheLipIsThrownOverTheFace) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const double t = justBroken(w);
    khy::SurfBreakerSettings set;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const khy::SurfBreakerStats s = khy::buildSurfBreakers(w, t, glm::vec3(0.0f, 2.0f, 0.0f), set, v, idx);
    ASSERT_GT(s.crests, 0);
    ASSERT_GT(s.triangles, 0u);
    ASSERT_EQ(idx.size() % 3, 0u);
    for (uint32_t i : idx) ASSERT_LT(i, v.size());
    const int rows = set.profileRows + set.curlRows;
    ASSERT_EQ(v.size() % size_t(rows), 0u);
    const glm::vec2 dir = w.travel();
    // A column folds over when the lip's tip is ahead of the crest's top and hangs above the face below it:
    // the water's surface crosses the same vertical line more than once (a barrel).
    // The peel is this far along the crest now: the lip throws in the few metres ahead of it.
    const khy::SurfBreak& brk = w.spot().brk;
    const float peelAt = brk.peelSpeed() * float(t - w.crest(0, 0.0).breaksAt);
    float nearest = 1e9f, farthest = -1e9f;
    int folded = 0, columns = int(v.size()) / rows;
    for (int k = 0; k < columns; ++k) {
        const khy::Vertex* c = &v[size_t(k) * size_t(rows)];
        int top = 0;
        for (int r = 0; r < set.profileRows; ++r)
            if (c[r].position.y > c[top].position.y) top = r;
        const khy::Vertex& tip = c[rows - 1];
        const float uTip = glm::dot(glm::vec2(tip.position.x, tip.position.z), dir);
        const float uTop = glm::dot(glm::vec2(c[top].position.x, c[top].position.z), dir);
        if (uTip <= uTop + 0.1f) continue;
        for (int r = top; r + 1 < set.profileRows; ++r) {
            const float u0 = glm::dot(glm::vec2(c[r].position.x, c[r].position.z), dir);
            const float u1 = glm::dot(glm::vec2(c[r + 1].position.x, c[r + 1].position.z), dir);
            if ((u0 - uTip) * (u1 - uTip) > 0.0f || std::abs(u1 - u0) < 1e-5f) continue;
            const float face = c[r].position.y + (c[r + 1].position.y - c[r].position.y) * (uTip - u0) / (u1 - u0);
            if (tip.position.y > face + 0.15f) {
                ++folded;
                const float along = glm::dot(glm::vec2(tip.position.x, tip.position.z) - brk.origin, w.across()) * float(brk.peelSide);
                nearest = std::min(nearest, along - peelAt);
                farthest = std::max(farthest, along - peelAt);
                break;
            }
        }
    }
    std::printf("[surf breakers] %d crests, %d columns, %zu vertices, %zu triangles, %d columns fold over, from %.1f to %.1f m ahead of the peel\n",
                s.crests, columns, s.vertices, s.triangles, folded, double(nearest), double(farthest));
    EXPECT_GE(folded, 2) << "the barrel: the lip hangs over the face on part of the crest";
    EXPECT_GT(nearest, -4.0f) << "where the lip throws: just ahead of the peel, not behind it in the whitewater";
    EXPECT_LT(farthest, 10.0f) << "nor far out on the shoulder";
    for (const khy::Vertex& x : v) {
        ASSERT_NEAR(glm::length(x.normal), 1.0f, 1e-3f);
        ASSERT_FLOAT_EQ(x.color.z, -1.0f) << "the water shader's breaker mode";
    }
}

TEST(SurfBreakers, FoamOnlyWhereItHasBroken) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const khy::SurfCrest c0 = w.crest(0, 0.0);
    khy::SurfBreakerSettings set;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    // Before the break: rising swell, no whitewater on its face (the lip has not been thrown either).
    khy::buildSurfBreakers(w, c0.breaksAt - 4.0, glm::vec3(0.0f), set, v, idx);
    ASSERT_FALSE(v.empty());
    float before = 0.0f;
    for (const khy::Vertex& x : v) before = std::max(before, x.color.y);
    // Well after: the bore behind the peel is white.
    khy::buildSurfBreakers(w, c0.breaksAt + 4.0, glm::vec3(0.0f, 0.0f, 0.0f), set, v, idx);
    float after = 0.0f;
    for (const khy::Vertex& x : v) after = std::max(after, x.color.y);
    std::printf("[surf breakers] most foam before the break %.2f, after %.2f\n", double(before), double(after));
    EXPECT_LT(before, 0.05f);
    EXPECT_GT(after, 0.5f);
}

TEST(SurfBreakers, RebuildingEveryFrameIsCheap) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    const double t0 = justBroken(w);
    khy::SurfBreakerSettings set;
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    size_t most = 0;
    const int frames = 60;
    // Fastest of 5 runs (TimingBudget.h fastestRun): one run failed in WSL suite-repeat under load (13 Dec).
    const double ms = khy_test::fastestRun(5, [&] {
        const auto a = std::chrono::steady_clock::now();
        for (int f = 0; f < frames; ++f) {
            khy::buildSurfBreakers(w, t0 + f / 60.0, glm::vec3(0.0f, 2.0f, 0.0f), set, v, idx);
            most = std::max(most, v.size());
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / frames;
    });
    std::printf("[surf breakers] %.3f ms a frame to rebuild (fastest of 5), up to %zu vertices\n", ms, most);
    // docs/SURF.md frame budget: the breaker mesh build gets 0.5 ms on the Deck, 1.0 ms on a phone (unoptimised debug builds get slack).
    // Machine-relative (G525): 0.5 ms is 1.5x the cloud's 0.33 ms (a 2x slowdown fails), times how much slower than the cloud this CPU
    // is by the reference loop (TimingBudget.h). Unoptimised builds get more room, like every timing test.
    const double slow = khy_test::machineSlownessNow(khy_test::kReferenceLoopMs); // the loop under the same load, just after
    std::printf("[surf breakers] this machine is %.2fx the reference (loop %.3f ms vs %.3f ms)\n", slow, khy_test::referenceLoopMs(), khy_test::kReferenceLoopMs);
    EXPECT_LT(ms, khy_test::timingLimitMs(0.5) * slow);
    EXPECT_LT(most, 40000u) << "the ribbon stays a small mesh";
}

TEST(SurfBreakers, SprayFliesWhereTheLipLandsAndIsTheSameForEveryone) {
    khy::SurfSpot spot = khy::SurfSpot::standard();
    const khy::SurfWaves w(spot);
    const khy::SurfCrest c0 = w.crest(0, 0.0);
    khy::SurfBreakerSettings set;
    std::vector<khy::SurfSpray> a, b;
    // Well before the break: a rising swell throws nothing.
    khy::surfSpray(w, c0.breaksAt - 5.0, 1.0f / 60.0f, glm::vec3(0.0f), set, a);
    EXPECT_TRUE(a.empty());
    // Just after: spray, and the same frame gives the same puffs (any machine, any number of calls).
    size_t total = 0;
    for (int f = 0; f < 60; ++f) {
        const double t = c0.breaksAt + 0.3 + f / 60.0;
        khy::surfSpray(w, t, 1.0f / 60.0f, glm::vec3(0.0f), set, a);
        khy::surfSpray(w, t, 1.0f / 60.0f, glm::vec3(0.0f), set, b);
        ASSERT_EQ(a.size(), b.size());
        for (size_t i = 0; i < a.size(); ++i) ASSERT_EQ(a[i].position, b[i].position);
        ASSERT_LE(a.size(), size_t(std::ceil(float(set.sprayPerSecond) / 60.0f))) << "the budget";
        for (const khy::SurfSpray& p : a) ASSERT_GT(p.velocity.y, 0.0f);
        total += a.size();
    }
    std::printf("[surf breakers] %zu spray puffs in the second after the break\n", total);
    EXPECT_GT(total, 50u);
    // The spot's spray at 0: none.
    spot.brk.spray = 0.0f;
    const khy::SurfWaves calm(spot);
    khy::surfSpray(calm, c0.breaksAt + 0.5, 1.0f / 60.0f, glm::vec3(0.0f), set, a);
    EXPECT_TRUE(a.empty());
}
