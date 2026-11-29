// khy::MeltPieces: what breaks off a melting block falls, tips and breaks
// up as a rigid body (and khy::MeltVolume's pose, which moves it).
#include "khy/MeltPieces.h"
#include "khy/Steps.h"
#include "khy/MeltVolume.h"
#include "khy/ParticleFluid.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(5.0f, 0.5f, 5.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

// A 60 cm grid of 2.5 cm voxels on the ground, ice that weakens over its last 4 degrees.
khy::MeltVolume block() {
    khy::MeltVolume v(glm::ivec3(24), glm::vec3(-0.3f, 0.0f, -0.3f), 0.025f);
    v.material().meltingPoint = 0.0f;
    v.material().weakening = 4.0f;
    v.material().carriesWeight = false; // these tests cut it themselves
    return v;
}

struct Scene {
    khy::RigidWorld world{ single() };
    khy::MeltVolume vol = block();
    khy::MeltPieces pieces{ world, vol };
    Scene() { ground(world); }
    void run(float seconds) {
        for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, seconds, 1.0f / 60.0f)) {
            vol.collapse(1.0f / 60.0f);
            pieces.step(1.0f / 60.0f, nullptr);
            world.step(1.0f / 60.0f);
            pieces.contacts(world.takeContacts());
        }
    }
};

float tiltDegrees(const glm::mat4& m) {
    const float c = std::clamp(glm::dot(glm::normalize(glm::vec3(m[1])), glm::vec3(0, 1, 0)), -1.0f, 1.0f);
    return glm::degrees(std::acos(c));
}

} // namespace

TEST(MeltPieces, AMovedVolumeAnswersWhereItIsNow) {
    khy::MeltVolume v = block();
    v.fillBox(glm::vec3(-0.1f, 0.0f, -0.05f), glm::vec3(0.1f, 0.1f, 0.05f), -5.0f);
    // Turned a quarter round y and moved a metre along x.
    const glm::mat4 pose = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(1, 0, 0)), glm::radians(90.0f), glm::vec3(0, 1, 0));
    v.setPose(pose);
    // Its long side (x, 20 cm) now runs along world z.
    EXPECT_GT(v.density(glm::vec3(1.0f, 0.05f, 0.08f)), 0.5f);
    EXPECT_LT(v.density(glm::vec3(1.08f, 0.05f, 0.0f)), 0.5f);
    EXPECT_LT(v.density(glm::vec3(0.0f, 0.05f, 0.0f)), 0.5f); // gone from where it was
    glm::vec3 n;
    EXPECT_LT(v.signedDistance(glm::vec3(1.0f, 0.05f, 0.0f), n), 0.0f);
    // Just past its end along world z, the way out is +z.
    EXPECT_GT(v.signedDistance(glm::vec3(1.0f, 0.05f, 0.14f), n), 0.0f);
    EXPECT_GT(n.z, 0.7f) << n.x << " " << n.y << " " << n.z;
}

