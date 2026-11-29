// The GL tier's liquid (engine/src/FluidDots.h): which particles become spheres, and what they look like.
#include "../engine/src/FluidDots.h"

#include <gtest/gtest.h>

using kke::FluidSurfaceRenderer;

namespace {
const std::vector<FluidSurfaceRenderer::Particle> kThree = {
    { { 1.0f, 2.0f, 3.0f }, 0.1f, { 0.9f, 0.3f, 0.1f }, 0.5f, 0.0f },
    { { 0.0f, 0.0f, 0.0f }, 0.2f, { 1.0f, 0.0f, 0.0f }, 0.0f, 1.0f },
    { { 4.0f, 4.0f, 4.0f }, 0.3f, { 0.0f, 1.0f, 0.0f }, 0.0f, 0.0f },
};
}

TEST(FluidDots, OpaqueLiquidKeepsPlaceSizeColourAndGlow) {
    std::vector<kke::SphereImpostorRenderer::Sphere> out;
    kke::fluidDots({}, kThree, SIZE_MAX, out);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_EQ(out[0].center, kThree[0].center);
    EXPECT_FLOAT_EQ(out[0].radius, 0.1f);
    EXPECT_EQ(out[0].color, kThree[0].color);
    EXPECT_FLOAT_EQ(out[0].glow, 0.5f);
}

TEST(FluidDots, ClearWaterIsBlueFoamWhiteAndNeverGlows) {
    FluidSurfaceRenderer::Settings s;
    s.clearWater = true;
    std::vector<kke::SphereImpostorRenderer::Sphere> out;
    kke::fluidDots(s, kThree, SIZE_MAX, out);
    ASSERT_EQ(out.size(), 3u);
    EXPECT_GT(out[2].color.b, out[2].color.r); // clear: water blue, whatever the particle's colour
    EXPECT_GT(out[1].color.r, 0.9f);           // foam: white
    for (const auto& sphere : out) EXPECT_FLOAT_EQ(sphere.glow, 0.0f);
}

TEST(FluidDots, BuriedParticlesAreLeftOut) {
    std::vector<kke::SphereImpostorRenderer::Sphere> out(7);
    kke::fluidDots({}, kThree, 2, out);
    EXPECT_EQ(out.size(), 2u);
    kke::fluidDots({}, {}, SIZE_MAX, out);
    EXPECT_TRUE(out.empty());
}
