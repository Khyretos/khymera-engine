// A surf spot's waves (G369, khy/SurfWave.h): a pure function of the shared clock, so two players who load the same
// spot see the same breakers without anything sent; sets come in on schedule, a wave stands up and peels along its
// crest at the speed its peel angle gives, and the spot's file round-trips.
#include "khy/Ocean.h"
#include "khy/SurfWave.h"

#include "TimingBudget.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

// Where along the crest a wave's peel is, m from the peak on its peeling side.
glm::vec2 atCrest(const khy::SurfWaves& w, const khy::SurfCrest& c, float x) {
    const khy::SurfBreak& b = w.spot().brk;
    const glm::vec2 dir(std::cos(b.direction), std::sin(b.direction)), side(-dir.y, dir.x);
    return b.origin + dir * (b.startDistance + c.travelled) + side * (x * float(b.peelSide));
}

} // namespace

TEST(SurfWave, TwoPlayersWithTheSameSpotSeeTheSameWaves) {
    khy::SurfSpot spot = khy::SurfSpot::standard();
    spot.brk.origin = glm::vec2(12.0f, -40.0f);
    spot.brk.direction = 0.6f;
    khy::SurfSpot other;
    ASSERT_TRUE(other.fromJson(spot.toJson())) << "the file the other player loads";
    const khy::SurfWaves a(spot), b(other);
    for (double t : { 0.0, 13.25, 401.5, 86399.9 })
        for (int xStep = 0; -80.0f + float(xStep) * 7.3f <= 80.0f; ++xStep) {
            const float x = -80.0f + float(xStep) * 7.3f;
            for (int zStep = 0; -120.0f + float(zStep) * 9.1f <= 40.0f; ++zStep) {
                const float z = -120.0f + float(zStep) * 9.1f;
                ASSERT_FLOAT_EQ(a.height({ x, z }, t), b.height({ x, z }, t)) << x << "," << z << " at " << t;
                const khy::SurfFace fa = a.face({ x, z }, t), fb = b.face({ x, z }, t);
                ASSERT_EQ(fa.wave, fb.wave);
                ASSERT_FLOAT_EQ(fa.toPeel, fb.toPeel);
            }
        }
}

TEST(SurfWave, WavesComeInSetsWithALullBetween) {
    khy::SurfSpot spot = khy::SurfSpot::standard();
    spot.brk.period = 10.0f;
    spot.brk.setSize = 3;
    spot.brk.lull = 40.0f;
    const khy::SurfWaves w(spot);
    // Within a set: one period apart; the next set: a period plus the lull after the last.
    EXPECT_DOUBLE_EQ(w.crest(1, 0.0).born - w.crest(0, 0.0).born, 10.0);
    EXPECT_DOUBLE_EQ(w.crest(2, 0.0).born - w.crest(1, 0.0).born, 10.0);
    EXPECT_DOUBLE_EQ(w.crest(3, 0.0).born - w.crest(2, 0.0).born, 50.0);
    EXPECT_DOUBLE_EQ(w.crest(-1, 0.0).born, -50.0) << "before the clock's 0 the schedule runs on the same way";
    // The set builds: on average the last wave of a set is the biggest (bigLast), whatever the seed's spread.
    double first = 0.0, last = 0.0;
    for (int k = 0; k < 200; ++k) {
        first += double(w.crest(k * 3, 0.0).height);
        last += double(w.crest(k * 3 + 2, 0.0).height);
    }
    EXPECT_GT(last, first * 1.05);
    // Alive now: the waves between being born and running out on the beach, seaward first.
    std::vector<khy::SurfCrest> list;
    w.crests(25.0, list);
    ASSERT_GE(list.size(), 2u);
    for (size_t i = 1; i < list.size(); ++i) EXPECT_LT(list[i - 1].travelled, list[i].travelled) << "seaward first";
}

