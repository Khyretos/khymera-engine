// Task 196: hit reactions on a powered ragdoll (kke/PoweredRagdoll.h), muscle tone and its tuning
// file (kke/ScriptRagdoll.h), and strike surfaces (Weapon::strike, kke::strikeWideAxis,
// Combatant::setStrikeScale).
//
// Kees 2026-11-15: a thigh hit moves the thigh, an upper-body hit makes the legs step, a blow
// stronger than balance and bracing can take drops the body loose, a braced block leans in and
// slides back; limp bodies keep muscle tone (knees ~12, elbows ~15 degrees bent, fingers curled);
// every weapon strikes with its edge, face or point and a flat lands softer.
#include "kke/Combat.h"
#include "kke/ModelAsset.h"
#include "kke/Moveset.h"
#include "kke/PoweredRagdoll.h"
#include "kke/Ragdoll.h"
#include "kke/ScriptCombat.h"
#include "kke/ScriptRagdoll.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using kke::HitReaction;
using kke::PoweredRagdoll;

// Pelvis, torso and one leg (thigh, calf with a knee hinge): enough for the rules and the states.
kke::RagdollDesc smallBody() {
    kke::RagdollDesc d;
    auto body = [](const char* n, glm::vec3 p, float mass) {
        kke::RagdollBody b;
        b.name = n;
        b.transform = glm::translate(glm::mat4(1.0f), p);
        b.halfExtents = glm::vec3(0.1f, 0.2f, 0.1f);
        b.mass = mass;
        return b;
    };
    d.bodies = { body("pelvis", { 0, 1.0f, 0 }, 12), body("torso", { 0, 1.4f, 0 }, 25), body("thigh_l", { 0.1f, 0.7f, 0 }, 8),
                 body("calf_l", { 0.1f, 0.3f, 0 }, 4) };
    kke::RagdollJoint spine, hip, knee;
    spine.name = "spine";
    spine.bodyA = 0;
    spine.bodyB = 1;
    hip.name = "hip_l";
    hip.bodyA = 0;
    hip.bodyB = 2;
    knee.name = "knee_l";
    knee.bodyA = 2;
    knee.bodyB = 3;
    knee.hinge = true;
    knee.straightDegrees = -5.0f; // built 5 degrees bent
    knee.hingeMinDegrees = -8.0f;
    knee.hingeMaxDegrees = 135.0f;
    knee.restDegrees = 12.0f;
    d.joints = { spine, hip, knee };
    return d;
}

std::vector<glm::mat4> transforms(const kke::RagdollDesc& d) {
    std::vector<glm::mat4> t;
    t.reserve(d.bodies.size());
    for (const auto& b : d.bodies) t.push_back(b.transform);
    return t;
}

PoweredRagdoll standing(const kke::RagdollDesc& d) {
    PoweredRagdoll r(d);
    r.setRoot(glm::vec3(0.0f), glm::vec3(0, 0, 1));
    r.plantFeet(glm::vec3(0.1f, 0.08f, 0), glm::vec3(-0.1f, 0.08f, 0));
    return r;
}

} // namespace

TEST(PoweredRagdoll, TheHitRulesAreNumbers) {
    kke::PoweredRagdollSettings s; // absorb 4.5, flinch under 40% of it, a brace takes 2.6 more
    EXPECT_EQ(kke::hitReaction(1.0f, 1.0f, 0.0f, false, s), HitReaction::Flinch);
    EXPECT_EQ(kke::hitReaction(3.0f, 1.0f, 0.0f, false, s), HitReaction::Stagger);
    EXPECT_EQ(kke::hitReaction(5.0f, 1.0f, 0.0f, false, s), HitReaction::Fall);
    // The same blow on a body already off balance drops it.
    EXPECT_EQ(kke::hitReaction(3.0f, 0.5f, 0.0f, false, s), HitReaction::Fall);
    // Braced it takes more, and leans in instead of stepping.
    EXPECT_EQ(kke::hitReaction(5.0f, 1.0f, 1.0f, false, s), HitReaction::Braced);
    EXPECT_EQ(kke::hitReaction(8.0f, 1.0f, 1.0f, false, s), HitReaction::Fall); // a hammer through the guard
    // The combat says knocked down: down, whatever the push.
    EXPECT_EQ(kke::hitReaction(0.5f, 1.0f, 1.0f, true, s), HitReaction::Fall);
    EXPECT_EQ(kke::hitReaction(0.0f, 1.0f, 0.0f, false, s), HitReaction::None);
}

