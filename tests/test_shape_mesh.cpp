// Built-in shapes (khy/ShapeMesh.h, the editor's + Add): each stands on its origin, fills its size, faces outward,
// and its .obj text has every corner and triangle.
#include "khy/ShapeMesh.h"

#include <gtest/gtest.h>

#include <cmath>
#include <sstream>
#include <string>

using namespace khy;

TEST(ShapeMesh, EveryShapeStandsOnItsOriginAndFillsItsSize) {
    for (int k = 0; k < int(shapes::Kind::Count); ++k) {
        const shapes::Kind kind = shapes::Kind(k);
        const glm::vec3 size = kind == shapes::Kind::Plane ? glm::vec3(4.0f, 0.0f, 2.0f) : glm::vec3(2.0f, 3.0f, 1.0f);
        const shapes::Mesh m = shapes::make(kind, size, 16);
        ASSERT_FALSE(m.indices.empty()) << shapes::name(kind);
        EXPECT_EQ(m.indices.size() % 3, 0u);
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const glm::vec3& p : m.positions) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        EXPECT_NEAR(lo.y, 0.0f, 1e-4f) << shapes::name(kind);
        EXPECT_NEAR(hi.x - lo.x, size.x, 1e-3f) << shapes::name(kind);
        EXPECT_NEAR(hi.z - lo.z, size.z, 1e-3f) << shapes::name(kind);
        if (kind != shapes::Kind::Plane) {
            EXPECT_NEAR(hi.y, size.y, 1e-3f) << shapes::name(kind);
        }
        // Triangles face outward: their normal points away from the shape's middle (closed shapes).
        if (kind == shapes::Kind::Plane) continue;
        const glm::vec3 mid = (lo + hi) * 0.5f;
        int outward = 0, tris = 0;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const glm::vec3 a = m.positions[m.indices[i]], b = m.positions[m.indices[i + 1]], c = m.positions[m.indices[i + 2]];
            const glm::vec3 n = glm::cross(b - a, c - a);
            if (glm::dot(n, n) < 1e-12f) continue; // a pole's flat sliver
            ++tris;
            outward += glm::dot(n, (a + b + c) / 3.0f - mid) > 0.0f;
        }
        EXPECT_EQ(outward, tris) << shapes::name(kind);
    }
}

TEST(ShapeMesh, NamesRoundTripAndTheObjHasEveryFace) {
    shapes::Kind k;
    EXPECT_TRUE(shapes::fromName("capsule", k));
    EXPECT_EQ(k, shapes::Kind::Capsule);
    EXPECT_FALSE(shapes::fromName("teapot", k));
    const shapes::Mesh cube = shapes::make(shapes::Kind::Cube, glm::vec3(1.0f));
    const std::string obj = shapes::toObj(cube, "a cube\nsecond line");
    std::istringstream in(obj);
    int v = 0, f = 0, comments = 0;
    for (std::string line; std::getline(in, line);) {
        v += line.rfind("v ", 0) == 0;
        f += line.rfind("f ", 0) == 0;
        comments += line.rfind("# ", 0) == 0;
    }
    EXPECT_EQ(v, 24);   // 6 faces x 4 corners
    EXPECT_EQ(f, 12);   // 6 faces x 2 triangles
    EXPECT_EQ(comments, 2);
}

// Lesson 0c (Kees: "cube, open source, make a triangle"): the triangle is a triangle seen from the front, pushed back
// into a block: 2 end triangles, a bottom and two slopes (8 triangles), its tip in the middle at the top.
TEST(ShapeMesh, ATriangleIsATriangleFromTheFront) {
    shapes::Kind k;
    ASSERT_TRUE(shapes::fromName("triangle", k));
    EXPECT_EQ(k, shapes::Kind::Triangle);
    const shapes::Mesh m = shapes::make(shapes::Kind::Triangle, glm::vec3(2.0f, 1.0f, 3.0f));
    EXPECT_EQ(m.indices.size(), 8u * 3u);
    int tips = 0;
    for (const glm::vec3& p : m.positions) {
        if (p.y > 0.999f) {
            EXPECT_NEAR(p.x, 0.0f, 1e-5f); // only the ridge is at the top, in the middle
            ++tips;
        }
        EXPECT_LE(std::abs(p.x), 1.0f + 1e-5f);
    }
    EXPECT_GE(tips, 2);
    // The front face (z = +1.5) is one triangle: its corners are the two bottom ones and the tip.
    int front = 0;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
        if (m.positions[m.indices[i]].z > 1.49f && m.positions[m.indices[i + 1]].z > 1.49f && m.positions[m.indices[i + 2]].z > 1.49f) ++front;
    EXPECT_EQ(front, 1);
}
