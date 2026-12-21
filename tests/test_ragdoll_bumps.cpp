// Bodies react to each other (khy/RagdollBumps.h, task 176): a moving ragdoll's part that runs into another body
// passes the blow on, as a hit the other body's ragdoll rules take; nothing when slow, moving away, apart, or moving
// together.
#include "khy/RagdollBumps.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

namespace {

glm::mat4 at(const glm::vec3& p) { return glm::translate(glm::mat4(1.0f), p); }

// One part (a chest box) now at `p`, moving `v` m/s over the last 1/60 s.
khy::BumpBody chest(const glm::vec3& p, const glm::vec3& v) {
    khy::BumpBody b;
    b.parts = { at(p) };
    b.before = { at(p - v / 60.0f) };
    b.halfExtents = { glm::vec3(0.15f, 0.25f, 0.1f) };
    return b;
}

// A body standing animated: a capsule at its feet.
khy::BumpBody standing(const glm::vec3& feet) {
    khy::BumpBody b;
    b.feet = feet;
    return b;
}

} // namespace

TEST(RagdollBumps, APartIsAsFarFromAPartAsFromItsCapsule) {
    const glm::vec3 half(0.1f, 0.3f, 0.1f);
    EXPECT_NEAR(khy::distanceToPart(at(glm::vec3(0.0f)), half, glm::vec3(0.5f, 0.0f, 0.0f)), 0.4f, 1e-5f);
    EXPECT_NEAR(khy::distanceToPart(at(glm::vec3(0.0f)), half, glm::vec3(0.0f, 0.8f, 0.0f)), glm::length(glm::vec3(0.0f, 0.5f, 0.0f)) - 0.1f, 1e-5f)
        << "past its end, from its end";
    EXPECT_FLOAT_EQ(khy::distanceToPart(at(glm::vec3(0.0f)), half, glm::vec3(0.05f, 0.1f, 0.0f)), 0.0f) << "inside";
}

TEST(RagdollBumps, ABodyFlungIntoAStandingOnePassesTheBlowOn) {
    const khy::BumpRules rules;
    // A chest flying at 4 m/s along +x, its side 2 cm from the other body's capsule (at x = 1, 0.28 round).
    const auto bump = khy::findBump(chest(glm::vec3(0.7f, 1.2f, 0.0f), glm::vec3(4.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f / 60.0f, rules);
    if (!bump) FAIL() << "nothing there";
    EXPECT_NEAR(bump->closing, 4.0f, 1e-3f);
    EXPECT_NEAR(bump->push.x, 4.0f * rules.share, 1e-3f) << "half of it, the way the part moved";
    EXPECT_NEAR(bump->push.y, 0.0f, 1e-4f);
    EXPECT_EQ(bump->moverPart, 0);
    EXPECT_EQ(bump->struckPart, -1) << "a standing body has no parts of its own yet";
    EXPECT_NEAR(bump->point.x, 0.72f, 1e-3f) << "on its skin";
    EXPECT_NEAR(bump->point.y, 1.2f, 1e-4f);
    // The same, slow (a walk into it), moving away, or a metre short: nothing.
    EXPECT_FALSE(khy::findBump(chest(glm::vec3(0.7f, 1.2f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f / 60.0f, rules));
    EXPECT_FALSE(khy::findBump(chest(glm::vec3(0.7f, 1.2f, 0.0f), glm::vec3(-4.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f / 60.0f, rules));
    EXPECT_FALSE(khy::findBump(chest(glm::vec3(-0.3f, 1.2f, 0.0f), glm::vec3(4.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f / 60.0f, rules));
    EXPECT_FALSE(khy::findBump(chest(glm::vec3(0.7f, 1.2f, 0.0f), glm::vec3(4.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 0.0f, rules));
    // A huge fling is capped.
    const auto hard = khy::findBump(chest(glm::vec3(0.7f, 1.2f, 0.0f), glm::vec3(30.0f, 0.0f, 0.0f)), standing(glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f / 60.0f, rules);
    if (!hard) FAIL() << "nothing there";
    EXPECT_NEAR(glm::length(hard->push), rules.most, 1e-3f);
}

TEST(RagdollBumps, TwoRagdollsOnlyBumpWhenOneClosesOnTheOther) {
    const khy::BumpRules rules;
    // The struck one a ragdoll too: two parts, the near one at x = 1.
    khy::BumpBody other;
    other.parts = { at(glm::vec3(1.0f, 1.2f, 0.0f)), at(glm::vec3(1.0f, 0.4f, 0.0f)) };
    other.before = other.parts;
    other.halfExtents = { glm::vec3(0.15f, 0.25f, 0.1f), glm::vec3(0.08f, 0.3f, 0.08f) };
    const auto bump = khy::findBump(chest(glm::vec3(0.75f, 1.2f, 0.0f), glm::vec3(3.0f, 0.0f, 0.0f)), other, 1.0f / 60.0f, rules);
    if (!bump) FAIL() << "nothing there";
    EXPECT_EQ(bump->struckPart, 0) << "its chest, the part it ran into";
    // Both moving the same way at the same speed (carried together): no blow between them.
    for (size_t i = 0; i < other.parts.size(); ++i) other.before[i] = at(glm::vec3(other.parts[i][3]) - glm::vec3(3.0f, 0.0f, 0.0f) / 60.0f);
    EXPECT_FALSE(khy::findBump(chest(glm::vec3(0.75f, 1.2f, 0.0f), glm::vec3(3.0f, 0.0f, 0.0f)), other, 1.0f / 60.0f, rules));
    // Of two parts that run into it, the faster one gives the blow.
    khy::BumpBody two = chest(glm::vec3(0.75f, 1.2f, 0.0f), glm::vec3(2.0f, 0.0f, 0.0f));
    two.parts.push_back(at(glm::vec3(0.85f, 0.4f, 0.0f)));
    two.before.push_back(at(glm::vec3(0.85f, 0.4f, 0.0f) - glm::vec3(5.0f, 0.0f, 0.0f) / 60.0f));
    two.halfExtents.push_back(glm::vec3(0.08f, 0.3f, 0.08f));
    other.before = other.parts;
    const auto faster = khy::findBump(two, other, 1.0f / 60.0f, rules);
    if (!faster) FAIL() << "nothing there";
    EXPECT_EQ(faster->moverPart, 1);
    EXPECT_EQ(faster->struckPart, 1);
    EXPECT_NEAR(faster->closing, 5.0f, 1e-3f);
}