TEST(PoweredRagdoll, ACapturePointLiesWhereThePushCarriesTheBody) {
    const glm::vec3 cp = kke::capturePoint(glm::vec3(0.0f), glm::vec3(1.0f, -3.0f, 0.0f), 0.95f);
    EXPECT_NEAR(cp.x, std::sqrt(0.95f / 9.81f), 1e-4f); // x = v sqrt(h/g); the fall speed doesn't count
    EXPECT_FLOAT_EQ(cp.y, 0.0f);
    EXPECT_FLOAT_EQ(cp.z, 0.0f);
}

TEST(PoweredRagdoll, AThighHitMovesTheThighNotTheBody) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    const HitReaction h = r.hit(2, glm::vec3(0, 0, 1.2f), 0.0f, false);
    EXPECT_EQ(h, HitReaction::Flinch);
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Reacting);
    // Only the thigh is pushed; the hip and knee give, the spine far less.
    ASSERT_EQ(r.pushes().size(), 4u);
    EXPECT_GT(glm::length(r.pushes()[2]), 1.0f);
    EXPECT_FLOAT_EQ(glm::length(r.pushes()[0]), 0.0f);
    EXPECT_FLOAT_EQ(glm::length(r.pushes()[1]), 0.0f);
    EXPECT_LT(r.jointStrength(1), 1.0f);
    EXPECT_LT(r.jointStrength(1), r.jointStrength(0) + 1e-6f);
    // Standing where the clip wants it, it recovers and hands back to the clip.
    const auto bodies = transforms(d);
    for (int f = 0; f < 300 && r.physical(); ++f) r.update(1.0f / 60.0f, bodies, bodies);
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Animated);
    EXPECT_EQ(r.stepsTaken(), 0);
}

TEST(PoweredRagdoll, AnUpperBodyHitMakesTheLegsStep) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    EXPECT_EQ(r.hit(1, glm::vec3(0, 0, -3.0f), 0.0f, false), HitReaction::Stagger);
    EXPECT_GT(glm::length(r.pushes()[0]), 0.5f); // the pelvis is moved too
    // The physics would carry the pelvis back at ~0.8 m/s: the capture point leaves the feet.
    auto bodies = transforms(d);
    int stepped = -1;
    for (int f = 1; f <= 30; ++f) {
        for (auto& b : bodies) b[3].z -= 0.8f / 60.0f;
        r.update(1.0f / 60.0f, bodies, transforms(d));
        if (r.steppingLeg() >= 0 && stepped < 0) stepped = f;
    }
    ASSERT_GE(stepped, 0) << "no step";
    EXPECT_LT(r.root().z, -0.05f); // the root followed the step backward
    EXPECT_LE(glm::length(r.root()), r.settings().maxStep + 1e-3f);
}

TEST(PoweredRagdoll, ABracedBlockLeansInAndSlidesBack) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    // The attacker in front (+z), the blow pushing back (-z).
    EXPECT_EQ(r.hit(1, glm::vec3(0, 0, -4.0f), 1.0f, false, glm::vec3(0, 0, 1)), HitReaction::Braced);
    EXPECT_GT(r.braceLeanDegrees(), 5.0f);
    const auto bodies = transforms(d);
    for (int f = 0; f < 20; ++f) r.update(1.0f / 60.0f, bodies, bodies);
    EXPECT_LT(r.root().z, -0.1f);   // slid back
    EXPECT_GT(r.root().z, -0.45f);  // a little
    // The lean turns the torso target toward the attacker (+z) about the pelvis.
    const kke::RagdollDrive dr = r.drive();
    EXPECT_GT(dr.targets[1][3].z, 0.0f);
    EXPECT_EQ(r.stepsTaken(), 0);
}

