#include "khy/StairGait.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// khy::StairGait (task 122i) on walk_demo's stairs: nine steps of 0.2 m, 0.4 m deep,
// from z = -12 going -z. The feet go tread by tread, one foot at a time; they pass each
// other at a walk, meet on each tread when slow, skip a tread at a run; no sole goes into
// a riser; the gait hands the feet back to the clip on the floors at the ends.

namespace {

using khy::StairGait;

// The flight walked (walk_demo's unless a test sets another; Flight restores it).
float kZ0 = -12.0f, kDepth = 0.4f, kRise = 0.2f;
int kCount = 9;
struct Flight {
    Flight(float z0, float depth, float rise, int count) {
        kZ0 = z0;
        kDepth = depth;
        kRise = rise;
        kCount = count;
    }
    ~Flight() {
        kZ0 = -12.0f;
        kDepth = 0.4f;
        kRise = 0.2f;
        kCount = 9;
    }
    Flight(const Flight&) = delete;
    Flight& operator=(const Flight&) = delete;
};

float heightAt(float z) {
    if (z > kZ0) return 0.0f;
    const int i = std::min(kCount, static_cast<int>((kZ0 - z) / kDepth) + 1);
    return kRise * float(i);
}
// 0 = the floor before the stairs, 1..kCount the treads, kCount + 1 the top.
int treadAt(float z) {
    if (z > kZ0) return 0;
    return std::min(kCount + 1, static_cast<int>((kZ0 - z) / kDepth) + 1);
}

struct Walk {
    int landings = 0;
    int changesOfFoot = 0;
    std::vector<int> past;      // treads past the other foot, per landing on the stairs
    float worstInside = 0.0f;   // m a sole point went under the ground under it
    bool activeAtEnd = true;
    bool wasActive = false;
    float fastestHeld = 0.0f;   // m/s: the body's quickest on the flight while the gait held it down (downHold)
    std::string worstAt;        // where worstInside was: the frame, the foot, the sole point, the body (a failed check prints it)
    float worstBehind = 0.0f;   // m the hindmost foot was behind the body along the walk, on the flight
    StairGait::Stats stats;
};

// Walks the body at `speed` up (dir -1) or down (dir +1) the stairs for `seconds`; while the
// gait is off the feet follow a clip-like walk (a step every 0.45 m). With `downHold` (Settings::downHold) the body is held,
// as a game's controller holds it, to the gait's speedLimit while the gait steps it down (holdingDown). `runUp`: m more of
// floor before the flight, so the gait's eased pace (m_speed, from 0 at the first frame) has caught up with the body before
// the first riser comes within reach: with none, the pace read about 0 there, so a 1.6 m/s body was never taken for a jog.
// `fps`: frames a second (the game's at its lowest is 15).
Walk walk(float speed, float dir, float seconds, float downHold = 0.0f, float runUp = 0.0f, float fps = 60.0f) {
    StairGait g;
    auto& s = g.settings();
    s.downHold = downHold;
    s.ankleHeight = 0.08f;
    s.legLength = 0.88f;
    s.hipHeight = 0.95f;
    s.halfWidth = 0.1f;
    s.toeFront = 0.18f;
    const StairGait::Ground ground = [](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    float z = dir < 0.0f ? kZ0 + 1.5f + runUp : kZ0 - kDepth * float(kCount) - 1.4f - runUp;
    // (the left foot on the body's left whichever way it walks: facing +z the right is -x; set the other way the feet started
    // crossed, which the gait now lets go of, 2026-12-02)
    glm::vec3 ankles[2] = {glm::vec3(0.1f * dir, 0.08f + heightAt(z), z), glm::vec3(-0.1f * dir, 0.08f + heightAt(z), z - 0.3f * dir)};
    Walk w;
    bool planted[2] = {true, true};
    int lastTread[2] = {treadAt(ankles[0].z), treadAt(ankles[1].z)};
    int lastFoot = -1;
    const float dt = 1.0f / fps;
    const int frames = static_cast<int>(seconds * fps);
    for (int f = 0; f < frames; ++f) {
        const float v = g.holdingDown() && g.speedLimit() > 0.0f ? std::min(speed, g.speedLimit()) : speed;
        if (g.holdingDown() && treadAt(z) >= 1 && treadAt(z) < kCount) w.fastestHeld = std::max(w.fastestHeld, v); // (on the flight: off its foot the floor's depth sets the limit)
        z += dir * v * dt;
        const glm::vec3 body(0.0f, heightAt(z), z);
        g.update(body, glm::vec3(0.0f, 0.0f, dir * v), glm::vec3(0.0f, 0.0f, dir), ankles, true, ground, dt);
        if (g.active()) {
            w.wasActive = true;
            for (int i = 0; i < 2; ++i) {
                const StairGait::Foot& ft = g.foot(i);
                ankles[i] = ft.at;
                if (treadAt(z) >= 1 && treadAt(z) <= kCount) w.worstBehind = std::max(w.worstBehind, (z - ft.at.z) * dir);
                // Heel, ball and toe tip over the ground under them (the heel up on the push-off is fine).
                for (float along : {-s.heelBack, 0.0f, s.toeFront}) {
                    const float pz = ft.at.z + dir * along;
                    const float sole = ft.at.y - s.ankleHeight - ft.heel; // the heel's lift is the ankle's, the ball stays down
                    const float in = heightAt(pz) - sole;
                    if (in > w.worstInside) {
                        w.worstInside = in;
                        char buf[512];
                        std::snprintf(buf, sizeof buf,
                                      "frame %d foot %d point %+.2f (z %.3f, tread %d, ground %.3f, sole %.3f) planted %d t %.2f heel %.3f "
                                      "landDrop %.3f floor %.3f; body z %.3f (tread %d) at %.2f m/s, limit %.2f, holding %d",
                                      f, i, double(along), double(pz), treadAt(pz), double(heightAt(pz)), double(sole), ft.planted ? 1 : 0, double(ft.t), double(ft.heel), double(ft.landDrop), double(ft.floor), double(z),
                                      treadAt(z), double(v), double(g.speedLimit()), g.holdingDown() ? 1 : 0);
                        w.worstAt = buf;
                    }
                }
                if (ft.planted && !planted[i]) {
                    ++w.landings;
                    if (lastFoot >= 0 && lastFoot != i) ++w.changesOfFoot;
                    lastFoot = i;
                    const int t = treadAt(ft.at.z);
                    const int other = lastTread[1 - i];
                    // (and the last step down onto the floor at the foot: G346's two-tread drop was that step)
                    if ((t >= 1 && t <= kCount) || (t == kCount + 1 && other <= kCount && dir < 0.0f) || (t == 0 && other >= 1 && dir > 0.0f))
                        w.past.push_back(std::abs(t - other));
                }
                if (ft.planted) lastTread[i] = treadAt(ft.at.z);
                planted[i] = ft.planted;
            }
        } else {
            const float ph = (z * dir) / 0.9f * 6.2831853f;
            for (int i = 0; i < 2; ++i) {
                const float o = 0.35f * std::sin(ph + float(i) * 3.14159265f);
                const float zz = z + dir * o;
                ankles[i] = glm::vec3((i ? 0.1f : -0.1f) * -dir, heightAt(zz) + 0.08f + std::max(0.0f, 0.1f * std::cos(ph + float(i) * 3.14159265f)), zz);
                planted[i] = true;
                lastTread[i] = treadAt(zz);
            }
        }
    }
    w.activeAtEnd = g.active();
    w.stats = g.stats();
    return w;
}

TEST(StairGait, WalkUpOneTreadPerFootLegsPassing) {
    const Walk w = walk(0.9f, -1.0f, 9.0f);
    ASSERT_TRUE(w.wasActive);
    ASSERT_GE(w.landings, 8);
    EXPECT_EQ(w.changesOfFoot, w.landings - 1) << "one foot at a time, left and right in turn";
    int ones = 0;
    for (int p : w.past) {
        EXPECT_GE(p, 1) << "a foot never stops beside the other on one tread at a walk";
        ones += p == 1;
    }
    EXPECT_GE(ones, static_cast<int>(w.past.size()) - 1);
    EXPECT_LT(w.worstInside, 0.015f) << "no sole into a riser";
    EXPECT_FALSE(w.activeAtEnd) << "on the floor at the top the clip has the feet again";
}

// G404 r3: at 15 fps each step waited for the frame after the last one landed and started from t 0 (5 frames a step for a
// 0.21 s swing): jogging up the walk demo's stone stairs the feet fell 0.66 m behind and the hips crouched 0.45 m to reach
// the one behind. The time left of a frame now carries into the next step: the feet keep up about as at 60 fps.
TEST(StairGait, AJogUpKeepsItsFeetUnderItAt15FramesASecond) {
    const Walk at60 = walk(1.5f, -1.0f, 7.0f, 0.0f, 1.0f, 60.0f);
    const Walk at15 = walk(1.5f, -1.0f, 7.0f, 0.0f, 1.0f, 15.0f);
    std::printf("jog up, hindmost foot behind the body: %.3f m at 60 fps, %.3f m at 15 fps\n", double(at60.worstBehind), double(at15.worstBehind));
    ASSERT_TRUE(at15.wasActive);
    EXPECT_LE(at15.worstBehind, at60.worstBehind + 0.15f);
}

TEST(StairGait, WalkDownOneTreadPerFoot) {
    const Walk w = walk(0.8f, 1.0f, 9.0f);
    ASSERT_TRUE(w.wasActive);
    ASSERT_GE(w.landings, 8);
    EXPECT_EQ(w.changesOfFoot, w.landings - 1);
    for (int p : w.past) {
        EXPECT_GE(p, 1);
        EXPECT_LE(p, 1) << "down, one tread a step (two at once folds the trailing leg, G346)";
    }
    EXPECT_LT(w.worstInside, 0.015f);
    EXPECT_FALSE(w.activeAtEnd);
}

// G405 (KD base_steps, 8352c710c): down a flight faster than the gait follows (tread x maxCadenceDown: 1.0 m/s here) is a
// jog, the clip's legs; every pace a player has was past it, so no walk down was ever stepped. Settings::downHold: a body coming
// in no faster than it is stepped tread by tread and held to the gait's pace; faster is still a jog; 0 (the default) as before.
// (Each walk comes in from 3 m off the flight at its full pace, as a player does: BUILD's gate b30fd5278 started 1.4 m off, where
// the gait's pace had not caught up and every walk was stepped, downHold or not.)
TEST(StairGait, DownHoldStepsAWalkDownAndLeavesAFasterOneAJog) {
    const float runUp = 3.0f;
    const Walk plain = walk(1.6f, 1.0f, 9.0f, 0.0f, runUp);
    EXPECT_FALSE(plain.wasActive) << "downHold 0: a walk down past the gait's pace is a jog, as before";
    const Walk held = walk(1.6f, 1.0f, 9.0f, 2.0f, runUp);
    ASSERT_TRUE(held.wasActive) << "downHold 2 m/s: a 1.6 m/s walk down is stepped";
    EXPECT_GE(held.landings, 8) << "tread by tread";
    EXPECT_EQ(held.changesOfFoot, held.landings - 1) << "one foot at a time, left and right in turn";
    for (int p : held.past) {
        EXPECT_GE(p, 1);
        EXPECT_LE(p, 1) << "down, one tread a step: never two at once (G346: the trailing leg folded on the tread)";
    }
    EXPECT_LT(held.worstInside, 0.015f) << "no sole into a riser; worst at " << held.worstAt;
    EXPECT_GT(held.fastestHeld, 0.0f);
    EXPECT_LE(held.fastestHeld, kDepth * StairGait::Settings{}.maxCadenceDown + 1e-3f) << "held to the gait's pace";
    EXPECT_FALSE(held.activeAtEnd) << "on the floor at the foot the clip has the feet again";
    const Walk sprint = walk(3.0f, 1.0f, 6.0f, 2.0f, runUp);
    EXPECT_FALSE(sprint.wasActive) << "faster than downHold: still a jog";
}

// 2026-11-29 (Kees on the web demo: "when he does a step, he clips through the steps"): the starter game's stairs, 25 cm
// risers, 40 cm treads, eight of them. The ground ahead is sampled to lookAhead, and the last tread it reached, cut off
// there, was read as the flight's depth: the pace limit came out at 1.3 m/s, a walk up at 1.6 was taken for a jog and the
// gait never came on (the clip's feet 24 cm into the steps). Walked, run and sprinted up, it is on, tread by tread.
TEST(StairGait, TheStarterStairsAreWalkedTreadByTreadAtEveryPace) {
    const Flight starter(-1.8f, 0.4f, 0.25f, 8);
    for (const float speed : { 1.2f, 1.6f, 2.4f }) {
        const Walk w = walk(speed, -1.0f, 5.0f);
        EXPECT_TRUE(w.wasActive) << speed << " m/s: the stair gait comes on";
        EXPECT_GE(w.landings, 4) << speed << " m/s";
        EXPECT_LT(w.worstInside, 0.015f) << speed << " m/s: no sole into a riser";
    }
}

TEST(StairGait, RunUpSkipsTreads) {
    // Shallow treads (28 cm, 17 cm risers): at a run a step covers two.
    const Flight shallow(-12.0f, 0.28f, 0.17f, 12);
    const Walk w = walk(1.7f, -1.0f, 6.0f);
    ASSERT_TRUE(w.wasActive);
    EXPECT_GT(w.stats.skipped, 0) << "at a run a step covers two treads";
    EXPECT_EQ(w.changesOfFoot, w.landings - 1);
    EXPECT_LT(w.worstInside, 0.015f);
}

// 2026-11-30, the stairs proof's run up: walk_demo's 40 cm treads two at a time were 0.8 m lunges, the hips at half of standing
// (StairGait::Settings::maxTwoTreads). On treads that deep a run takes one a step.
TEST(StairGait, RunUpDeepTreadsOneAStep) {
    const Walk w = walk(1.7f, -1.0f, 6.0f);
    ASSERT_TRUE(w.wasActive);
    EXPECT_EQ(w.stats.skipped, 0) << "no two-tread lunges on 40 cm treads";
    EXPECT_GE(w.landings, 8);
    EXPECT_EQ(w.changesOfFoot, w.landings - 1);
    EXPECT_LT(w.worstInside, 0.015f);
}

TEST(StairGait, SlowFeetMeetOnEachTread) {
    const Walk w = walk(0.25f, -1.0f, 20.0f);
    ASSERT_TRUE(w.wasActive);
    EXPECT_GT(w.stats.stepTo, 3) << "slow: the second foot steps up beside the first";
    EXPECT_LT(w.worstInside, 0.015f);
}

TEST(StairGait, OffTheGroundHandsTheFeetBack) {
    StairGait g;
    const StairGait::Ground ground = [](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    glm::vec3 ankles[2] = {glm::vec3(-0.1f, 0.08f, -11.8f), glm::vec3(0.1f, 0.08f, -11.5f)};
    for (int f = 0; f < 60; ++f) g.update(glm::vec3(0.0f, 0.0f, -11.7f), glm::vec3(0, 0, -0.9f), glm::vec3(0, 0, -1), ankles, true, ground, 1.0f / 60.0f);
    ASSERT_GT(g.weight(), 0.5f);
    g.update(glm::vec3(0.0f, 0.3f, -11.7f), glm::vec3(0, 2, -0.9f), glm::vec3(0, 0, -1), ankles, false, ground, 1.0f / 60.0f);
    EXPECT_EQ(g.weight(), 0.0f) << "a jump hands the feet to the clip at once";
}

// A single slab (a lip 15 cm high, one tread deep, up and straight down again) is no flight of stairs, and standing
// still next to it does not hold the gait on (KD: the hips stayed down by up to 20 cm).
TEST(StairGait, ASlabLipIsNotAFlight) {
    StairGait g;
    auto& s = g.settings();
    s.ankleHeight = 0.08f;
    s.legLength = 0.88f;
    s.hipHeight = 0.95f;
    const auto lip = [](float z) { return (z < -12.0f && z > -12.4f) ? 0.15f : 0.0f; };
    const StairGait::Ground ground = [&](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = lip(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    glm::vec3 ankles[2] = {glm::vec3(-0.1f, 0.08f, -10.0f), glm::vec3(0.1f, 0.08f, -10.3f)};
    float z = -10.0f;
    bool everActive = false;
    for (int f = 0; f < 60 * 8; ++f) {
        z -= 0.9f / 60.0f;
        const float ph = z / 0.9f * 6.2831853f;
        for (int i = 0; i < 2; ++i) {
            const float zz = z - 0.35f * std::sin(ph + float(i) * 3.14159265f);
            ankles[i] = glm::vec3(i ? 0.1f : -0.1f, lip(zz) + 0.08f, zz);
        }
        g.update(glm::vec3(0.0f, lip(z), z), glm::vec3(0, 0, -0.9f), glm::vec3(0, 0, -1), ankles, true, ground, 1.0f / 60.0f);
        everActive = everActive || g.active();
    }
    EXPECT_FALSE(everActive) << "up and down over one slab is not two risers in a row";
}

TEST(StairGait, StandingStillEndsTheGait) {
    StairGait g;
    auto& s = g.settings();
    s.ankleHeight = 0.08f;
    s.legLength = 0.88f;
    s.hipHeight = 0.95f;
    const StairGait::Ground ground = [](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    glm::vec3 ankles[2] = {glm::vec3(-0.1f, 0.08f, -11.8f), glm::vec3(0.1f, 0.08f, -11.5f)};
    // Standing a step before the first riser: the gait may take hold, but not stay.
    for (int f = 0; f < 60 * 4; ++f) {
        if (g.active()) {
            ankles[0] = g.foot(0).at;
            ankles[1] = g.foot(1).at;
        }
        g.update(glm::vec3(0.0f, 0.0f, -11.7f), glm::vec3(0, 0, 0), glm::vec3(0, 0, -1), ankles, true, ground, 1.0f / 60.0f);
    }
    ASSERT_LT(std::abs(g.foot(0).floor - g.foot(1).floor), 0.05f) << "the test stands on one floor";
    EXPECT_FALSE(g.active()) << "standing still on one floor ends the stair gait";
}

// Setting off up the flight from standing at its foot facing away (G272, stairs proof n105: falls at 11.75 s, 26.88 s and
// 63.12 s): the walk is past every slow-start rule by the gait's first frame, and the feet still stand set for the other way.
// The gait must not take them crossed against the way it walks (it held the right foot left of the left one while the body
// turned over it, 4-17 cm, and the body fell); it comes on once they stand the right way round.
TEST(StairGait, SettingOffTurnedAboutNeverTakesCrossedFeet) {
    StairGait g;
    auto& s = g.settings();
    s.ankleHeight = 0.08f;
    s.legLength = 0.88f;
    s.hipHeight = 0.95f;
    s.halfWidth = 0.1f;
    const StairGait::Ground ground = [](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    // Facing +z (down the way): its right is -x. The flight goes up -z.
    glm::vec3 ankles[2] = {glm::vec3(0.1f, 0.08f, -11.7f), glm::vec3(-0.1f, 0.08f, -11.7f)};
    const float dt = 1.0f / 60.0f;
    float z = -11.7f;
    int crossedTaken = 0, activeFrames = 0;
    // Stood a second first (the proof's "stand at the bottom"): the gait lets go of standing feet.
    for (int f = 0; f < 60; ++f) {
        g.update(glm::vec3(0.0f, 0.0f, z), glm::vec3(0.0f), glm::vec3(0, 0, 1), ankles, true, ground, dt);
        if (g.active()) {
            ankles[0] = g.foot(0).at;
            ankles[1] = g.foot(1).at;
        }
    }
    ASSERT_FALSE(g.active()) << "standing, the gait has let go";
    for (int f = 0; f < 60; ++f) {
        const float speed = std::min(1.45f, 0.25f + 0.25f * float(f)); // 0.76 m/s by the third frame, as in the proof
        z -= speed * dt;
        // The body turns about over 0.3 s; the feet (not modelled here) stand where they are until the gait takes them.
        const float a = std::min(1.0f, float(f) / 18.0f) * 3.14159265f;
        const glm::vec3 facing(std::sin(a), 0.0f, std::cos(a));
        g.update(glm::vec3(0.0f, heightAt(z), z), glm::vec3(0.0f, 0.0f, -speed), facing, ankles, true, ground, dt);
        if (!g.active()) continue;
        ++activeFrames;
        // Taken this frame (planted where they stood): the right foot must be on the right of the way up (+x).
        if (g.foot(1).at.x - g.foot(0).at.x < 0.0f) ++crossedTaken;
        ankles[0] = g.foot(0).at;
        ankles[1] = g.foot(1).at;
    }
    EXPECT_EQ(crossedTaken, 0) << "frames the gait held the feet crossed against the way up (of " << activeFrames << " active)";
    // Stood the right way round, it does start.
    StairGait h;
    h.settings() = s;
    glm::vec3 right[2] = {glm::vec3(-0.1f, 0.08f, -11.7f), glm::vec3(0.1f, 0.08f, -11.7f)};
    bool started = false;
    z = -11.7f;
    for (int f = 0; f < 60 && !started; ++f) {
        z -= 1.45f * dt;
        h.update(glm::vec3(0.0f, heightAt(z), z), glm::vec3(0.0f, 0.0f, -1.45f), glm::vec3(0, 0, -1), right, true, ground, dt);
        started = h.active();
    }
    EXPECT_TRUE(started) << "set off facing the flight with the feet the right way round, the gait comes on";
}

// G172 r2 (stairs proof c53eef97d, the quick turns, f2620/f2789/f3205): walking up the flight and turned about into a walk
// down, which is a jog down (the clip's legs), the gait let go and eased its weight out at blendOut, holding the walk up's feet
// at 0.6-0.9 for 10 frames while the body turned over them: toes 7-15 cm in the risers, the feet crossed and the body fell.
// Let go after a turn about, it goes as fast as when the body turns over its feet.
TEST(StairGait, TurnedAboutIntoAJogDownLetsTheFeetGoAtOnce) {
    StairGait g;
    auto& s = g.settings();
    s.ankleHeight = 0.08f;
    s.legLength = 0.88f;
    s.hipHeight = 0.95f;
    s.halfWidth = 0.1f;
    s.toeFront = 0.18f;
    const StairGait::Ground ground = [](const glm::vec3& top, float len, glm::vec3& hit) {
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    // Up the flight (-z) at the proof's 1.5 m/s, facing it: its right is +x.
    float z = kZ0 + 1.5f;
    glm::vec3 ankles[2] = {glm::vec3(-0.1f, 0.08f, z), glm::vec3(0.1f, 0.08f, z + 0.3f)};
    const float dt = 1.0f / 60.0f;
    int f = 0;
    for (; f < 600 && z > kZ0 - 4.5f * kDepth; ++f) {
        z -= 1.5f * dt;
        g.setIntent(glm::vec3(0.0f, 0.0f, -1.5f));
        g.update(glm::vec3(0.0f, heightAt(z), z), glm::vec3(0.0f, 0.0f, -1.5f), glm::vec3(0, 0, -1), ankles, true, ground, dt);
        if (g.active()) {
            ankles[0] = g.foot(0).at;
            ankles[1] = g.foot(1).at;
        } else { // the clip's walk before the flight, as walk() has it (a step every 0.45 m)
            const float ph = -z / 0.9f * 6.2831853f;
            for (int i = 0; i < 2; ++i) {
                const float zz = z - 0.35f * std::sin(ph + float(i) * 3.14159265f);
                ankles[i] = glm::vec3(i ? 0.1f : -0.1f, heightAt(zz) + 0.08f + std::max(0.0f, 0.1f * std::cos(ph + float(i) * 3.14159265f)), zz);
            }
        }
    }
    ASSERT_TRUE(g.active()) << "walking up the flight, the gait carries the feet";
    ASSERT_GT(g.weight(), 0.9f);
    // Turned about into a walk down at 1.1 m/s (the proof's walk: faster than the gait's 1.0 m/s down 0.4 m treads, so a jog),
    // the body turning over 0.3 s as the walk down begins.
    int letGoAt = -1, goneAt = -1;
    for (int k = 0; k < 90; ++k) {
        const float a = std::min(1.0f, float(k) / 18.0f) * 3.14159265f;
        const glm::vec3 facing(std::sin(a), 0.0f, -std::cos(a));
        z += 1.1f * dt;
        g.setIntent(glm::vec3(0.0f, 0.0f, 1.1f));
        g.update(glm::vec3(0.0f, heightAt(z), z), glm::vec3(0.0f, 0.0f, 1.1f), facing, ankles, true, ground, dt);
        if (g.active()) {
            ankles[0] = g.foot(0).at;
            ankles[1] = g.foot(1).at;
        } else if (letGoAt < 0) {
            letGoAt = k;
        }
        if (letGoAt >= 0 && goneAt < 0 && g.weight() < 0.1f) goneAt = k;
    }
    ASSERT_GE(letGoAt, 0) << "the walk down at a jog's pace is the clip's legs";
    ASSERT_GE(goneAt, 0) << "the gait's weight never went";
    // blendOut (3/s) took 45 frames from 0.95 to 0.1; the turned-over rate (20/s) about 7.
    EXPECT_LE(goneAt - letGoAt, 12) << "frames from letting go until the clip has the feet (let go " << letGoAt << " frames into the turn)";
}

// CB 2026-11-26: off the stairs on flat ground the profile takes every coarseEvery-th ray only
// (37 of 181); coming up to the stairs it sees them and takes every ray, and the gait starts as before.
TEST(StairGait, FlatGroundTakesFewRays) {
    StairGait g;
    int rays = 0;
    const StairGait::Ground ground = [&rays](const glm::vec3& top, float len, glm::vec3& hit) {
        ++rays;
        const float h = heightAt(top.z);
        if (h > top.y || h < top.y - len) return false;
        hit = glm::vec3(top.x, h, top.z);
        return true;
    };
    glm::vec3 ankles[2] = {glm::vec3(-0.1f, 0.08f, -2.0f), glm::vec3(0.1f, 0.08f, -2.3f)};
    g.update(glm::vec3(0.0f, 0.0f, -2.0f), glm::vec3(0, 0, -0.9f), glm::vec3(0, 0, -1), ankles, true, ground, 1.0f / 60.0f);
    EXPECT_TRUE(g.coarseProfile());
    EXPECT_LE(rays, 40) << "flat: the coarse rays only";
    ASSERT_EQ(g.treads().size(), 1u);
    EXPECT_FALSE(g.active());
    rays = 0;
    ankles[0].z = ankles[1].z = -11.0f;
    g.update(glm::vec3(0.0f, 0.0f, -11.0f), glm::vec3(0, 0, -0.9f), glm::vec3(0, 0, -1), ankles, true, ground, 1.0f / 60.0f);
    EXPECT_FALSE(g.coarseProfile());
    EXPECT_GT(rays, 150) << "stairs ahead: every ray";
    EXPECT_GT(g.treads().size(), 3u);
    EXPECT_TRUE(g.active()) << "the gait starts on the stairs ahead";
}

} // namespace
