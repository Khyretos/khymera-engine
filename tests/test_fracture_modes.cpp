// Fracture modes (khy/FractureModes.h, Sellán et al. 2023): a pillar with a thin waist breaks at its waist.
#include "khy/FractureModes.h"
#include "khy/MaterialLibrary.h"
#include "khy/RigidFracture.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>

using namespace khy;

namespace {

// A stone pillar: a wide foot, a thin waist low down, a thick column on it, each cut into exact pieces about `chunk` wide.
RigidFracture pillar(float chunk = 0.16f) {
    std::vector<RigidFracture::Material> mats(1);
    structureMaterial("stone", mats[0]);
    std::vector<StructurePart> parts(3);
    parts[0].centre = glm::vec3(0.0f, 0.2f, 0.0f); // the foot
    parts[0].size = glm::vec3(1.0f, 0.4f, 1.0f);
    parts[1].centre = glm::vec3(0.0f, 0.65f, 0.0f); // the waist, low down
    parts[1].size = glm::vec3(0.3f, 0.5f, 0.3f);
    parts[2].centre = glm::vec3(0.0f, 1.6f, 0.0f); // the column on it
    parts[2].size = glm::vec3(0.8f, 1.4f, 0.8f);
    for (size_t i = 0; i < 3; ++i) {
        parts[i].chunk = chunk;
        parts[i].seed = uint32_t(7 + i);
    }
    StructureOptions so;
    so.exact = true;
    so.maxPiecesPerPart = 160;
    return makeStructure(parts, mats, so);
}

} // namespace

TEST(FractureModes, ArePerPieceMassOrthogonalAndNotAShift) {
    RigidFracture f = pillar();
    const auto t0 = std::chrono::steady_clock::now();
    FractureModeOptions o;
    o.count = 8;
    computeFractureModes(f, o);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("[ modes ] %zu pieces, %zu bonds: %zu modes in %.0f ms\n", f.chunks.size(), f.bonds.size(), f.modes.size(), ms);
    ASSERT_EQ(f.modes.size(), 8u);
    double total = 0.0;
    for (const auto& c : f.chunks) total += double(c.volume);
    for (size_t a = 0; a < f.modes.size(); ++a) {
        ASSERT_EQ(f.modes[a].size(), f.chunks.size());
        double shift = 0.0;
        for (size_t i = 0; i < f.chunks.size(); ++i) shift += double(f.chunks[i].volume) / total * double(f.modes[a][i]);
        EXPECT_NEAR(shift, 0.0, 1e-3) << "mode " << a << " moves the whole pillar";
        double na = 0.0;
        for (size_t i = 0; i < f.chunks.size(); ++i) na += double(f.chunks[i].volume) / total * double(f.modes[a][i]) * double(f.modes[a][i]);
        EXPECT_GT(na, 0.0);
        EXPECT_LE(na, 1.0 + 1e-3) << "scaled by how readily it breaks, 1 at most";
        for (size_t b = a + 1; b < f.modes.size(); ++b) {
            double d = 0.0, nb = 0.0;
            for (size_t i = 0; i < f.chunks.size(); ++i) {
                d += double(f.chunks[i].volume) / total * double(f.modes[a][i]) * double(f.modes[b][i]);
                nb += double(f.chunks[i].volume) / total * double(f.modes[b][i]) * double(f.modes[b][i]);
            }
            EXPECT_NEAR(d / std::sqrt(na * nb), 0.0, 2e-2) << a << " " << b;
        }
    }
}

TEST(FractureModes, APillarHitHighBreaksAtItsWaistLowDown) {
    RigidFracture f = pillar();
    computeFractureModes(f);
    ASSERT_FALSE(f.modes.empty());
    // The hit: the side of the top block. Without modes the bonds near the hit take it; with modes, the faults.
    const glm::vec3 hit(0.0f, 2.0f, 0.4f);
    const std::vector<float> jump = fractureModeJumps(f, hit, 0.6f);
    ASSERT_EQ(jump.size(), f.bonds.size());
    size_t open = 0, onShaft = 0, nearHit = 0;
    for (size_t k = 0; k < f.bonds.size(); ++k) {
        if (jump[k] < 0.5f) continue;
        ++open;
        const glm::vec3 c = f.bonds[k].centre;
        if (c.y > 0.35f && c.y < 0.95f && std::fabs(c.x) < 0.2f && std::fabs(c.z) < 0.2f) ++onShaft;
        else if (glm::length(c - hit) < 0.6f) ++nearHit;
    }
    std::printf("[ modes ] %zu bonds open (jump > 0.5): %zu across the waist (its ends too), %zu next to the hit\n", open, onShaft, nearHit);
    EXPECT_GT(open, 0u);
    EXPECT_GE(onShaft * 2, open) << "the pillar's faults are in its thin waist";
}

TEST(FractureModes, DamageBreaksTheWaistNotOnlyWhereHit) {
    RigidFracture plain = pillar();
    RigidFracture moded = pillar();
    computeFractureModes(moded);
    plain.setStrength(1500.0f);
    moded.setStrength(1500.0f);
    const glm::vec3 hit(0.0f, 2.0f, 0.4f); // the column's face, a metre above the waist
    plain.damage(hit, 600.0f, 0.3f);
    moded.damage(hit, 600.0f, 0.3f);
    auto brokenOnShaft = [](const RigidFracture& f) {
        size_t n = 0;
        for (const auto& b : f.bonds)
            if (b.broken() && b.centre.y > 0.35f && b.centre.y < 0.95f && std::fabs(b.centre.x) < 0.2f && std::fabs(b.centre.z) < 0.2f) ++n;
        return n;
    };
    std::printf("[ modes ] broken: %zu (%zu at the waist) without modes, %zu (%zu at the waist) with\n", plain.brokenCount(), brokenOnShaft(plain),
                moded.brokenCount(), brokenOnShaft(moded));
    EXPECT_EQ(brokenOnShaft(plain), 0u);
    EXPECT_GT(brokenOnShaft(moded), 0u);
}

