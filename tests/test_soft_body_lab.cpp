// The soft-body lab (task 182): khy/SoftBodyLab.h's geometry and arrow model,
// and khy/SoftBodyLabScene.h in a bare FEMFX scene: the hand drives the grip,
// a held blade follows its hand, parts sleep and wake only where hit, the
// arrow slows in the thigh it goes through, the shield chips, the blade bends
// and springs back, nothing goes through the shield.

#include <gtest/gtest.h>

#include "khy/SoftBodyLab.h"
#include "khy/Text.h"
#include "FemfxHandles.h"
#include "khy/SoftBodyLabScene.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

using namespace khy::softlab;

namespace {

float tetVolume(const khy::TetMeshData& m, size_t t) {
    const auto& ids = m.tets[t];
    const glm::vec3 a = m.vertices[ids[0]];
    return glm::determinant(glm::mat3(m.vertices[ids[1]] - a, m.vertices[ids[2]] - a, m.vertices[ids[3]] - a)) / 6.0f;
}

// FEMFX's orientation: the same sign as PhysicsModule::buildGridBox's tets.
void expectAllPositive(const khy::TetMeshData& m) {
    for (size_t t = 0; t < m.tets.size(); ++t) ASSERT_GT(tetVolume(m, t), 0.0f) << "tet " << t;
}

float distanceToSegment(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float t = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
    return glm::length(p - (a + ab * t));
}

} // namespace

TEST(SoftBodyLab, EveryBodyPartIsATubeOfRightHandedTetsPinnedOnItsBone) {
    const std::vector<Segment> body = humanoidSegments();
    ASSERT_EQ(body.size(), 11u);
    EXPECT_GE(findSegment(body, "thigh_l"), 0);
    EXPECT_EQ(findSegment(body, "tail"), -1);
    CageOptions o;
    for (const Segment& s : body) {
        const Cage c = buildMuscleCage(s, o);
        ASSERT_FALSE(c.mesh.tets.empty()) << s.name;
        expectAllPositive(c.mesh);
        // The outer layer reaches the skin; the pinned nodes stay within the bone part.
        float outer = 0.0f;
        for (const glm::vec3& v : c.mesh.vertices) outer = std::max(outer, distanceToSegment(v, s.a, s.b));
        EXPECT_NEAR(outer, s.radius, 0.01f * s.radius + 1e-4f) << s.name;
        ASSERT_FALSE(c.pinned.empty());
        // The inner square's corner lands at b*sqrt(2 - b^2) of the radius
        // on the disc (Fong's mapping), not at b.
        const float b = o.boneFraction;
        for (uint32_t p : c.pinned) EXPECT_LE(distanceToSegment(c.mesh.vertices[p], s.a, s.b), b * std::sqrt(2.0f - b * b) * s.radius * 1.01f + 1e-4f) << s.name;
        EXPECT_LT(c.pinned.size(), c.mesh.vertices.size() / 2) << s.name << ": most of the flesh is free";
        // Cells no longer than 2.5x their width (FEMFX's aspect check).
        const float across = 2.0f * s.radius / static_cast<float>(o.crossCells);
        const int along = static_cast<int>(c.mesh.tets.size() / (6u * static_cast<size_t>(o.crossCells * o.crossCells)));
        EXPECT_LE(glm::length(s.b - s.a) / static_cast<float>(along), 2.5f * across * 1.3f) << s.name;
    }
}

TEST(SoftBodyLab, SegmentFrameIsRightHandedAndRunsAlongTheBone) {
    for (const Segment& s : humanoidSegments()) {
        const glm::mat4 f = segmentFrame(s);
        EXPECT_NEAR(glm::determinant(glm::mat3(f)), 1.0f, 1e-4f) << s.name;
        EXPECT_NEAR(glm::dot(glm::vec3(f[1]), glm::normalize(s.b - s.a)), 1.0f, 1e-5f) << s.name;
        EXPECT_NEAR(glm::length(glm::vec3(f[3]) - s.a), 0.0f, 1e-6f);
    }
}

