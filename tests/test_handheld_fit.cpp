// kke::fitGun / fitBreaker (kke/HandheldFit.h): grips, muzzles and chisel
// tips found on meshes made of boxes the shape of the real thing.
#include "kke/HandheldFit.h"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace {

// The 8 corners of a box, and a few points on its faces (a mesh's vertices).
// A box as a low-poly mesh: 8 corners, 12 triangles; the points a fit
// gets are its corners and points along its edges (kke::edgePoints), as
// Arsenal hands it a pack's meshes.
void box(std::vector<glm::vec3>& out, const glm::vec3& lo, const glm::vec3& hi) {
    std::vector<glm::vec3> v;
    for (int i = 0; i < 8; ++i) v.emplace_back(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
    const std::vector<uint32_t> idx = { 0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1, 2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3 };
    kke::edgePoints(v, idx, 0.01f, out);
}

// A pistol along +z: slide and frame 20 cm long, 3.5 cm tall, the grip
// hanging 11 cm under its back half.
std::vector<glm::vec3> pistol(float flip = 1.0f) {
    std::vector<glm::vec3> p;
    box(p, { -0.015f, 0.0f, -0.1f }, { 0.015f, 0.035f, 0.1f });
    box(p, { -0.016f, -0.11f, -0.1f }, { 0.016f, 0.0f, -0.04f });
    for (glm::vec3& v : p) v.z *= flip;
    return p;
}

// A rifle along -x: barrel 40 cm (2 cm thick), receiver 25 cm, magazine
// under its front, grip behind it, stock 25 cm tall at the back.
std::vector<glm::vec3> rifle() {
    std::vector<glm::vec3> p;
    box(p, { -0.9f, 0.04f, -0.01f }, { -0.5f, 0.06f, 0.01f });   // barrel, muzzle at x = -0.9
    box(p, { -0.5f, 0.02f, -0.025f }, { -0.25f, 0.09f, 0.025f }); // handguard
    box(p, { -0.25f, 0.0f, -0.025f }, { 0.0f, 0.1f, 0.025f });    // receiver
    box(p, { -0.22f, -0.15f, -0.015f }, { -0.15f, 0.0f, 0.015f }); // magazine
    box(p, { -0.06f, -0.11f, -0.015f }, { -0.01f, 0.0f, 0.015f }); // grip
    box(p, { 0.0f, -0.08f, -0.02f }, { 0.25f, 0.1f, 0.02f });     // stock
    return p;
}

} // namespace

TEST(HandheldFit, APistolsMuzzleIsAtTheSlidesFrontAndTheGripUnderItsBack) {
    for (float flip : { 1.0f, -1.0f }) {
        const kke::GunFit f = kke::fitGun(pistol(flip));
        ASSERT_TRUE(f.ok);
        EXPECT_FALSE(f.longGun);
        EXPECT_NEAR(f.forward.z, flip, 1e-5f);
        EXPECT_NEAR(f.muzzle.z, 0.1f * flip, 0.01f);
        EXPECT_NEAR(f.muzzle.y, 0.0175f, 0.01f);
        EXPECT_LT(f.grip.y, 0.0f);                // in the grip, under the frame
        EXPECT_GT(f.grip.y, -0.11f);
        EXPECT_NEAR(f.grip.z, -0.07f * flip, 0.03f); // under the back
    }
}

TEST(HandheldFit, ARiflesGripIsBehindTheMagazineAndTheSupportHandUnderTheHandguard) {
    const kke::GunFit f = kke::fitGun(rifle());
    ASSERT_TRUE(f.ok);
    EXPECT_TRUE(f.longGun);
    EXPECT_NEAR(f.forward.x, -1.0f, 1e-5f);
    EXPECT_NEAR(f.muzzle.x, -0.9f, 0.01f);
    EXPECT_NEAR(f.muzzle.y, 0.05f, 0.015f);
    EXPECT_GT(f.grip.x, -0.12f) << "behind the magazine (x -0.22..-0.15), at the grip (-0.06..-0.01)";
    EXPECT_LT(f.grip.x, 0.0f);
    EXPECT_LT(f.foregrip.x, -0.25f) << "under the handguard or barrel, in front of the receiver";
    EXPECT_GT(f.foregrip.x, -0.7f);
    // Shells come out of the right side: forward x up.
    EXPECT_NEAR(glm::dot(f.right, glm::cross(f.forward, f.up)), 1.0f, 1e-5f);
}

TEST(HandheldFit, EdgePointsFillALongFace) {
    std::vector<glm::vec3> out;
    kke::edgePoints({ glm::vec3(0.0f), glm::vec3(0.25f, 0.0f, 0.0f), glm::vec3(0.0f, 0.1f, 0.0f) }, { 0, 1, 2 }, 0.01f, out);
    int along = 0;
    for (const glm::vec3& p : out)
        if (p.y == 0.0f && p.x > 0.0f && p.x < 0.25f) ++along;
    EXPECT_GE(along, 20); // a point every centimetre along the 25 cm edge
}

TEST(HandheldFit, ABreakersTipIsTheChiselAndItsHandlesTheEndsOfTheBar) {
    std::vector<glm::vec3> body, bit;
    box(body, { -0.08f, 0.25f, -0.08f }, { 0.08f, 0.75f, 0.08f }); // the cylinder
    box(body, { -0.3f, 0.72f, -0.03f }, { 0.3f, 0.78f, 0.03f });   // the T-bar along x
    box(bit, { -0.015f, 0.0f, -0.015f }, { 0.015f, 0.26f, 0.015f }); // the chisel
    const kke::BreakerFit f = kke::fitBreaker(body, bit);
    ASSERT_TRUE(f.ok);
    EXPECT_NEAR(f.tip.y, 0.0f, 1e-4f);
    EXPECT_NEAR(f.tip.x, 0.0f, 0.02f);
    EXPECT_NEAR(std::abs(f.handleAxis.x), 1.0f, 1e-5f);
    EXPECT_NEAR(f.handleLeft.x, -0.23f, 0.06f);
    EXPECT_NEAR(f.handleRight.x, 0.23f, 0.06f);
    EXPECT_NEAR(f.handleLeft.y, 0.75f, 0.04f);
    EXPECT_NEAR(f.height, 0.78f, 1e-3f);
    // Without its own chisel mesh the body's bottom is the tip.
    EXPECT_NEAR(kke::fitBreaker(body).tip.y, 0.25f, 1e-4f);
}
