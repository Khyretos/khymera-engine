// Crowd bodies (khy/CrowdShapes.h): capsule while walking, limb wraps while standing, and a removed body waking what lay
// on it (Kees 2026-12-03: small pieces stayed hanging in the air).
#include "khy/CrowdShapes.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <vector>

namespace {

khy::RigidWorld::Settings oneCore() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

// Two bones, a body (root, 0..1 m up) and a head (1..1.6 m): a box of 8 skinned corners on each.
khy::ModelData twoBoneBody() {
    khy::ModelData m;
    khy::ModelBone root, head;
    root.name = "root";
    head.name = "head";
    head.parent = 0;
    head.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    head.inverseBind = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -1.0f, 0.0f));
    m.bones = { root, head };
    khy::ModelMesh mesh;
    mesh.skinned = true;
    const auto box = [&](glm::vec3 lo, glm::vec3 hi, uint32_t bone) {
        for (int i = 0; i < 8; ++i) {
            khy::ModelVertex v;
            v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
            v.joints = glm::uvec4(bone, 0u, 0u, 0u);
            v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
            mesh.vertices.push_back(v);
        }
    };
    box(glm::vec3(-0.2f, 0.0f, -0.15f), glm::vec3(0.2f, 1.0f, 0.15f), 0);
    box(glm::vec3(-0.1f, 1.0f, -0.1f), glm::vec3(0.1f, 1.6f, 0.1f), 1);
    m.meshes.push_back(mesh);
    return m;
}

} // namespace

TEST(CrowdShapes, AStanderKeepsItsWrapsUntilPushedHalfAMetre) {
    khy::StandShape s;
    EXPECT_FALSE(s.wantWraps(glm::vec3(0.0f), glm::vec3(1.4f, 0.0f, 0.0f), true)); // walking
    EXPECT_TRUE(s.wantWraps(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.1f, 0.0f, 0.0f), false)); // stops: its spot
    // Shoved 0.3 m at speed: still a stander (no flapping).
    EXPECT_TRUE(s.wantWraps(glm::vec3(1.3f, 0.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), false));
    // Further than 0.5 m off its spot: a walker again.
    EXPECT_FALSE(s.wantWraps(glm::vec3(1.6f, 0.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), false));
    // Stops again, then walks off by itself: the capsule at once.
    EXPECT_TRUE(s.wantWraps(glm::vec3(1.6f, 0.0f, 0.0f), glm::vec3(0.0f), false));
    EXPECT_FALSE(s.wantWraps(glm::vec3(1.6f, 0.0f, 0.0f), glm::vec3(0.0f), true));
}

TEST(CrowdShapes, LimbWrapsFollowThePoseAndJoinSmallLimbs) {
    const khy::ModelData m = twoBoneBody();
    std::vector<glm::mat4> rest = { glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f)) };
    const auto two = khy::limbWraps(m, rest, glm::mat4(1.0f));
    ASSERT_EQ(two.size(), 2u);
    EXPECT_EQ(two[0].size(), 8u);
    // The head bent 0.3 m forward: its wrap goes with it.
    std::vector<glm::mat4> bent = rest;
    bent[1] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.3f));
    const auto moved = khy::limbWraps(m, bent, glm::mat4(1.0f));
    ASSERT_EQ(moved.size(), 2u);
    float most = -1.0f;
    for (const glm::vec3& p : moved[1]) most = std::max(most, p.z);
    EXPECT_NEAR(most, 0.4f, 1e-4f);
    // One limb at most: the head joins the body.
    const auto one = khy::limbWraps(m, rest, glm::mat4(1.0f), 1);
    ASSERT_EQ(one.size(), 1u);
    EXPECT_EQ(one[0].size(), 16u);
}

TEST(CrowdShapes, ACharacterTakesWrapsOnlyWhereTheyTouchNothing) {
    khy::RigidWorld w(oneCore());
    if (!w.supports(khy::RigidWorld::Feature::Characters)) GTEST_SKIP() << "no characters in this backend";
    ground(w);
    khy::RigidWorld::BodyDesc wall;
    wall.motion = khy::RigidWorld::Motion::Static;
    wall.halfExtents = glm::vec3(0.1f, 1.0f, 1.0f);
    wall.position = glm::vec3(0.45f, 1.0f, 0.0f); // 0.35 m from the feet: clear of the 0.3 m capsule
    w.add(wall);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.0f, 0.02f, 0.0f);
    const auto ch = w.addCharacter(cd);
    for (int i = 0; i < 20; ++i) w.step(1.0f / 60.0f);
    const khy::ModelData m = twoBoneBody();
    const std::vector<glm::mat4> rest = { glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f)) };
    // Arms out to the wall (the body box 1 m wide): refused, the capsule stays.
    const glm::mat4 wide = glm::scale(glm::mat4(1.0f), glm::vec3(2.5f, 1.0f, 1.0f));
    EXPECT_FALSE(w.setCharacterWraps(ch, khy::limbWraps(m, rest, wide)));
    EXPECT_FALSE(w.characterWrapped(ch));
    // Its own size: taken, and it still stands on the ground.
    ASSERT_TRUE(w.setCharacterWraps(ch, khy::limbWraps(m, rest, glm::mat4(1.0f))));
    EXPECT_TRUE(w.characterWrapped(ch));
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.characterPosition(ch).y, 0.0f, 0.05f);
    // And the capsule back.
    EXPECT_TRUE(w.setCharacterWraps(ch, {}));
    EXPECT_FALSE(w.characterWrapped(ch));
}

TEST(CrowdShapes, RemovingABodyWakesWhatLayOnIt) {
    khy::RigidWorld w(oneCore());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f, 0.25f, 0.5f);
    d.position = glm::vec3(0.0f, 0.25f, 0.0f);
    const auto under = w.add(d);
    d.halfExtents = glm::vec3(0.1f);
    d.position = glm::vec3(0.0f, 0.6f, 0.0f);
    const auto onTop = w.add(d);
    for (int i = 0; i < 600 && w.isActive(onTop); ++i) w.step(1.0f / 60.0f);
    ASSERT_FALSE(w.isActive(onTop)) << "never fell asleep";
    const float was = w.transform(onTop)[3].y;
    w.remove(under);
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(w.transform(onTop)[3].y, was - 0.2f); // it falls, not hanging where the body was
}