TEST(SoftBodyLab, SwordAndShieldAreHeldByTheirGrips) {
    SwordOptions so;
    const HeldMesh sword = buildSword(so);
    expectAllPositive(sword.mesh);
    ASSERT_FALSE(sword.grip.empty());
    for (uint32_t g : sword.grip) EXPECT_LE(sword.mesh.vertices[g].y, so.gripLength + 1e-4f);
    float top = 0.0f;
    for (const glm::vec3& v : sword.mesh.vertices) top = std::max(top, v.y);
    EXPECT_NEAR(top, so.gripLength + so.bladeLength, 1e-4f);

    ShieldOptions sh;
    const HeldMesh shield = buildShield(sh);
    expectAllPositive(shield.mesh);
    ASSERT_FALSE(shield.grip.empty());
    for (uint32_t g : shield.grip) {
        EXPECT_LT(shield.mesh.vertices[g].z, 0.0f) << "the handle is on the back";
        EXPECT_LE(glm::length(glm::vec2(shield.mesh.vertices[g])), sh.gripRadius + 1e-4f);
    }
    for (const glm::vec3& v : shield.mesh.vertices) EXPECT_LE(glm::length(glm::vec2(v)), 0.5f * sh.diameter * 1.15f) << "a disc, not a square";
}

TEST(SoftBodyLab, PointInTetAndItsWeights) {
    const glm::vec3 a(0, 0, 0), b(1, 0, 0), c(0, 1, 0), d(0, 0, 1);
    glm::vec4 w;
    ASSERT_TRUE(pointInTet(glm::vec3(0.1f, 0.2f, 0.3f), a, b, c, d, &w));
    EXPECT_NEAR(w.x + w.y + w.z + w.w, 1.0f, 1e-5f);
    EXPECT_NEAR(w.y, 0.1f, 1e-5f);
    EXPECT_FALSE(pointInTet(glm::vec3(0.6f, 0.6f, 0.6f), a, b, c, d));
}

namespace {
// A slab of material from z = z0 down to z = z0 - thickness (the arrow flies toward -Z).
std::function<TissueHit(const glm::vec3&)> slab(float z0, float thickness, Resistance r) {
    return [=](const glm::vec3& p) {
        TissueHit h;
        if (p.z <= z0 && p.z >= z0 - thickness) {
            h.object = 7;
            h.resistance = r;
        }
        return h;
    };
}
} // namespace

TEST(SoftBodyLab, AnArrowSlowsThroughAThighAndStopsInWood) {
    Arrow a;
    a.tip = glm::vec3(0.0f, 1.0f, 1.0f);
    a.dir = glm::vec3(0.0f, 0.0f, -1.0f);
    a.speed = 55.0f;
    glm::vec3 pushed(0.0f);
    ArrowStepOptions o;
    o.gravity = 0.0f;
    o.wallZ = -3.0f;
    const auto push = [&](const glm::vec3&, const glm::vec3& j, int obj) {
        EXPECT_EQ(obj, 7);
        pushed += j;
    };
    for (int i = 0; i < 30 && !a.stuck; ++i) stepArrow(a, 1.0f / 60.0f, slab(0.0f, 0.16f, fleshResistance()), push, o);
    EXPECT_NEAR(a.entrySpeed, 55.0f, 1.0f);
    ASSERT_GT(a.exitSpeed, 0.0f) << "a 16 cm thigh does not stop it";
    EXPECT_LT(a.exitSpeed, 50.0f) << "but it slows it down";
    EXPECT_GT(a.exitSpeed, 25.0f);
    EXPECT_TRUE(a.stuck);
    EXPECT_EQ(a.stuckIn, -1) << "it ends in the wall";
    // What the arrow lost went into the flesh, along the flight (the
    // speed stays what it was out of the thigh until the wall: no gravity).
    const float lost = a.mass * (55.0f - a.exitSpeed);
    EXPECT_NEAR(-pushed.z, lost, 0.1f * lost);

    Arrow w;
    w.tip = glm::vec3(0.0f, 1.0f, 0.5f);
    w.dir = glm::vec3(0.0f, 0.0f, -1.0f);
    for (int i = 0; i < 30 && !w.stuck; ++i) stepArrow(w, 1.0f / 60.0f, slab(0.0f, 0.03f, woodResistance()), {}, o);
    EXPECT_TRUE(w.stuck);
    EXPECT_EQ(w.stuckIn, 7) << "a 3 cm board holds it";
    EXPECT_GT(w.tip.z, -0.03f);
    EXPECT_LT(w.tip.z, 0.0f);
}