TEST(SurfWave, ItStandsUpAndPeelsAlongTheCrestAtItsPeelSpeed) {
    khy::SurfSpot spot = khy::SurfSpot::standard();
    spot.swell.clear(); // the breaker alone
    spot.brk.peelAngle = 45.0f;
    spot.brk.speed = 6.0f;
    const khy::SurfWaves w(spot);
    const float peel = spot.brk.peelSpeed();
    EXPECT_NEAR(peel, 6.0f, 1e-3f) << "45 degrees: as fast along the crest as the crest comes in";
    const khy::SurfCrest c0 = w.crest(0, 0.0);
    const double t = c0.breaksAt + 3.0; // 18 m of the crest have broken
    const khy::SurfCrest c = w.crest(0, t);
    const khy::SurfFace behind = w.face(atCrest(w, c, 6.0f) + glm::vec2(0.0f), t);
    const khy::SurfFace shoulder = w.face(atCrest(w, c, 30.0f), t);
    EXPECT_TRUE(behind.broken) << "6 m along, the peel passed 2 s ago";
    EXPECT_NEAR(behind.toPeel, 6.0f - 3.0f * peel, 0.5f);
    EXPECT_FALSE(shoulder.broken) << "30 m along it has not reached yet";
    EXPECT_NEAR(shoulder.toPeel, 30.0f - 3.0f * peel, 0.5f);
    // In front of the crest, just ahead of the peel the face stands steeper than far out on the shoulder, and much
    // steeper than the same wave out the back before it reached the break line.
    const khy::SurfBreak& b = spot.brk;
    const glm::vec2 dir(std::cos(b.direction), std::sin(b.direction));
    // The steepest the face gets on a line across the wave there.
    auto steepest = [&](const khy::SurfCrest& cr, float x, double at) {
        float most = 0.0f;
        for (int uStep = 0; -b.width + float(uStep) * 0.1f <= b.width; ++uStep) {
            const float u = -b.width + float(uStep) * 0.1f;
            most = std::max(most, w.face(atCrest(w, cr, x) + dir * u, at).steepness);
        }
        return most;
    };
    const float nearPeel = steepest(c, 3.0f * peel + 2.0f, t);
    const float farOut = steepest(c, 3.0f * peel + 40.0f, t);
    const double early = c0.born + 3.0;
    const float outBack = steepest(w.crest(0, early), 3.0f * peel + 2.0f, early);
    const float front = 0.15f * b.width;
    EXPECT_GT(nearPeel, farOut * 1.3f);
    EXPECT_GT(nearPeel, outBack * 2.0f);
    EXPECT_GT(w.face(atCrest(w, c, 3.0f * peel + 1.0f) + dir * front * 0.5f, t).lip, 0.3f) << "the lip throws just ahead of the peel";
    std::printf("[ surf ] peel %.1f m/s; face steepness near the peel %.2f, 40 m out on the shoulder %.2f, out the back %.2f\n",
                double(peel), double(nearPeel), double(farOut), double(outBack));
}

TEST(SurfWave, ABadSpotFileSaysWhy) {
    khy::SurfSpot s;
    std::string why;
    EXPECT_FALSE(s.fromJson("{", &why));
    EXPECT_FALSE(why.empty());
    EXPECT_FALSE(s.fromJson(R"({"kind":"khymera.surf","version":1,"break":{"startDistance":10,"breakDistance":0,"endDistance":50}})", &why));
    EXPECT_NE(why.find("start < break < end"), std::string::npos) << why;
    EXPECT_FALSE(s.fromJson(R"({"kind":"khymera.surf","version":9})", &why));
    EXPECT_NE(why.find("newer"), std::string::npos) << why;
}

// G373's budget starts here: what the CPU side costs a frame (a surfer's board samples, the camera, foam spots).
TEST(SurfWave, AHeightCostsMicroseconds) {
    const khy::SurfWaves w(khy::SurfSpot::standard());
    double sum = 0.0;
    const int n = 20000;
    const double us = khy_test::fastestRun(3, [&] { // fastest of 3 (a loaded machine, 13 Dec WSL)
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < n; ++i) sum += double(w.height({ float(i % 200) - 100.0f, float(i / 200) - 50.0f }, 30.0 + i * 1e-4));
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
    });
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < n / 10; ++i) sum += double(w.face({ float(i % 200) - 100.0f, float(i / 200) - 50.0f }, 30.0).height);
    const double faceUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / (n / 10);
    std::printf("[ surf ] height %.2f us, face %.2f us (sum %.1f)\n", us, faceUs, sum);
    EXPECT_LT(us, 50.0) << "a debug build on a slow machine still has room for hundreds a frame";
}

