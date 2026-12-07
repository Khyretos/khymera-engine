// The charge ring's drawing (khy/ui/Ring.h): one smooth band, filled clockwise from the top, with a marked stretch.
#include "khy/ui/Ring.h"

#include <gtest/gtest.h>

#include <cmath>

using khy::ui::Mesh;
using khy::ui::RingLook;

namespace {
// The colours a mesh uses where it is solid (alpha above half of the band's), by vertex.
float solidShare(const Mesh& m, const glm::vec4& colour) {
    int n = 0, all = 0;
    for (const Mesh::Vertex& v : m.vertices) {
        if (v.colour.a <= 0.0f) continue;
        ++all;
        if (glm::length(v.colour - colour) < 1e-4f) ++n;
    }
    return all ? float(n) / float(all) : 0.0f;
}
} // namespace

TEST(UiRing, AnArcIsOneBandWithSoftEdges) {
    Mesh m;
    khy::ui::ringArc(m, glm::vec2(50.0f), 40.0f, 6.0f, 0.0f, 0.25f, glm::vec4(1.0f));
    ASSERT_FALSE(m.vertices.empty());
    ASSERT_EQ(m.vertices.size() % 4, 0u); // four rings of corners per step: clear, solid, solid, clear
    const size_t steps = m.vertices.size() / 4 - 1;
    EXPECT_EQ(m.indices.size(), steps * 3 * 6);
    for (size_t s = 0; s <= steps; ++s) {
        EXPECT_EQ(m.vertices[s * 4 + 0].colour.a, 0.0f);
        EXPECT_EQ(m.vertices[s * 4 + 1].colour.a, 1.0f);
        EXPECT_EQ(m.vertices[s * 4 + 2].colour.a, 1.0f);
        EXPECT_EQ(m.vertices[s * 4 + 3].colour.a, 0.0f);
    }
    // The solid band is the thickness asked for: from 39.5 to 34.5 px with a one-pixel feather.
    EXPECT_NEAR(glm::length(m.vertices[1].at - glm::vec2(50.0f)), 39.5f, 1e-3f);
    EXPECT_NEAR(glm::length(m.vertices[2].at - glm::vec2(50.0f)), 34.5f, 1e-3f);
    for (int i : m.indices) EXPECT_LT(size_t(i), m.vertices.size());
}

TEST(UiRing, ItStartsAtTheTopAndGoesClockwise) {
    Mesh m;
    khy::ui::ringArc(m, glm::vec2(0.0f), 10.0f, 2.0f, 0.0f, 0.25f, glm::vec4(1.0f));
    const glm::vec2 first = m.vertices[1].at, last = m.vertices[m.vertices.size() - 3].at;
    EXPECT_NEAR(first.x, 0.0f, 1e-4f); // the top: y up the screen is negative
    EXPECT_LT(first.y, 0.0f);
    EXPECT_GT(last.x, 0.0f); // a quarter turn later: the right, on screen clockwise
    EXPECT_NEAR(last.y, 0.0f, 1e-4f);
}

TEST(UiRing, NothingIsAddedForAnEmptyArcOrAClearColour) {
    Mesh m;
    khy::ui::ringArc(m, glm::vec2(0.0f), 10.0f, 2.0f, 0.5f, 0.5f, glm::vec4(1.0f));
    khy::ui::ringArc(m, glm::vec2(0.0f), 10.0f, 2.0f, 0.6f, 0.2f, glm::vec4(1.0f));
    khy::ui::ringArc(m, glm::vec2(0.0f), 10.0f, 2.0f, 0.0f, 1.0f, glm::vec4(1.0f, 1.0f, 1.0f, 0.0f));
    khy::ui::ringArc(m, glm::vec2(0.0f), 0.0f, 2.0f, 0.0f, 1.0f, glm::vec4(1.0f));
    EXPECT_TRUE(m.vertices.empty());
    EXPECT_TRUE(m.indices.empty());
}

TEST(UiRing, SmoothAtAnySizeAboutOnePiecePerThreePixels) {
    EXPECT_EQ(khy::ui::ringSegments(1.0f), 24);
    EXPECT_EQ(khy::ui::ringSegments(30.0f), 63); // 188.5 px round
    EXPECT_EQ(khy::ui::ringSegments(1e6f), 512);
    EXPECT_EQ(khy::ui::ringSegments(std::nanf("")), 24);
}

TEST(UiRing, TheFillTheTrackAndTheMarkEachCoverTheirStretch) {
    RingLook look;
    look.value = 0.5f;
    look.markFrom = 0.7f;
    look.markTo = 0.85f;
    Mesh m;
    khy::ui::ringMesh(m, look, glm::vec2(40.0f), 40.0f);
    EXPECT_NEAR(solidShare(m, look.fill), 0.5f, 0.05f);
    EXPECT_NEAR(solidShare(m, look.mark), 0.15f, 0.05f);
    EXPECT_NEAR(solidShare(m, look.track), 0.35f, 0.05f);
}

TEST(UiRing, FilledIntoTheMarkUsesItsOwnColour) {
    RingLook look;
    look.value = 0.8f;
    look.markFrom = 0.7f;
    look.markTo = 0.85f;
    look.markFill = glm::vec4(0.3f, 0.9f, 0.3f, 1.0f);
    Mesh m;
    khy::ui::ringMesh(m, look, glm::vec2(40.0f), 40.0f);
    EXPECT_NEAR(solidShare(m, look.markFill), 0.10f, 0.04f); // 0.7 .. 0.8 filled inside the mark
    EXPECT_NEAR(solidShare(m, look.mark), 0.05f, 0.04f);     // 0.8 .. 0.85 still empty
    EXPECT_NEAR(solidShare(m, look.fill), 0.70f, 0.05f);
}

TEST(UiRing, FullOrEmptyAndOutOfRangeValues) {
    RingLook look;
    look.value = 7.0f;
    Mesh full;
    khy::ui::ringMesh(full, look, glm::vec2(0.0f), 20.0f);
    EXPECT_FLOAT_EQ(solidShare(full, look.fill), 1.0f);
    look.value = std::nanf("");
    Mesh empty;
    khy::ui::ringMesh(empty, look, glm::vec2(0.0f), 20.0f);
    EXPECT_FLOAT_EQ(solidShare(empty, look.track), 1.0f);
}

TEST(UiRing, ColoursAreReadFromHex) {
    glm::vec4 c(0.0f);
    EXPECT_TRUE(khy::ui::parseRingColour("#ffc840", c));
    EXPECT_NEAR(c.r, 1.0f, 1e-4f);
    EXPECT_NEAR(c.g, 200.0f / 255.0f, 1e-4f);
    EXPECT_NEAR(c.a, 1.0f, 1e-4f);
    EXPECT_TRUE(khy::ui::parseRingColour("#00000080", c));
    EXPECT_NEAR(c.a, 128.0f / 255.0f, 1e-4f);
    EXPECT_TRUE(khy::ui::parseRingColour("#f00", c));
    EXPECT_NEAR(c.r, 1.0f, 1e-4f);
    EXPECT_TRUE(khy::ui::parseRingColour("#f008", c));
    EXPECT_NEAR(c.a, 8.0f / 15.0f, 1e-4f);
    const glm::vec4 kept = c;
    for (const char* bad : { "", "red", "#12345", "#ggg", "ffc840", "#" }) {
        EXPECT_FALSE(khy::ui::parseRingColour(bad, c)) << bad;
        EXPECT_EQ(c, kept);
    }
}