TEST(MeltPieces, HotLiquidMeltsAPieceWhereverItLies) {
    khy::ParticleFluid::Params fp;
    fp.radius = 0.03f;
    fp.boundsMin = glm::vec3(-3.0f);
    fp.boundsMax = glm::vec3(3.0f);
    khy::ParticleFluid fluid(fp, 200);
    khy::MeltVolume v = block();
    v.fillBox(glm::vec3(-0.1f, 0.0f, -0.1f), glm::vec3(0.1f, 0.1f, 0.1f), -5.0f);
    v.setPose(glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
    // Lava resting on its top, where it is now (a metre over).
    for (int i = 0; i < 9; ++i) fluid.add(glm::vec3(0.95f + 0.05f * float(i % 3), 0.13f, -0.05f + 0.05f * float(i / 3)), glm::vec3(0.0f), 1200.0f, 0);
    v.step(1.0f / 60.0f, fluid);
    EXPECT_GT(v.temperature(glm::vec3(1.0f, 0.09f, 0.0f)), 0.0f) << "the top warms where the lava is";
    EXPECT_LT(v.temperature(glm::vec3(1.0f, 0.01f, 0.0f)), -4.0f) << "the bottom not yet";
}

TEST(MeltPieces, ABarCutLooseOffAnEdgeTipsOverAndFalls) {
    Scene s;
    s.pieces.options.crumble = 0.0f;
    // A pedestal, and a bar resting across its edge on a short neck: most
    // of the bar sticks out past the edge.
    s.vol.fillBox(glm::vec3(-0.3f, 0.0f, -0.1f), glm::vec3(-0.1f, 0.2f, 0.1f), -15.0f);
    s.vol.fillBox(glm::vec3(-0.25f, 0.25f, -0.1f), glm::vec3(0.25f, 0.35f, 0.1f), -15.0f);
    s.vol.fillBox(glm::vec3(-0.2f, 0.2f, -0.05f), glm::vec3(-0.15f, 0.25f, 0.05f), -15.0f);
    s.run(0.5f);
    EXPECT_EQ(s.pieces.count(), 0u) << "joined by its neck, it stands";
    const float before = s.vol.solidAmount();
    // The neck melts away.
    s.vol.carveBox(glm::vec3(-0.21f, 0.2f, -0.06f), glm::vec3(-0.14f, 0.25f, 0.06f));
    const float neck = before - s.vol.solidAmount();
    s.run(1.0f / 60.0f);
    ASSERT_EQ(s.pieces.count(), 1u) << "the bar is a body of its own";
    EXPECT_NEAR(s.vol.solidAmount() + s.pieces.solidAmount(), before - neck, 1e-3f) << "nothing lost handing it over";
    s.run(2.5f);
    ASSERT_EQ(s.pieces.count(), 1u);
    const glm::mat4 m = s.pieces.transform(0);
    const float tilt = tiltDegrees(m);
    // Where its middle ended up.
    const glm::vec3 mid = glm::vec3(m * glm::vec4(0.0f, 0.3f, 0.0f, 1.0f));
    std::printf("[ tip ] tilted %.0f degrees, middle at x %.2f y %.2f\n", double(tilt), double(mid.x), double(mid.y));
    EXPECT_GT(tilt, 30.0f) << "it tipped off the edge, not slid straight down";
    EXPECT_LT(mid.y, 0.2f) << "and came down past the pedestal's top";
    EXPECT_GT(mid.x, -0.1f) << "on the side it stuck out to";
}

TEST(MeltPieces, AHardLandingBreaksAWarmPieceButNotAColdOne) {
    size_t count[2] = { 0, 0 };
    for (int warm = 0; warm < 2; ++warm) {
        Scene s;
        // A slab in the air: it is let go at once and lands from 45 cm (3 m/s).
        s.vol.fillBox(glm::vec3(-0.12f, 0.45f, -0.12f), glm::vec3(0.12f, 0.55f, 0.12f), warm ? -0.5f : -15.0f);
        const float before = s.vol.solidAmount();
        s.run(1.5f);
        count[warm] = s.pieces.count();
        EXPECT_NEAR(s.pieces.solidAmount(), before, 1e-3f) << "breaking up loses nothing";
        if (warm) {
            EXPECT_GE(s.pieces.stats().crumbled, 1u);
        }
    }
    std::printf("[ crumble ] cold: %zu piece(s), warm: %zu\n", count[0], count[1]);
    EXPECT_EQ(count[0], 1u) << "cold ice of this size survives 3 m/s";
    EXPECT_GE(count[1], 2u) << "near melting it breaks apart";
}

TEST(MeltPieces, APieceMeltedThroughTearsInTwo) {
    Scene s;
    s.pieces.options.crumble = 0.0f;
    s.vol.fillBox(glm::vec3(-0.15f, 0.1f, -0.05f), glm::vec3(0.15f, 0.2f, 0.05f), -15.0f);
    s.run(1.0f);
    ASSERT_EQ(s.pieces.count(), 1u);
    // Its middle melts away (in its own grid: wherever it lies now).
    s.pieces.piece(0).carveBox(glm::vec3(-0.03f, 0.0f, -0.2f), glm::vec3(0.03f, 0.5f, 0.2f));
    s.run(0.5f);
    EXPECT_EQ(s.pieces.count(), 2u);
    EXPECT_EQ(s.pieces.stats().torn, 1u);
}

TEST(MeltPieces, ThePiecesAndTheBlockAreOneColliderForTheLiquid) {
    Scene s;
    s.vol.fillBox(glm::vec3(-0.3f, 0.0f, -0.3f), glm::vec3(-0.2f, 0.1f, -0.2f), -15.0f); // stands
    s.vol.fillBox(glm::vec3(0.1f, 0.3f, 0.1f), glm::vec3(0.2f, 0.4f, 0.2f), -15.0f);     // falls
    s.run(1.5f);
    ASSERT_EQ(s.pieces.count(), 1u);
    glm::vec3 n;
    EXPECT_LT(s.pieces.signedDistance(glm::vec3(-0.25f, 0.05f, -0.25f), n), 0.0f) << "inside the block";
    // The piece lies on the ground under where it was.
    const glm::vec3 c = glm::vec3(s.pieces.transform(0) * glm::vec4(0.15f, 0.35f, 0.15f, 1.0f));
    EXPECT_LT(c.y, 0.1f);
    EXPECT_LT(s.pieces.signedDistance(c, n), 0.0f) << "inside the piece, where it lies now";
    EXPECT_GT(s.pieces.signedDistance(glm::vec3(0.15f, 0.35f, 0.15f), n), 0.0f) << "not where it was";
}