// Task 176 (Kees: "if you hit somebody from the side, but they have the shield on that side, it should react to that shield"): a guard
// meets the blows that come at it and nothing from behind it.
TEST(PoweredRagdoll, TheShieldSideTakesTheBlowAndTheOtherSideDoesNot) {
    const kke::RagdollDesc d = smallBody();
    const glm::vec3 guard(1, 0, 0); // the shield on the +x side
    {
        PoweredRagdoll r = standing(d);
        EXPECT_EQ(r.hit(1, glm::vec3(-4.0f, 0, 0), 1.0f, false, glm::vec3(1, 0, 0), guard), HitReaction::Braced) << "from the shield side";
    }
    {
        PoweredRagdoll r = standing(d);
        EXPECT_EQ(r.hit(1, glm::vec3(4.0f, 0, 0), 1.0f, false, glm::vec3(-1, 0, 0), guard), HitReaction::Stagger) << "from the other side: no guard, a stagger";
    }
    {
        // Harder than the body takes alone (4.5) but within what the guard adds (7.1): the shield side holds, the other side falls.
        PoweredRagdoll r = standing(d);
        EXPECT_EQ(r.hit(1, glm::vec3(-6.0f, 0, 0), 1.0f, false, glm::vec3(1, 0, 0), guard), HitReaction::Braced);
        PoweredRagdoll q = standing(d);
        EXPECT_EQ(q.hit(1, glm::vec3(6.0f, 0, 0), 1.0f, false, glm::vec3(-1, 0, 0), guard), HitReaction::Fall);
    }
    {
        // Without a guard facing the guard covers every side, as before.
        PoweredRagdoll r = standing(d);
        EXPECT_EQ(r.hit(1, glm::vec3(4.0f, 0, 0), 1.0f, false, glm::vec3(-1, 0, 0)), HitReaction::Braced);
    }
    {
        // Between: 90 degrees off the facing is inside braceArc (70) + fade (40), a part of the guard.
        PoweredRagdoll r = standing(d);
        const HitReaction h = r.hit(1, glm::vec3(0, 0, -4.0f), 1.0f, false, glm::vec3(0, 0, 1), guard);
        EXPECT_TRUE(h == HitReaction::Braced || h == HitReaction::Stagger);
    }
}

// Task 176: knocked into a wall: the step or slide stops short, the wall takes the rest as extra stagger and damage, and a hard enough hit
// falls.
TEST(PoweredRagdoll, ABodyKnockedIntoAWallStopsShortHurtsAndFallsWhenHard) {
    const kke::RagdollDesc d = smallBody();
    const auto bodies = transforms(d);
    const auto wallAt = [](float dist) { return [dist](const glm::vec3&, const glm::vec3& dir) { return dir.z < -0.5f ? dist : -1.0f; }; };
    // The same blow with no wall, and with one 0.3 m behind.
    PoweredRagdoll free = standing(d);
    free.hit(1, glm::vec3(0, 0, -4.0f), 0.0f, false, glm::vec3(0, 0, 1));
    PoweredRagdoll walled = standing(d);
    walled.setWallQuery(wallAt(0.3f));
    walled.hit(1, glm::vec3(0, 0, -4.0f), 0.0f, false, glm::vec3(0, 0, 1));
    EXPECT_EQ(free.wallImpact(), 0.0f);
    EXPECT_GT(walled.wallImpact(), 2.0f);
    EXPECT_GT(walled.wallDamage(), 5.0f);
    EXPECT_LT(walled.balance(), free.balance()) << "the wall costs balance";
    for (int f = 0; f < 90; ++f) {
        free.update(1.0f / 60.0f, bodies, bodies);
        walled.update(1.0f / 60.0f, bodies, bodies);
    }
    EXPECT_GT(walled.root().z, free.root().z - 1e-3f) << "it did not go as far back";
    EXPECT_GT(walled.root().z, -0.3f) << "and not into the wall";
    // A wall right behind and a blow just under what the body takes: the wall drops it.
    PoweredRagdoll hard = standing(d);
    hard.setWallQuery(wallAt(0.05f));
    EXPECT_EQ(hard.hit(1, glm::vec3(0, 0, -4.4f), 0.0f, false, glm::vec3(0, 0, 1)), HitReaction::Fall);
    EXPECT_EQ(hard.fallCause(), kke::FallCause::Wall);
    // A wall out of reach, or behind the other way, changes nothing.
    PoweredRagdoll far = standing(d);
    far.setWallQuery(wallAt(2.0f));
    far.hit(1, glm::vec3(0, 0, -4.0f), 0.0f, false, glm::vec3(0, 0, 1));
    EXPECT_EQ(far.wallImpact(), 0.0f);
}