TEST(SoftBodyLab, ASwingSpeedsUpToItsStopHoldsAndComesBack) {
    Swing s;
    s.shoulder = glm::vec3(0.0f, 1.5f, 1.0f);
    s.target = glm::vec3(0.0f, 1.0f, 0.0f);
    s.axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), glm::normalize(s.target - s.shoulder)));
    EXPECT_FLOAT_EQ(s.angleAt(0.0f), s.startAngle);
    EXPECT_FLOAT_EQ(s.angleAt(s.swingSeconds), s.endAngle);
    EXPECT_FLOAT_EQ(s.angleAt(s.swingSeconds + 0.5f * s.holdSeconds), s.endAngle);
    EXPECT_FLOAT_EQ(s.angleAt(s.duration() + 1.0f), s.startAngle);
    // Faster at the end of the swing than at its start.
    const float early = s.angleAt(0.2f * s.swingSeconds) - s.angleAt(0.1f * s.swingSeconds);
    const float late = s.angleAt(s.swingSeconds) - s.angleAt(0.9f * s.swingSeconds);
    EXPECT_GT(late, early);
    // The grip frame: right-handed, the blade points at the target at the stop.
    const glm::mat4 g = s.gripAt(s.swingSeconds);
    EXPECT_NEAR(glm::determinant(glm::mat3(g)), 1.0f, 1e-4f);
    EXPECT_NEAR(glm::dot(glm::vec3(g[1]), glm::normalize(s.target - s.shoulder)), std::cos(s.endAngle), 1e-4f) << "just past the target";
    s.endAngle = 0.0f;
    EXPECT_NEAR(glm::dot(glm::vec3(s.gripAt(s.swingSeconds)[1]), glm::normalize(s.target - s.shoulder)), 1.0f, 1e-4f);
    EXPECT_NEAR(glm::length(glm::vec3(g[3]) - s.shoulder), s.armLength, 1e-4f);
}

TEST(SoftBodyLab, ASleepTimerFiresOnceAfterBeingStillLongEnough) {
    SleepRule r;
    SleepTimer t;
    EXPECT_FALSE(t.feed(1.0f, 0.1f, r));
    int fired = 0;
    for (int i = 0; i < 20; ++i) fired += t.feed(0.0f, 0.1f, r) ? 1 : 0;
    EXPECT_EQ(fired, 1);
    EXPECT_TRUE(t.slept());
    t.reset();
    EXPECT_FALSE(t.slept());
}

#if KHY_ENABLE_FEMFX

// The case names live in SoftBodyLabScene (FEMFX builds only).
TEST(SoftBodyLab, CasesHaveNamesBothWays) {
    for (Case c : { Case::ShieldBlock, Case::SwordOnArm, Case::Arrow, Case::All }) {
        Case back;
        ASSERT_TRUE(parseCase(caseName(c), back));
        EXPECT_EQ(back, c);
        EXPECT_GT(std::string(caseLabel(c)).size(), 3u);
    }
    Case x;
    EXPECT_FALSE(parseCase("catapult", x));
}

