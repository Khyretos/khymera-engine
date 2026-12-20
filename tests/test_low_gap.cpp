// Low gaps (khy/LowGap.h, task G120): Kees's head, torso, hips and knee rays read the room of an opening,
// the room picks a duck, a crouch or a crawl whose capsule fits through it, and the procedural duck bends
// the mannequin's back and neck until its head is under the roof without moving its hips or feet.

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/LowGap.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"
#include "khy/SettingRefs.h"

#include <algorithm>
#include <gtest/gtest.h>

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void box(khy::RigidWorld& w, const glm::vec3& centre, const glm::vec3& half) {
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Static;
    d.halfExtents = half;
    d.position = centre;
    w.add(d);
}

// The floor, and a 0.3 m thick wall 0.55 m ahead (+Z) with a 1 m wide hole from the floor up to `top`
// (a C4 hole whose rubble is cleared): two side pieces and the lintel over it.
void holeInAWall(khy::RigidWorld& w, float top) {
    box(w, glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(20.0f, 0.5f, 20.0f));
    box(w, glm::vec3(-2.0f, 1.5f, 0.7f), glm::vec3(1.5f, 1.5f, 0.15f));
    box(w, glm::vec3(2.0f, 1.5f, 0.7f), glm::vec3(1.5f, 1.5f, 0.15f));
    if (top < 3.0f) box(w, glm::vec3(0.0f, 0.5f * (top + 3.0f), 0.7f), glm::vec3(0.5f, 0.5f * (3.0f - top), 0.15f));
    w.step(1.0f / 60.0f);
}

khy::LowGapProbe probeAt(float top, const glm::vec3& feet = glm::vec3(0.0f)) {
    khy::RigidWorld w(single());
    holeInAWall(w, top);
    return khy::probeLowGap(w, feet, glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
}

const khy::ModelData* mannequin() {
    static const khy::ModelData rig = [] {
        const std::filesystem::path f = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return std::filesystem::exists(f) ? khy::loadModel(f.string()) : khy::ModelData{};
    }();
    return rig.bones.empty() ? nullptr : &rig;
}

// The bone by its canonical name (UAL's head is "Head"; findBone alone missed it and the duck test read 0 for the head).
glm::vec3 at(const khy::ModelData& m, const khy::Pose& p, const char* bone) {
    int b = m.findBone(bone);
    for (size_t i = 0; b < 0 && i < m.bones.size(); ++i)
        if (khy::canonicalBoneName(m.bones[i].name) == bone) b = static_cast<int>(i);
    if (b < 0) {
        ADD_FAILURE() << "no bone " << bone;
        return glm::vec3(0.0f);
    }
    return glm::vec3(khy::poseToModel(m, p)[static_cast<size_t>(b)][3]);
}

} // namespace

TEST(LowGap, TheRaysReadTheRoomOfAHoleInAWall) {
    const khy::LowGapSettings s;
    struct Case { float top; khy::LowGapPosture want; bool head, torso, hips; };
    for (const Case c : { Case{ 1.6f, khy::LowGapPosture::Duck, true, false, false },
                          Case{ 1.1f, khy::LowGapPosture::Crouch, true, true, false },
                          Case{ 0.85f, khy::LowGapPosture::Crawl, true, true, true } }) {
        const khy::LowGapProbe p = probeAt(c.top);
        EXPECT_NEAR(p.room, c.top, 0.02f) << "a hole " << c.top << " m high";
        EXPECT_EQ(p.hit[0], c.head) << c.top;
        EXPECT_EQ(p.hit[1], c.torso) << c.top;
        EXPECT_EQ(p.hit[2], c.hips) << c.top;
        EXPECT_FALSE(p.hit[3]) << "the knees go through the hole";
        EXPECT_EQ(khy::choosePosture(p.room, s), c.want) << c.top;
        EXPECT_LE(khy::postureCapsule(khy::choosePosture(p.room, s), p.room, s), p.room - s.margin + 1e-4f) << "the capsule fits through " << c.top;
    }
}