TEST(PoweredRagdoll, LimpKeepsMuscleToneTowardItsRest) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    EXPECT_EQ(r.hit(1, glm::vec3(0, 0, -9.0f), 0.0f, false), HitReaction::Fall);
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Limp);
    // The whole body is sent, mostly flat.
    for (const glm::vec3& p : r.pushes()) EXPECT_GT(std::abs(p.z), 0.2f);
    const kke::RagdollDrive dr = r.drive();
    ASSERT_EQ(dr.relaxed.size(), 3u);
    for (size_t j = 0; j < 3; ++j) {
        EXPECT_EQ(dr.relaxed[j], 1);
        EXPECT_NEAR(dr.jointStrength[j], r.settings().tone, 1e-6f); // never slack, never stiff
        EXPECT_GT(dr.jointStrength[j], 0.0f);
    }
    // The knee springs to 12 degrees bent from straight (built 5 bent: angle -5 + 12 = 7).
    EXPECT_NEAR(dr.restAngle[2], 7.0f, 1e-4f);
    EXPECT_FLOAT_EQ(dr.assist, 0.0f);
}

TEST(PoweredRagdoll, AFallenBodyGetsUpByItself) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    r.goLimp();
    // Lying on its back: everything at floor height, the torso beside the pelvis, its front up.
    std::vector<glm::mat4> lying = transforms(d);
    for (size_t b = 0; b < lying.size(); ++b) {
        glm::mat4 m = glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(1, 0, 0));
        m[3] = glm::vec4(0.0f, 0.12f, 1.0f - d.bodies[b].transform[3].y, 1.0f);
        lying[b] = m;
    }
    const auto standingTargets = transforms(d);
    int frames = 0;
    bool rose = false;
    while (r.physical() && frames < 600) {
        r.update(1.0f / 60.0f, lying, standingTargets);
        rose = rose || r.state() == PoweredRagdoll::State::Rising;
        if (r.state() == PoweredRagdoll::State::Rising) {
            // The muscles come back from tone; the pelvis and chest are lifted, the feet (calves) held where the sit-up put them.
            const kke::RagdollDrive dr = r.drive();
            EXPECT_GE(dr.assistBodies.size(), 2u);
            EXPECT_TRUE(dr.relaxed.empty());
        }
        ++frames;
    }
    EXPECT_TRUE(rose);
    EXPECT_TRUE(r.faceUp());
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Animated);
    // Lying still 1.1 s, 1.4 s up, 0.25 s back to the clip: about 2.75 s.
    EXPECT_LT(frames, 200);
    // It stands where it lay (under the pelvis: this small body has no named legs, so no sit-up), facing its feet (+z: it sat up toward them).
    EXPECT_NEAR(r.root().z, 0.0f, 1e-3f);
    EXPECT_GT(r.facing().z, 0.9f);
}

// Ragdoll demo (task 219): a body that fell down a flight of stairs stood up at the height of the top step,
// in the air, because the root kept the height it was placed at. It stands on the floor under it now.
TEST(PoweredRagdoll, GettingUpStandsOnTheFloorUnderTheBodyNotTheOneItFellFrom) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    const float top = r.root().y;
    r.setFloorQuery([](const glm::vec3&) { return -1.8f; }); // the foot of the stairs, 1.8 m under the top
    r.goLimp();
    const auto t = transforms(d);
    for (int f = 0; f < 200 && r.state() != PoweredRagdoll::State::Rising; ++f) r.update(1.0f / 60.0f, t, t);
    ASSERT_EQ(r.state(), PoweredRagdoll::State::Rising);
    EXPECT_NEAR(r.root().y, -1.8f, 1e-4f);
    EXPECT_LT(r.root().y, top - 1.0f);
}

TEST(PoweredRagdoll, AHitWhileGettingUpPutsItBackDown) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    r.goLimp();
    const auto t = transforms(d);
    for (int f = 0; f < 80 && r.state() != PoweredRagdoll::State::Rising; ++f) r.update(1.0f / 60.0f, t, t);
    ASSERT_EQ(r.state(), PoweredRagdoll::State::Rising);
    EXPECT_EQ(r.hit(1, glm::vec3(0.5f, 0, 0), 0.0f, false), HitReaction::Fall);
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Limp);
}