namespace {

using namespace AMD;

int numThreads() { return 1; }
int workerIndex() { return 0; }
void submit(const char*, FmTaskFuncCallback func, void* data, int32_t begin, int32_t end) { func(data, begin, end); }
FmSyncEvent* createEvent() { return reinterpret_cast<FmSyncEvent*>(new int(0)); }
void destroyEvent(FmSyncEvent* e) { delete reinterpret_cast<int*>(e); }
void waitEvent(FmSyncEvent*) {} // everything already ran inline
void triggerEvent(FmSyncEvent* e) { *reinterpret_cast<int*>(e) = 1; }

struct LabWorld {
    FmScene* scene = nullptr;
    std::unique_ptr<BareHost> host;
    std::unique_ptr<Lab> lab;
    explicit LabWorld(LabOptions o = {}) {
        FmSceneSetupParams sp;
        sp.maxTetMeshBuffers = 64;
        sp.maxTetMeshes = 2048;
        sp.maxRigidBodies = 4;
        sp.maxDistanceContacts = 65536;
        sp.maxVolumeContacts = 8192;
        sp.maxVolumeContactVerts = 131072;
        sp.maxDeformationConstraints = 4096;
        sp.maxGlueConstraints = 8;
        sp.maxPlaneConstraints = 0;
        sp.maxRigidBodyAngleConstraints = 4;
        sp.maxBroadPhasePairs = 16384;
        sp.maxRigidBodyBroadPhasePairs = 4096;
        sp.maxSceneVerts = 131072;
        sp.maxTetMeshBufferFeatures = 8192;
        sp.numWorkerThreads = 1;
        sp.rigidBodiesExternal = false;
        sp.maxConstraintSolverDataSize = FmEstimateSceneConstraintSolverDataSize(sp);
        scene = FmCreateScene(sp);
        FmTaskSystemCallbacks cb;
        cb.SetCallbacks(numThreads, workerIndex, submit, createEvent, destroyEvent, waitEvent, triggerEvent);
        FmSetSceneTaskSystemCallbacks(scene, cb);
        host = std::make_unique<BareHost>(khy::soft(scene));
        lab = std::make_unique<Lab>(*host, o);
        lab->build();
    }
    ~LabWorld() {
        lab.reset();
        host.reset();
        FmDestroyScene(scene);
    }
    LabWorld(const LabWorld&) = delete;
    LabWorld& operator=(const LabWorld&) = delete;
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            lab->step(1.0f / 60.0f);
            FmUpdateScene(scene, 1.0f / 60.0f);
        }
    }
};

} // namespace

TEST(SoftBodyLabScene, EveryPartSpawnsSettlesAndFallsAsleep) {
    LabWorld w;
    Lab::Stats s = w.lab->stats();
    EXPECT_EQ(s.spawnFailures, 0u);
    EXPECT_EQ(s.parts, 11u);
    EXPECT_GT(s.fleshTets, 1000u);
    w.run(150);
    s = w.lab->stats();
    EXPECT_EQ(s.awakeTets, 0u) << "a still lab costs nothing";
    EXPECT_EQ(s.shieldChips, 0u) << "the shield does not break under its own weight (settle, then arm)";
}

TEST(SoftBodyLabScene, AnArrowGoesThroughTheThighSlowerAndWakesOnlyThePartsItTouches) {
    LabWorld w;
    w.run(120);
    w.lab->start(Case::Arrow);
    uint32_t mostAwake = 0;
    for (int i = 0; i < 30; ++i) {
        w.run(1);
        mostAwake = std::max(mostAwake, w.lab->stats().partsAwake);
    }
    const Lab::Stats s = w.lab->stats();
    EXPECT_NEAR(s.arrowEntry, w.lab->options().arrowSpeed, 2.0f);
    ASSERT_GT(s.arrowExit, 0.0f) << "it comes out the other side";
    EXPECT_LT(s.arrowExit, s.arrowEntry - 3.0f) << "the flesh slows it";
    EXPECT_TRUE(s.arrowStuck);
    EXPECT_EQ(s.arrowStuckIn, "wall");
    EXPECT_GE(mostAwake, 1u);
    EXPECT_LE(mostAwake, 2u) << "only the thigh (and what it touches) wakes";
    w.run(120);
    EXPECT_EQ(w.lab->stats().partsAwake, 0u) << "and it goes back to sleep";
}