TEST(LowGap, AWallIsNotARoof) {
    // No hole: every forward ray meets the wall, and there is nothing over the way to duck under.
    khy::RigidWorld w(single());
    holeInAWall(w, 0.0f);
    const khy::LowGapProbe p = khy::probeLowGap(w, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    EXPECT_TRUE(p.hit[0] && p.hit[1] && p.hit[2] && p.hit[3]);
    EXPECT_EQ(khy::choosePosture(p.room, khy::LowGapSettings{}), khy::LowGapPosture::Stand) << p.room;
    // And open ground.
    khy::RigidWorld open(single());
    box(open, glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(20.0f, 0.5f, 20.0f));
    open.step(1.0f / 60.0f);
    EXPECT_GT(khy::probeLowGap(open, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{}).room, 50.0f);
}

TEST(LowGap, EveryRoomFromCrawlToStandHasACapsuleThatFits) {
    const khy::LowGapSettings s;
    for (float room = s.crawlCapsule + s.margin; room < 2.0f; room += 0.01f) {
        const float h = khy::postureCapsule(khy::choosePosture(room, s), room, s);
        EXPECT_LE(h, room < s.standRoom ? room - s.margin + 1e-4f : s.height) << room;
        EXPECT_GE(h, s.crawlCapsule) << room;
    }
}

TEST(LowGap, TheDuckBendsTheBackUntilTheHeadFits) {
    const khy::ModelData* rig = mannequin();
    if (!rig) GTEST_SKIP() << "UAL 1 not installed";
    const khy::AnimationSet set(*rig);
    int tested = 0;
    for (const char* clip : { "Idle_Loop", "Walk_Loop", "Crouch_Fwd_Loop" }) {
        const int c = set.find(clip);
        if (c < 0) continue;
        khy::Pose p;
        set.sample(c, 0.3f, true, p);
        const khy::Pose before = p;
        const float floor = std::min(at(*rig, before, "foot_l").y, at(*rig, before, "foot_r").y);
        const float head0 = at(*rig, before, "head").y - floor;
        if (head0 < 0.5f) continue; // (a clip sampled raw whose root is turned: not standing on +Y here)
        // A roof that wants the head 15 % lower than this clip has it.
        const float roof = floor + 0.85f * head0;
        ++tested;
        const float bend = khy::duckHead(*rig, p, roof);
        EXPECT_GT(bend, 0.0f) << clip;
        EXPECT_LT(bend, 70.0f) << clip << ": a 15 % duck fits without the most bend";
        const float head = at(*rig, p, "head").y - floor;
        EXPECT_LE(head, 0.85f * head0 + 0.01f) << clip << ": the head is under the roof";
        EXPECT_GT(head, 0.80f * head0) << clip << ": no lower than it needs";
        for (const char* still : { "pelvis", "foot_l", "foot_r", "calf_l", "calf_r" })
            EXPECT_LT(glm::length(at(*rig, p, still) - at(*rig, before, still)), 1e-4f) << clip << ": " << still << " stays";
        // Bent forward: the head ends up ahead of where it was (toward the way the body faces).
        glm::vec3 F = khy::modelForward(*rig);
        EXPECT_GT(glm::dot(at(*rig, p, "head") - at(*rig, before, "head"), F), 0.0f) << clip;
        // Open room: the pose is left as it is.
        khy::Pose q = before;
        EXPECT_EQ(khy::duckHead(*rig, q, floor + 2.0f * head0), 0.0f);
        EXPECT_LT(glm::length(at(*rig, q, "head") - at(*rig, before, "head")), 1e-5f);
    }
    EXPECT_GE(tested, 2) << "the idle and the crouch at least";
}

// G115 (Chaos Buddies, C4 hole): the wall above fell into the hole as a heap under the lintel. In front of
// it the heap is a block in the way (jumped onto, never crawled into); on its top the room is over the heap,
// so the body crouches through. An up ray that starts inside a piece of the heap is no roof.
TEST(LowGap, AHeapUnderALintelIsRoomOverTheHeapAndNoRoofFromInside) {
    khy::RigidWorld w(single());
    holeInAWall(w, 1.75f);
    // A heap 0.45 m high filling the hole and 0.4 m in front of it (from z 0.15 to 0.85).
    box(w, glm::vec3(0.0f, 0.225f, 0.5f), glm::vec3(0.5f, 0.225f, 0.35f));
    w.step(1.0f / 60.0f);
    const khy::LowGapSettings s;
    const glm::vec3 in(0.0f, 0.0f, 1.0f);
    const khy::LowGapProbe before = khy::probeLowGap(w, glm::vec3(0.0f), in, s);
    EXPECT_NE(khy::choosePosture(before.room, s), khy::LowGapPosture::Crawl) << "in front of the heap: no crawl into it (room " << before.room << ")";
    const khy::LowGapProbe on = khy::probeLowGap(w, glm::vec3(0.0f, 0.45f, 0.2f), in, s);
    EXPECT_NEAR(on.room, 1.75f - 0.45f, 0.03f) << "on the heap: the lintel over the heap's top";
    EXPECT_NE(khy::choosePosture(on.room, s), khy::LowGapPosture::Crawl) << "on the heap: a duck or a crouch under the lintel";
    // Feet 0.1 m into the heap's top (standing in loose rubble): the up rays start inside it and see no roof there.
    const khy::LowGapProbe sunk = khy::probeLowGap(w, glm::vec3(0.0f, 0.1f, 0.0f), in, s);
    EXPECT_GT(sunk.room, s.crouchRoom) << "a heap piece around a ray's start is not a roof over the way";
}

TEST(LowGap, LandUnderTheFloorIsNoRoof) {
    // KD 2026-12-07 (the town on grass, town-grass-try/): a floor box with terrain under it whose hills poke up
    // through the floor. The up ray over the feet meets the land from below, from behind: not a roof, so the player
    // stands. Before, the room read 0.6 m and the body crawled wherever land lay under the town's floor.
    khy::RigidWorld w(single());
    box(w, glm::vec3(0.0f, -0.25f, 0.0f), glm::vec3(20.0f, 0.25f, 20.0f)); // the floor, its top at 0
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::HeightField;
    d.motion = khy::RigidWorld::Motion::Static;
    d.heightSamples = 33;
    d.heightSpacing = 1.0f;
    d.heights.assign(size_t(33 * 33), 0.6f); // land 0.6 m over the floor's top (its hills under the town)
    d.position = glm::vec3(-16.0f, 0.0f, -16.0f);
    w.add(d);
    // And a real roof elsewhere is still one: a slab 1.2 m over the floor, met from in front.
    box(w, glm::vec3(30.0f, 1.45f, 0.0f), glm::vec3(2.0f, 0.25f, 2.0f));
    box(w, glm::vec3(30.0f, -0.25f, 0.0f), glm::vec3(5.0f, 0.25f, 5.0f));
    w.step(1.0f / 60.0f);
    const khy::LowGapProbe under = khy::probeLowGap(w, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    EXPECT_GT(under.room, 50.0f) << "land met from below is no roof";
    EXPECT_EQ(khy::choosePosture(under.room, khy::LowGapSettings{}), khy::LowGapPosture::Stand);
    const khy::LowGapProbe roof = khy::probeLowGap(w, glm::vec3(30.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    EXPECT_NEAR(roof.room, 1.2f, 0.02f) << "a slab over the floor is still a roof";
}

TEST(LowGap, AStairAboveADropIsNoRoof) {
    // CB fire escape (PC check 2026-12-10, 7 crouch drops a climb): the floor stops just ahead (+Z) and beyond it is a
    // drop with the next flight's steps 0.6 m over the feet. Nothing to stand on under them: no way in under a roof.
    khy::RigidWorld w(single());
    box(w, glm::vec3(0.0f, -0.25f, -1.0f), glm::vec3(1.0f, 0.25f, 1.2f));   // the floor, its top at 0, to z 0.2
    box(w, glm::vec3(0.0f, 0.75f, 1.6f), glm::vec3(1.0f, 0.15f, 1.3f));     // a slab 0.6 m up from z 0.3, over the drop
    box(w, glm::vec3(0.0f, -3.25f, 0.0f), glm::vec3(5.0f, 0.25f, 5.0f));    // the ground, 3 m down
    w.step(1.0f / 60.0f);
    const khy::LowGapProbe p = khy::probeLowGap(w, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    EXPECT_EQ(khy::choosePosture(p.room, khy::LowGapSettings{}), khy::LowGapPosture::Stand) << "room read " << p.room << " m";
}

TEST(LowGap, ARailIsNoRoof) {
    // CB fire escape (PC check 2026-12-10, round 3b: short crouch drops walking toward a guardrail): a 5 cm rail 0.47 m
    // over the floor, and its top rail 1 m up, 0.85 m ahead. Bars are met at one point, not over ground: no roof.
    khy::RigidWorld w(single());
    box(w, glm::vec3(0.0f, -0.25f, 0.0f), glm::vec3(5.0f, 0.25f, 5.0f));
    box(w, glm::vec3(0.0f, 0.495f, 0.85f), glm::vec3(1.0f, 0.025f, 0.025f));
    box(w, glm::vec3(0.0f, 1.0f, 0.85f), glm::vec3(1.0f, 0.025f, 0.025f));
    w.step(1.0f / 60.0f);
    const khy::LowGapProbe p = khy::probeLowGap(w, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    EXPECT_EQ(khy::choosePosture(p.room, khy::LowGapSettings{}), khy::LowGapPosture::Stand) << "room read " << p.room << " m";
}

TEST(LowGap, AHoleInAThinWallIsAWayIn) {
    // CB (PC check 2026-12-10, round 3c: a hole in a 12 or 20 cm wall stopped the walk once a roof had to be met again
    // 0.2 m along the way): a 1 m hole in a 0.12 m wall, where the roof is met at one point but the wall stands over it.
    khy::RigidWorld w(single());
    box(w, glm::vec3(0.0f, -0.5f, 0.0f), glm::vec3(20.0f, 0.5f, 20.0f));
    box(w, glm::vec3(-2.0f, 1.5f, 0.7f), glm::vec3(1.5f, 1.5f, 0.06f));
    box(w, glm::vec3(2.0f, 1.5f, 0.7f), glm::vec3(1.5f, 1.5f, 0.06f));
    box(w, glm::vec3(0.0f, 2.0f, 0.7f), glm::vec3(0.5f, 1.0f, 0.06f));
    w.step(1.0f / 60.0f);
    const khy::LowGapProbe p = khy::probeLowGap(w, glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f), khy::LowGapSettings{});
    const khy::LowGapPosture posture = khy::choosePosture(p.room, khy::LowGapSettings{});
    EXPECT_TRUE(posture == khy::LowGapPosture::Crouch || posture == khy::LowGapPosture::Crawl) << "room read " << p.room << " m";
}

// G876: a game tunes the low-gap ladder by name (player_tuning.json "lowGap", player.tune, the editor's Low spaces rows),
// with no C++ rebuild: every number has its own key, and what the file sets is what the ladder then uses.
TEST(LowGap, EveryLadderNumberHasANameAndTheFileSetsIt) {
    khy::LowGapSettings s;
    const std::vector<khy::SettingRef> refs = khy::lowGapSettingRefs(s, "lowGap.");
    EXPECT_EQ(refs.size(), 13u);
    std::set<std::string> keys;
    for (const khy::SettingRef& r : refs) {
        EXPECT_EQ(r.key.rfind("lowGap.", 0), 0u) << r.key;
        EXPECT_NE(r.number, nullptr) << r.key;
        keys.insert(r.key);
    }
    EXPECT_EQ(keys.size(), refs.size()) << "two numbers share a name";
    // 0.9 m of room is a crawl with the defaults (crouchRoom 0.95) ...
    EXPECT_EQ(khy::choosePosture(0.9f, s), khy::LowGapPosture::Crawl);
    std::string skipped;
    ASSERT_TRUE(khy::settingRefsFromJson(R"({"lowGap.crouchRoom": 0.8, "lowGap.rayKnees": 0.3, "lowGap.nope": 1})", refs, &skipped));
    EXPECT_FLOAT_EQ(s.crouchRoom, 0.8f);
    EXPECT_FLOAT_EQ(s.rayAt[3], 0.3f);
    EXPECT_NE(skipped.find("lowGap.nope"), std::string::npos) << skipped;
    // ... and a crouch once the game lowers crouchRoom to 0.8.
    EXPECT_EQ(khy::choosePosture(0.9f, s), khy::LowGapPosture::Crouch);
}

// G876: the crouch walk goes at the game's own crouch speed (PlayerModule wrote 1.4 over locomotion.crouchSpeed every
// frame, so a tuned one never reached it); on hands and knees at the crawl speed; getting up eases from one to the other.
TEST(LowGap, TheCrouchWalkKeepsItsTunedSpeedAndTheCrawlItsOwn) {
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(1, 2.0f, 0.5f, 0.0f), 2.0f);
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(0, 2.0f, 0.5f, 0.0f), 2.0f);
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(2, 2.0f, 0.5f, 0.0f), 0.5f);
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(1, 2.0f, 0.5f, 0.5f), 1.25f);
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(0, 2.0f, 0.5f, 3.0f), 0.5f);
    // the old fixed numbers come out as before
    EXPECT_FLOAT_EQ(khy::postureWalkSpeed(0, 1.4f, 0.42f, 0.25f), 1.4f + (0.42f - 1.4f) * 0.25f);
}