// Task 196b (the 196 PC run): after a light hit the partner leaned back ~40 degrees, stiff, for
// seconds, so the next swings passed over it. A reaction has a time now.
namespace {
std::vector<glm::mat4> leaningBack(const kke::RagdollDesc& d, float degrees) {
    std::vector<glm::mat4> t = transforms(d);
    const glm::vec3 pelvis(t[0][3]);
    const float a = glm::radians(degrees);
    t[1][3] = glm::vec4(pelvis + glm::vec3(0.0f, 0.4f * std::cos(a), -0.4f * std::sin(a)), 1.0f);
    return t;
}
} // namespace

TEST(PoweredRagdoll, AFlinchIsBackWithItsClipWithinHalfASecond) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    ASSERT_EQ(r.hit(1, glm::vec3(0, 0, -1.2f), 0.0f, false, glm::vec3(0, 0, 1)), HitReaction::Flinch);
    // The physics holds the torso 40 degrees back (past calmTilt, short of fallTilt): before 196b
    // it stayed Reacting for as long as that lasted.
    const auto leaning = leaningBack(d, 40.0f);
    const auto targets = transforms(d);
    float settledAt = -1.0f, t = 0.0f;
    for (int f = 0; f < 120 && r.physical(); ++f) {
        r.update(1.0f / 60.0f, leaning, targets);
        t += 1.0f / 60.0f;
        if (settledAt < 0.0f && r.state() == PoweredRagdoll::State::Settling) settledAt = t;
    }
    ASSERT_GT(settledAt, 0.0f) << "it never handed back to the clip";
    // The step back (a body hit) and the give included: back within the reaction time and a step.
    EXPECT_LE(settledAt, r.settings().reactSeconds + r.settings().stepTime + 0.05f);
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Animated);
    EXPECT_EQ(r.falls(), 0);
}

TEST(PoweredRagdoll, TheChestIsPulledBackAfterTheFirstGive) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    r.hit(1, glm::vec3(0, 0, -1.2f), 0.0f, false);
    const auto t = transforms(d);
    // Right after the blow only the pelvis is held: the torso gives.
    EXPECT_EQ(r.drive().assistBodies.size(), 1u);
    for (int f = 0; f < 18; ++f) r.update(1.0f / 60.0f, t, t); // 0.3 s
    ASSERT_EQ(r.state(), PoweredRagdoll::State::Reacting);
    const kke::RagdollDrive dr = r.drive();
    EXPECT_EQ(dr.assistBodies.size(), 2u);
    EXPECT_GT(dr.assist, 0.3f);
}

TEST(PoweredRagdoll, ALeanPastFallTiltFallsAndSaysWhy) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    r.hit(1, glm::vec3(0, 0, -1.2f), 0.0f, false);
    EXPECT_EQ(r.fallCause(), kke::FallCause::None);
    r.update(1.0f / 60.0f, leaningBack(d, 65.0f), transforms(d));
    EXPECT_EQ(r.state(), PoweredRagdoll::State::Limp);
    EXPECT_EQ(r.fallCause(), kke::FallCause::Tilt);
    EXPECT_EQ(r.falls(), 1);
    EXPECT_STREQ(kke::toString(kke::FallCause::Tilt), "leaned too far");
    // A blow past what it takes says "hit"; the combat's knockdown says so.
    PoweredRagdoll k = standing(d);
    k.hit(1, glm::vec3(0, 0, -1.0f), 0.0f, true);
    EXPECT_EQ(k.fallCause(), kke::FallCause::Forced);
}

TEST(PoweredRagdoll, ABodyHitStepsBackWithTheStanceLegPlanted) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d);
    const glm::vec3 left = r.footTarget(0), right = r.footTarget(1);
    ASSERT_EQ(r.hit(1, glm::vec3(0, 0, -1.2f), 0.0f, false), HitReaction::Flinch);
    const int leg = r.steppingLeg();
    ASSERT_GE(leg, 0) << "a chest hit steps back";
    const glm::vec3 stance = leg == 0 ? right : left;
    const auto t = transforms(d);
    for (int f = 0; f < 20; ++f) r.update(1.0f / 60.0f, t, t);
    EXPECT_LT(r.footTarget(leg).z, -0.1f);                       // back, away from the blow
    EXPECT_LT(r.footTarget(leg).z, -0.1f + 1e-6f);
    EXPECT_LT(glm::length(r.footTarget(1 - leg) - stance), 1e-5f); // the other foot never moved
    // A limb hit (the thigh) doesn't step.
    PoweredRagdoll q = standing(d);
    q.hit(2, glm::vec3(0, 0, -1.2f), 0.0f, false);
    EXPECT_LT(q.steppingLeg(), 0);
}

