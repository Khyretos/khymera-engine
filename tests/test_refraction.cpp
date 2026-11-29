#include "khy/Refraction.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

// ENG-F02 part 4: where the scene behind a glass surface is read. The camera
// is at the origin looking along -z; a glass pane 5 m away; a wall 8 m away
// (all the scene image shows, unless a test puts something nearer).

namespace {

struct View {
    glm::mat4 viewProj;
    View() {
        glm::mat4 proj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        proj[1][1] *= -1.0f; // Vulkan's flipped Y
        viewProj = proj * glm::lookAt(glm::vec3(0.0f), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
    }
    glm::vec2 uvOf(const glm::vec3& p) const {
        const glm::vec4 c = viewProj * glm::vec4(p, 1.0f);
        return glm::vec2(c) / c.w * 0.5f + 0.5f;
    }
};

float wall(const glm::vec2&) { return 8.0f; }

} // namespace

TEST(Refraction, FaceOnGlassDoesNotBend) {
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, glm::vec3(0, 0, 1), 1.5f, wall);
    EXPECT_TRUE(s.bent);
    EXPECT_NEAR(s.uv.x, v.uvOf(p).x, 1e-4f);
    EXPECT_NEAR(s.uv.y, v.uvOf(p).y, 1e-4f);
}

TEST(Refraction, TiltedGlassBendsTowardItsInside) {
    // The pane faces the camera turned 30 degrees about y: the ray bends toward -normal, so to the left on screen.
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(std::sin(glm::radians(30.0f)), 0.0f, std::cos(glm::radians(30.0f))));
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, wall);
    EXPECT_TRUE(s.bent);
    EXPECT_LT(s.uv.x, v.uvOf(p).x - 0.01f);
    EXPECT_NEAR(s.uv.y, v.uvOf(p).y, 1e-3f);
}

TEST(Refraction, AirDoesNotBend) {
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(0.5f, 0.0f, 1.0f));
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.0f, wall);
    EXPECT_NEAR(s.uv.x, v.uvOf(p).x, 1e-4f);
}

TEST(Refraction, SomethingInFrontOfTheGlassIsNotSeenThroughIt) {
    // Left of the glass point, a post 3 m away (nearer than the glass): the bent sample lands on it.
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(std::sin(glm::radians(30.0f)), 0.0f, std::cos(glm::radians(30.0f))));
    const float straight = v.uvOf(p).x;
    auto post = [straight](const glm::vec2& uv) { return uv.x < straight - 0.005f ? 3.0f : 8.0f; };
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, post);
    EXPECT_FALSE(s.bent);
    EXPECT_NEAR(s.uv.x, straight, 1e-4f);
}

TEST(Refraction, TheSkyBehindStillBends) {
    // Nothing behind (0 = sky): the ray is followed maxDepth metres.
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(std::sin(glm::radians(30.0f)), 0.0f, std::cos(glm::radians(30.0f))));
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, [](const glm::vec2&) { return 0.0f; });
    EXPECT_TRUE(s.bent);
    EXPECT_LT(s.uv.x, v.uvOf(p).x - 0.005f);
}

TEST(Refraction, AFartherWallBendsMore) {
    const View v;
    const glm::vec3 p(0.0f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(std::sin(glm::radians(30.0f)), 0.0f, std::cos(glm::radians(30.0f))));
    const float closer = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, [](const glm::vec2&) { return 5.5f; }).uv.x;
    const float farther = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, wall).uv.x;
    EXPECT_LT(farther, closer);
}

TEST(Refraction, ABendOffTheScreenIsLeftToRays) {
    // At the left edge of the picture the ray bends further left, off screen: not settled, so KHY traces it.
    const View v;
    const glm::vec3 p(-5.0f * std::tan(glm::radians(30.0f)) * 16.0f / 9.0f + 0.02f, 0.0f, -5.0f);
    const glm::vec3 n = glm::normalize(glm::vec3(std::sin(glm::radians(60.0f)), 0.0f, std::cos(glm::radians(60.0f))));
    const khy::RefractionSample s = khy::refractedSample(v.viewProj, glm::vec3(0.0f), p, n, 1.5f, wall);
    EXPECT_FALSE(s.bent);
    EXPECT_NEAR(s.uv.x, v.uvOf(p).x, 1e-4f);
}

// Task 156k: the town's window glass read frosted from outside up close. The
// body model takes a pane seen at a glancing angle as metres of jelly; a thin
// pane is tinted only over the ray's path inside it (at most 1.34 x its
// thickness for n = 1.5) and loses its two faces' Fresnel share.
TEST(Refraction, ThinPaneTintStaysBoundedAtAGlancingAngle) {
    const glm::vec3 tint(0.60f, 0.79f, 0.83f); // the town glass's tint, linear
    const float density = 0.25f;
    for (float c : { 1.0f, 0.5f, 0.3f, 0.15f, 0.05f }) {
        const float clear = khy::thinPaneTransmittance(glm::vec3(1.0f), 0.0f, c).g; // its reflections alone
        const float tinted = khy::thinPaneTransmittance(tint, density, c).g / clear;
        EXPECT_GE(tinted, std::pow(tint.g, density * 1.35f)) << "cos " << c;
    }
    // The body model at a close glancing look absorbed as if the pane were metres thick.
    const float bodyTint = khy::bodyTransmittance(tint, density, 0.0f, 0.15f).g / khy::bodyTransmittance(glm::vec3(1.0f), 0.0f, 0.0f, 0.15f).g;
    EXPECT_LT(bodyTint, std::pow(tint.g, density * 6.0f));
}

TEST(Refraction, ThinPaneOfClearGlassLosesOnlyItsReflections) {
    const glm::vec3 t = khy::thinPaneTransmittance(glm::vec3(1.0f), 0.0f, 1.0f);
    EXPECT_NEAR(t.r, 0.96f * 0.96f, 1e-4f); // two faces, 4% each
    EXPECT_NEAR(t.r, t.b, 1e-6f);
    // Towards the edge more is reflected: less comes through than face-on.
    const glm::vec3 edge = khy::thinPaneTransmittance(glm::vec3(1.0f), 0.0f, 0.1f);
    EXPECT_LT(edge.r, t.r);
}