TEST(SoftBodyLabScene, ASwordOnTheShieldChipsItBendsAndSpringsBackAndNeverGoesThrough) {
    LabWorld w;
    w.run(120);
    w.lab->start(Case::ShieldBlock);
    // The blade's point never gets behind the board where the board is
    // (nothing passes through anything). The board: a 0.6 m disc in front of
    // the left fist, its back face 4.5 cm in front of it.
    const std::vector<Segment> body = humanoidSegments();
    const glm::vec3 fist = body[static_cast<size_t>(findSegment(body, "forearm_l"))].b;
    const glm::vec3 center = fist + glm::vec3(0.0f, 0.02f, 0.06f);
    const float back = center.z - 0.5f * w.lab->options().shield.thickness;
    float deepest = 1e9f;
    for (int i = 0; i < 60; ++i) {
        w.run(1);
        const glm::vec3 tip = w.lab->stats().swordTip;
        if (glm::length(glm::vec2(tip - center)) < 0.25f) deepest = std::min(deepest, tip.z);
    }
    const Lab::Stats hit = w.lab->stats();
    EXPECT_GE(hit.shieldChips, 1u) << "chips where it is hit";
    EXPECT_LE(hit.shieldChips, 60u) << "chips, it does not shatter";
    EXPECT_GT(hit.swordBendMax, 0.02f) << "the blade bends against the board";
    EXPECT_GT(deepest, back - 0.01f) << "the point stays in front of the board";
    w.run(150);
    EXPECT_LT(w.lab->stats().swordBend, 0.01f) << "and springs back";
}

TEST(SoftBodyLabScene, TheHeldBladeFollowsItsHandInsteadOfTrailingLikeARope) {
    LabOptions o;
    o.swordPress = -2.0f; // swing at the air: nothing to hit
    LabWorld w(o);
    w.run(60);
    w.lab->start(Case::ShieldBlock);
    float worst = 0.0f;
    for (int i = 0; i < 40; ++i) {
        w.run(1);
        worst = std::max(worst, w.lab->stats().swordBend);
    }
    EXPECT_LT(worst, 0.08f) << "a free swing whips a little, it doesn't flop";
}

// Task 182c: the swordsman's arm and blade are in the shot too (in 182's
// clips the camera never showed where the blade came from).
TEST(SoftBodyLabScene, TheShieldShotShowsTheArmAndTheBlade) {
    LabWorld w;
    const Shot shot = w.lab->shot(Case::ShieldBlock, 16.0f / 9.0f, 45.0f, 0.25f);
    const glm::mat4 vp = glm::perspective(glm::radians(45.0f), 16.0f / 9.0f, 0.1f, 200.0f) * glm::lookAt(shot.eye, shot.target, glm::vec3(0, 1, 0));
    for (const glm::mat4& grip : w.lab->hands()) {
        const glm::vec3 hand(grip[3]);
        const glm::vec4 q = vp * glm::vec4(hand, 1.0f);
        ASSERT_GT(q.w, 0.1f);
        // At rest the hand is up and back, ready to swing: it may be out of the shot then;
        // the shoulder it swings from is always in.
        const glm::vec3 shoulder = hand - glm::vec3(grip[1]) * 0.55f;
        const glm::vec4 s = vp * glm::vec4(shoulder, 1.0f);
        EXPECT_GT(s.x / s.w, -0.5f - 1e-3f) << "right of the panel";
        EXPECT_LT(s.x / s.w, 1.0f);
        EXPECT_LT(std::abs(s.y / s.w), 1.0f);
    }
}

