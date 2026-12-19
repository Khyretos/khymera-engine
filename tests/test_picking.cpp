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

// The editor picks a model by its triangles (tester 19 Dec: grass right behind the player picked the player, whose box
// reaches past its arms): a ray through the triangle meets it at its distance from either side; one past its edge, or
// along it, does not; a ray taken into a scaled model's space keeps the world's distance.
TEST(Picking, RayTriangleMeetsItsFaceAndMissesPastItsEdge) {
    using namespace khy;
    const glm::vec3 a(-1.0f, 0.0f, -5.0f), b(1.0f, 0.0f, -5.0f), c(0.0f, 2.0f, -5.0f);
    Ray r;
    r.origin = glm::vec3(0.0f, 0.5f, 0.0f);
    r.direction = glm::vec3(0.0f, 0.0f, -1.0f);
    EXPECT_NEAR(rayTriangle(r, a, b, c), 5.0f, 1e-5f);
    EXPECT_NEAR(rayTriangle(r, a, c, b), 5.0f, 1e-5f) << "the back face counts too";
    Ray past = r;
    past.origin.x = 0.9f; // inside the triangle's box, outside the triangle (the right edge is at x 0.75 there)
    EXPECT_LT(rayTriangle(past, a, b, c), 0.0f);
    Ray away = r;
    away.direction = glm::vec3(0.0f, 0.0f, 1.0f); // pointing the other way: behind the origin is no hit
    EXPECT_LT(rayTriangle(away, a, b, c), 0.0f);
    Ray along = r;
    along.direction = glm::vec3(1.0f, 0.0f, 0.0f); // in the triangle's plane's direction: parallel
    EXPECT_LT(rayTriangle(along, a, b, c), 0.0f);
    EXPECT_LT(rayTriangle(r, a, a, c), 0.0f) << "no area, no hit";
    // A model scaled 2x: its own space halves the direction, and the distance stays the world's.
    Ray local;
    local.origin = r.origin * 0.5f;
    local.direction = r.direction * 0.5f;
    EXPECT_NEAR(rayTriangle(local, a * 0.5f, b * 0.5f, c * 0.5f), 5.0f, 1e-5f);
}