TEST(PoweredRagdoll, AHitBodyTurnsBackTowardItsAttacker) {
    const kke::RagdollDesc d = smallBody();
    PoweredRagdoll r = standing(d); // facing +z
    // The attacker stands at +x: it hits from there.
    r.hit(2, glm::vec3(-1.0f, 0, 0), 0.0f, false, glm::vec3(2.0f, 0, 0));
    const auto t = transforms(d);
    for (int f = 0; f < 30; ++f) r.update(1.0f / 60.0f, t, t); // 0.5 s at 240 degrees a second
    EXPECT_GT(r.facing().x, 0.95f);
}

TEST(RagdollTuning, AFileTunesEveryJointInAPersonsRange) {
    nlohmann::json j = nlohmann::json::parse(R"({
        "tone": 0.1, "fingerCurl": 0.5, "absorb": 6,
        "joints": { "knee": { "rest": 20, "min": -30, "max": 200, "tone": 0.2 }, "knee_l": { "rest": 10 },
                    "spine": { "swing": 40, "twist": 500, "stiffness": 2 } } })");
    kke::RagdollTuning t;
    std::string err;
    ASSERT_TRUE(kke::parseRagdollTuning(j, t, &err)) << err;
    EXPECT_FLOAT_EQ(t.settings.tone, 0.1f);
    EXPECT_FLOAT_EQ(t.settings.fingerCurl, 0.5f);
    EXPECT_FLOAT_EQ(t.settings.absorb, 6.0f);
    kke::RagdollDesc d = smallBody();
    kke::RagdollJoint kneeR = d.joints[2];
    kneeR.name = "knee_r";
    d.joints.push_back(kneeR);
    kke::applyRagdollTuning(d, t);
    const kke::RagdollJoint& kl = *d.findJoint("knee_l");
    const kke::RagdollJoint& kr = *d.findJoint("knee_r");
    EXPECT_FLOAT_EQ(kl.restDegrees, 10.0f); // its own entry
    EXPECT_FLOAT_EQ(kr.restDegrees, 20.0f); // the pair's ("knee")
    EXPECT_FLOAT_EQ(kr.tone, 0.2f);
    // Ranges from straight, held to a person's: 15 past straight at most, 170 bent at most.
    EXPECT_FLOAT_EQ(kr.hingeMinDegrees, -5.0f - 15.0f);
    EXPECT_FLOAT_EQ(kr.hingeMaxDegrees, -5.0f + 170.0f);
    const kke::RagdollJoint& sp = *d.findJoint("spine");
    EXPECT_FLOAT_EQ(sp.swingDegrees, 40.0f);
    EXPECT_FLOAT_EQ(sp.twistDegrees, 170.0f);
    EXPECT_FLOAT_EQ(sp.stiffness, 2.0f);
    // And back: what a desc has, written and read again, gives the same joints.
    const kke::RagdollTuning back = kke::ragdollTuningOf(d, t.settings);
    nlohmann::json out;
    kke::ragdollTuningToJson(back, out);
    kke::RagdollTuning again;
    ASSERT_TRUE(kke::parseRagdollTuning(out, again, &err)) << err;
    kke::RagdollDesc d2 = smallBody();
    d2.joints.push_back(kneeR);
    kke::applyRagdollTuning(d2, again);
    EXPECT_FLOAT_EQ(d2.findJoint("knee_r")->restDegrees, 20.0f);
    EXPECT_FLOAT_EQ(d2.findJoint("knee_r")->hingeMaxDegrees, kr.hingeMaxDegrees);
}