// Task 182c: 8 people at once was one 81 ms frame. Spread over frames, the
// lab ends up the same, part for part.
TEST(SoftBodyLabScene, ABuildSpreadOverFramesGivesTheSameLab) {
    LabOptions o;
    o.bodies = 2;
    LabWorld whole(o);
    const Lab::Stats a = whole.lab->stats();
    LabWorld spread(o);
    spread.lab->beginBuild();
    EXPECT_TRUE(spread.lab->building());
    EXPECT_EQ(spread.lab->stats().tets, 0u) << "beginBuild() spawns nothing yet";
    int frames = 0;
    while (!spread.lab->buildSome(6)) {
        ++frames;
        ASSERT_LT(frames, 100);
        EXPECT_LE(spread.lab->stats().pieces, static_cast<uint32_t>(6 * (frames)));
    }
    EXPECT_GE(frames, 3) << "2 people are 26 parts: at 6 a frame, 5 frames";
    const Lab::Stats b = spread.lab->stats();
    EXPECT_EQ(b.spawnFailures, 0u);
    EXPECT_EQ(b.tets, a.tets);
    EXPECT_EQ(b.parts, a.parts);
    EXPECT_EQ(b.pieces, a.pieces);
    // A case asked for mid-build finishes the build first.
    spread.lab->beginBuild();
    EXPECT_FALSE(spread.lab->buildSome(3)); // only 3 parts: still building
    spread.lab->start(Case::ShieldBlock);
    EXPECT_FALSE(spread.lab->building());
    EXPECT_EQ(spread.lab->stats().tets, a.tets);
}

// Task 182c: each case's camera frames its people: the box it is about is
// all in the frame and fills most of its height or width.
TEST(SoftBodyLabScene, EveryCaseShotFramesItsPeopleAndFillsTheFrame) {
    for (int bodies : { 1, 2, 4, 8 })
        for (Case c : { Case::ShieldBlock, Case::SwordOnArm, Case::Arrow, Case::All })
            for (float aspect : { 16.0f / 9.0f, 9.0f / 16.0f })
            for (float share : { 0.0f, 0.3f }) {
                LabOptions o;
                o.bodies = bodies;
                o.origin = glm::vec3(0.0f, 0.0f, -2.0f);
                const Shot shot = cameraShot(o, c, aspect, 45.0f, share);
                glm::vec3 lo, hi;
                shotBox(o, c, lo, hi);
                const glm::mat4 vp = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 200.0f) * glm::lookAt(shot.eye, shot.target, glm::vec3(0, 1, 0));
                glm::vec2 slo(1e9f), shi(-1e9f);
                for (int k = 0; k < 8; ++k) {
                    const glm::vec4 q = vp * glm::vec4((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z, 1.0f);
                    ASSERT_GT(q.w, 0.1f) << caseName(c) << " " << bodies;
                    const glm::vec2 ndc(q.x / q.w, q.y / q.w);
                    slo = glm::min(slo, ndc);
                    shi = glm::max(shi, ndc);
                }
                SCOPED_TRACE(std::string(caseName(c)) + " with " + std::to_string(bodies) + " people, aspect " + khy::floatText(double(aspect)) +
                             ", panel " + khy::floatText(double(share)));
                EXPECT_GE(slo.x, -1.0f + 2.0f * share - 1e-3f) << "not behind the panel";
                EXPECT_GE(slo.y, -1.0f);
                EXPECT_LE(shi.x, 1.0f);
                EXPECT_LE(shi.y, 1.0f);
                EXPECT_GT(std::max((shi.x - slo.x) / (1.0f - share), shi.y - slo.y), 1.6f) << "fills at least 80 % of the frame one way";
                if (c == Case::Arrow) {
                    // From the side of the last person: nobody stands between.
                    EXPECT_GT(shot.eye.x, personBase(o, bodies - 1).x + 1.0f);
                }
                if (c != Case::Arrow) {
                    EXPECT_GT(shot.eye.z, o.origin.z + 1.0f) << "from in front of them";
                }
            }
}

#endif // KHY_ENABLE_FEMFX
