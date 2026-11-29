#include "khy/Picking.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

TEST(Picking, CenterOfScreenLooksAtTarget) {
    glm::mat4 view = glm::lookAt(glm::vec3(0, 5, 10), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    glm::mat4 proj = khy::engineProjection(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    khy::Ray r = khy::screenToRay({ 640, 360 }, { 1280, 720 }, view, proj);
    glm::vec3 toTarget = glm::normalize(glm::vec3(0, 0, 0) - glm::vec3(0, 5, 10));
    EXPECT_NEAR(glm::dot(r.direction, toTarget), 1.0f, 1e-4f);
    float t = khy::rayPlaneY(r, 0.0f);
    EXPECT_NEAR(glm::length(r.at(t)), 0.0f, 1e-3f);
}

TEST(Picking, TopOfScreenIsUpBottomIsDown) {
    // Guards the Vulkan Y flip: pixel row 0 is the top of the screen.
    glm::mat4 view = glm::lookAt(glm::vec3(0, 0, 10), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    glm::mat4 proj = khy::engineProjection(60.0f, 1.0f, 0.1f, 100.0f);
    khy::Ray top = khy::screenToRay({ 400, 10 }, { 800, 800 }, view, proj);
    khy::Ray bottom = khy::screenToRay({ 400, 790 }, { 800, 800 }, view, proj);
    khy::Ray right = khy::screenToRay({ 790, 400 }, { 800, 800 }, view, proj);
    EXPECT_GT(top.direction.y, 0.1f);
    EXPECT_LT(bottom.direction.y, -0.1f);
    EXPECT_GT(right.direction.x, 0.1f);
}

TEST(Picking, RayPlaneParallelAndBehind) {
    khy::Ray flat{ { 0, 1, 0 }, { 1, 0, 0 } };
    EXPECT_LT(khy::rayPlaneY(flat, 0.0f), 0.0f);
    khy::Ray up{ { 0, 1, 0 }, { 0, 1, 0 } };
    EXPECT_LT(khy::rayPlaneY(up, 0.0f), 0.0f);
}

TEST(Picking, RayAabbHitMissInside) {
    khy::Ray r{ { -5, 0.5f, 0.5f }, { 1, 0, 0 } };
    EXPECT_NEAR(khy::rayAabb(r, { 0, 0, 0 }, { 1, 1, 1 }), 5.0f, 1e-5f);
    khy::Ray miss{ { -5, 2.0f, 0.5f }, { 1, 0, 0 } };
    EXPECT_LT(khy::rayAabb(miss, { 0, 0, 0 }, { 1, 1, 1 }), 0.0f);
    khy::Ray inside{ { 0.5f, 0.5f, 0.5f }, { 0, 0, 1 } };
    EXPECT_FLOAT_EQ(khy::rayAabb(inside, { 0, 0, 0 }, { 1, 1, 1 }), 0.0f);
    khy::Ray away{ { -5, 0.5f, 0.5f }, { -1, 0, 0 } };
    EXPECT_LT(khy::rayAabb(away, { 0, 0, 0 }, { 1, 1, 1 }), 0.0f);
}

TEST(Picking, TransformAabbMatchesCorners) {
    glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(3, 0, 0)), glm::radians(45.0f), glm::vec3(0, 1, 0));
    glm::vec3 mn, mx;
    khy::transformAabb({ -1, 0, -1 }, { 1, 2, 1 }, m, mn, mx);
    float h = std::sqrt(2.0f);
    EXPECT_NEAR(mn.x, 3 - h, 1e-4f);
    EXPECT_NEAR(mx.x, 3 + h, 1e-4f);
    EXPECT_NEAR(mn.y, 0.0f, 1e-5f);
    EXPECT_NEAR(mx.y, 2.0f, 1e-5f);
    EXPECT_NEAR(mx.z, h, 1e-4f);
}

TEST(Picking, SnapTo) {
    EXPECT_FLOAT_EQ(khy::snapTo(1.26f, 0.5f), 1.5f);
    EXPECT_FLOAT_EQ(khy::snapTo(-0.74f, 0.5f), -0.5f);
    EXPECT_FLOAT_EQ(khy::snapTo(1.26f, 0.0f), 1.26f);
}

TEST(Picking, FrustumCullsWhatIsOffScreen) {
    glm::mat4 proj = khy::engineProjection(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    glm::mat4 view = glm::lookAt(glm::vec3(0, 0, 5), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    khy::Frustum f = khy::Frustum::fromViewProj(proj * view);
    EXPECT_TRUE(f.intersectsAabb(glm::vec3(-0.5f), glm::vec3(0.5f)));                       // in front
    EXPECT_FALSE(f.intersectsAabb(glm::vec3(-0.5f, -0.5f, 6.0f), glm::vec3(0.5f, 0.5f, 7.0f))); // behind the camera
    EXPECT_FALSE(f.intersectsAabb(glm::vec3(50.0f, -0.5f, -0.5f), glm::vec3(51.0f, 0.5f, 0.5f))); // far to the right
    EXPECT_FALSE(f.intersectsAabb(glm::vec3(-0.5f, -0.5f, -200.0f), glm::vec3(0.5f, 0.5f, -150.0f))); // beyond far
    EXPECT_TRUE(f.intersectsAabb(glm::vec3(-100.0f, -1.0f, -1.0f), glm::vec3(100.0f, 1.0f, 1.0f)));  // straddles the view
    EXPECT_FALSE(f.intersectsAabb(glm::vec3(-0.5f, 40.0f, -0.5f), glm::vec3(0.5f, 41.0f, 0.5f)));   // above
}

TEST(Picking, TallScreenKeepsTheAngleAcross) {
    // Wide: 60 degrees top to bottom. Tall (a phone upright): 60 degrees
    // left to right, so the view grows upward instead of narrowing.
    const float t = std::tan(glm::radians(30.0f));
    const glm::mat4 wide = khy::engineProjection(60.0f, 16.0f / 9.0f, 0.1f, 100.0f);
    EXPECT_NEAR(-wide[1][1], 1.0f / t, 1e-4f);
    const glm::mat4 tall = khy::engineProjection(60.0f, 9.0f / 20.0f, 0.1f, 100.0f);
    EXPECT_NEAR(tall[0][0], 1.0f / t, 1e-4f);
    EXPECT_LT(-tall[1][1], 1.0f / t); // wider than 60 degrees top to bottom
}