TEST(RagdollTuning, TheShippedFileReadsAndKeepsTheKneesSoft) {
    const fs::path p = fs::path(KKE_SOURCE_DIR) / "assets/ragdoll/humanoid.ragdoll.json";
    kke::RagdollTuning t;
    std::string err;
    ASSERT_TRUE(kke::loadRagdollTuning(p, t, &err)) << err;
    ASSERT_TRUE(t.joints.count("knee"));
    EXPECT_GE(t.joints.at("knee").rest, 10.0f); // Kees: 10-15 degrees, never locked straight
    EXPECT_LE(t.joints.at("knee").rest, 15.0f);
    EXPECT_GT(t.settings.tone, 0.0f);
    EXPECT_GT(t.settings.fingerCurl, 0.0f);
}

TEST(RagdollTuning, AHumanoidRestsWithSoftKneesAndElbows) {
    const fs::path p = fs::path(KKE_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!fs::exists(p)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const kke::ModelData m = kke::loadModel(p.string());
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int parent = m.bones[b].parent;
        world[b] = parent >= 0 ? world[static_cast<size_t>(parent)] * m.bones[b].localRest : m.bones[b].localRest;
    }
    const kke::RagdollDesc d = kke::buildHumanoidRagdoll(m, world, 75.0f);
    ASSERT_FALSE(d.bodies.empty());
    for (const char* n : { "knee_l", "knee_r", "elbow_l", "elbow_r" }) {
        const kke::RagdollJoint* j = d.findJoint(n);
        ASSERT_NE(j, nullptr) << n;
        EXPECT_GE(j->restDegrees, 10.0f) << n;
        EXPECT_LE(j->restDegrees, 15.0f) << n;
        // The rest lies inside the joint's range.
        EXPECT_GT(j->straightDegrees + j->restDegrees, j->hingeMinDegrees) << n;
        EXPECT_LT(j->straightDegrees + j->restDegrees, j->hingeMaxDegrees) << n;
    }
}

// ------------------------------------------------------------------ strike surfaces

namespace {
// A knife standing up in its file: a round 12 cm handle, a flat 20 cm blade 4 cm wide (along x), 3 mm thick.
kke::ModelData knife() {
    kke::ModelData m;
    kke::ModelMesh mesh;
    auto box = [&mesh](glm::vec3 lo, glm::vec3 hi) {
        for (int i = 0; i < 8; ++i) {
            kke::ModelVertex v;
            v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
            mesh.vertices.push_back(v);
        }
    };
    box({ -0.012f, 0.0f, -0.012f }, { 0.012f, 0.12f, 0.012f });
    box({ -0.02f, 0.12f, -0.0015f }, { 0.02f, 0.32f, 0.0015f });
    m.meshes.push_back(std::move(mesh));
    m.boundsMin = glm::vec3(-0.02f, 0.0f, -0.012f);
    m.boundsMax = glm::vec3(0.02f, 0.32f, 0.012f);
    return m;
}
} // namespace

TEST(StrikeSurface, ABladesEdgesPointAcrossItsWidth) {
    kke::WeaponGrip g;
    g.handle = glm::vec3(0, 0.06f, 0);
    g.along = glm::vec3(0, 1, 0);
    g.toTip = 0.26f;
    float flat = 0.0f;
    const glm::vec3 w = kke::strikeWideAxis(knife(), g, 0.3f, 1.0f, &flat);
    EXPECT_GT(std::abs(w.x), 0.99f); // the edges are the blade's width (x), not its flat (z)
    EXPECT_GT(flat, 5.0f);
    // The handle alone is round: nothing to aim.
    kke::strikeWideAxis(knife(), g, 0.0f, 0.2f, &flat);
    EXPECT_LT(flat, kke::kRoundFlatness);
}