// G373: a frame of a full beach: 16 boards sampled at 8 points each (face), the camera and 150 foam spots (height).
// The CPU slice for the waves is 0.3 ms on the Steam Deck (docs/SURF.md "Frame budget"); the cloud test machine is
// slower than a Deck's CPU per core, so the same number holds here with room.
TEST(SurfWave, ABeachOfSurfersFitsTheWaveBudget) {
    // 16 boards x 8 face queries plus 151 height look-ups a frame (docs/SURF.md "Frame budget"). A wall-clock
    // number on a shared machine is noisy: 5 runs of 120 frames, and the fastest run's average is the one
    // checked (what the code costs when nothing else takes the CPU; the slower runs are other programs).
    const khy::SurfWaves w(khy::SurfSpot::standard());
    double keep = 0.0, best = 1e9, worstFrame = 0.0;
    const int frames = 120;
    for (int run = 0; run < 5; ++run) {
        double sum = 0.0;
        for (int f = 0; f < frames; ++f) {
            const double t = 12.0 + f / 60.0;
            const auto t0 = std::chrono::steady_clock::now();
            for (int board = 0; board < 16; ++board)
                for (int s = 0; s < 8; ++s) keep += double(w.face({ -10.0f + float(board) * 4.0f + float(s & 1) * 0.8f, -5.0f + (float(s >> 1)) * 0.5f }, t).height);
            for (int spot = 0; spot < 151; ++spot) keep += double(w.height({ float(spot % 30) * 3.0f - 40.0f, float(spot / 30) * 6.0f - 15.0f }, t));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            worstFrame = std::max(worstFrame, ms);
            sum += ms;
        }
        std::printf("[ surf ] run %d: a beach frame of wave queries %.3f ms average\n", run + 1, sum / frames);
        best = std::min(best, sum / frames);
    }
    std::printf("[ surf ] fastest run %.3f ms a frame, worst single frame %.3f ms (%.1f)\n", best, worstFrame, keep);
    // Machine-relative (G525): the 0.3 ms is the Deck's slice; the limit here is 0.25 ms (1.75x the cloud's 0.143 ms, so a 2x slowdown
    // fails) times how much slower than the cloud this CPU is by the reference loop (khy_test::machineSlowness, TimingBudget.h).
    const double slow = khy_test::machineSlownessNow(khy_test::kReferenceLoopMs); // measured just after, under the same load (13 Dec WSL)
    std::printf("[ surf ] this machine is %.2fx the reference (loop %.3f ms vs %.3f ms), limit %.3f ms\n", slow, khy_test::referenceLoopMs(), khy_test::kReferenceLoopMs, khy_test::timingLimitMs(0.25) * slow);
    EXPECT_LT(best, khy_test::timingLimitMs(0.25) * slow);
}

TEST(SurfWave, TheSwellSlopeMatchesItsHeights) {
    // OceanWaves::heightAndSlope gives the slope from the waves' derivatives; it must agree with the
    // slope read from heights a little apart (what face() did before, at five height look-ups).
    khy::OceanWaves sea;
    sea.waves() = khy::SurfSpot::standard().swell;
    double worst = 0.0;
    for (int i = 0; i < 200; ++i) {
        const glm::vec2 xz(float(i % 20) * 3.7f - 30.0f, float(i / 20) * 5.3f - 25.0f);
        const float t = 3.0f + float(i) * 0.37f;
        glm::vec2 slope;
        const float h = sea.heightAndSlope(xz, t, slope);
        EXPECT_NEAR(h, sea.height(xz, t), 1e-4f);
        const float e = 0.01f;
        const glm::vec2 fd((sea.height(xz + glm::vec2(e, 0), t) - sea.height(xz - glm::vec2(e, 0), t)) / (2 * e),
                           (sea.height(xz + glm::vec2(0, e), t) - sea.height(xz - glm::vec2(0, e), t)) / (2 * e));
        worst = std::max(worst, double(glm::length(slope - fd)));
    }
    std::printf("[ surf ] swell slope vs heights: worst difference %.5f\n", worst);
    EXPECT_LT(worst, 2e-3);
}