TEST(StrikeSurface, WeaponsSayWhatStrikes) {
    kke::Weapon w;
    std::string err;
    ASSERT_TRUE(kke::loadWeapon(R"({ "name": "knife", "length": 0.3,
        "strike": { "kind": "edge", "from": 0.4, "to": 1.0, "sides": 1, "wrongScale": 0.3 },
        "moves": [ { "id": "L1", "input": "light", "opener": true, "clip": "x" }, { "id": "H1", "input": "heavy", "opener": true, "clip": "x" } ] })",
                                w, &err))
        << err;
    EXPECT_EQ(w.strike.kind, kke::StrikeKind::Edge);
    EXPECT_FLOAT_EQ(w.strike.from, 0.4f);
    EXPECT_FALSE(w.strike.bothSides);
    EXPECT_FLOAT_EQ(w.strike.wrongScale, 0.3f);
    kke::Weapon hammer;
    ASSERT_TRUE(kke::loadWeapon(R"({ "name": "hammer", "blunt": true,
        "moves": [ { "id": "L1", "input": "light", "opener": true, "clip": "x" }, { "id": "H1", "input": "heavy", "opener": true, "clip": "x" } ] })",
                                hammer, &err))
        << err;
    EXPECT_EQ(hammer.strike.kind, kke::StrikeKind::Face); // blunt: its face strikes
    kke::Weapon bad;
    EXPECT_FALSE(kke::loadWeapon(R"({ "name": "b", "strike": { "kind": "spoon" }, "moves": [ { "id": "L1", "clip": "x" } ] })", bad, &err));
    // Every shipped weapon says what strikes.
    for (const char* n : { "sword_shield", "greatsword", "dual_blades", "hammer" }) {
        kke::Weapon s;
        ASSERT_TRUE(kke::loadWeaponFile(fs::path(KKE_SOURCE_DIR) / "assets/combat" / (std::string(n) + ".combo.json"), s, &err)) << err;
        EXPECT_EQ(s.strike.kind, std::string(n) == "hammer" ? kke::StrikeKind::Face : kke::StrikeKind::Edge) << n;
    }
}

TEST(StrikeSurface, AFlatLandsSofterThanTheEdge) {
    auto landed = [](float scale) {
        kke::CombatWorld world;
        const kke::CombatantId a = world.add(0, kke::CombatStats{}), b = world.add(1, kke::CombatStats{});
        world.get(a).place(glm::vec3(0, 0, 0), glm::vec3(0, 0, 1));
        world.get(b).place(glm::vec3(0, 0, 1.0f), glm::vec3(0, 0, -1));
        world.get(a).setStrikeScale(scale);
        kke::AttackDesc atk;
        atk.damage = 20.0f;
        world.get(a).attack(atk);
        float dmg = 0.0f, reported = 0.0f;
        for (int f = 0; f < 120; ++f)
            for (const kke::HitEvent& e : world.step(1.0f / 60.0f))
                if (e.attacker == a) {
                    dmg = e.damage;
                    reported = e.strikeScale;
                }
        return std::pair<float, float>(dmg, reported);
    };
    const auto edge = landed(1.0f), flatSide = landed(0.4f);
    ASSERT_GT(edge.first, 0.0f);
    EXPECT_NEAR(flatSide.first, edge.first * 0.4f, 1e-3f);
    EXPECT_FLOAT_EQ(flatSide.second, 0.4f);
}

TEST(StrikeSurface, ADownedFightersWeaponLiesBesideItNotOnItsPoint) {
    // The 202b run: the knocked-down partner's sword stood upright on its point by the body.
    kke::WeaponGrip g;
    g.handle = glm::vec3(0, 0.06f, 0);
    g.along = glm::vec3(0, 1, 0);
    g.toTip = 0.8f;
    g.toEnd = 0.1f;
    // The hand 8 cm above the floor, the blade straight up.
    glm::mat4 held = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f, 0.08f - 0.06f, 0.0f));
    ASSERT_TRUE(kke::layHeldOnFloor(held, g, 0.03f, glm::vec3(1, 0, 0), 1.0f));
    const glm::vec3 p(held * glm::vec4(g.handle, 1.0f));
    const glm::vec3 tip(held * glm::vec4(g.handle + g.along * g.toTip, 1.0f));
    EXPECT_NEAR(p.y, 0.08f, 1e-4f);       // the hand keeps it
    EXPECT_NEAR(tip.y, 0.03f, 1e-3f);     // the tip rests on the floor
    EXPECT_GT(tip.x - p.x, 0.75f);        // lying flat, away from the body (+x)
    // Half eased in: on its way down, not yet there.
    glm::mat4 half = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f, 0.02f, 0.0f));
    kke::layHeldOnFloor(half, g, 0.03f, glm::vec3(1, 0, 0), 0.5f);
    const glm::vec3 tipHalf(half * glm::vec4(g.handle + g.along * g.toTip, 1.0f));
    EXPECT_GT(tipHalf.y, 0.3f);
    EXPECT_LT(tipHalf.y, 0.85f);
}
