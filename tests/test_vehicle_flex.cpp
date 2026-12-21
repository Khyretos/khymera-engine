// Car bodies that dent like metal and tyres that flex (khy/VehicleFlex.h, task 200 step 1): the body cut finer only
// where a dent lands and never opened at a seam, the dent's metal shape and its limit, and the tyre's squash.
#include "khy/VehicleFlex.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using Place = std::tuple<long, long, long>;
Place placeOf(const glm::vec3& p) { return { std::lround(p.x * 1e4f), std::lround(p.y * 1e4f), std::lround(p.z * 1e4f) }; }

// A box from 0 to `size`, flat shaded (each face its own four corners), its first three faces in part 0 and the
// other three in part 1 (as a car's paint and trim are parts of their own that meet).
khy::ModelData flatBox(const glm::vec3& size) {
    const glm::vec3 c[8] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    // Each face counter-clockwise seen from outside.
    const int faces[6][4] = { { 4, 5, 6, 7 }, { 1, 0, 3, 2 }, { 5, 1, 2, 6 }, { 0, 4, 7, 3 }, { 3, 7, 6, 2 }, { 0, 1, 5, 4 } };
    khy::ModelData m;
    m.meshes.resize(2);
    for (int f = 0; f < 6; ++f) {
        khy::ModelMesh& mesh = m.meshes[f < 3 ? 0 : 1];
        const glm::vec3 a = c[faces[f][0]] * size, b = c[faces[f][1]] * size, d = c[faces[f][3]] * size;
        const glm::vec3 n = glm::normalize(glm::cross(b - a, d - a));
        const uint32_t first = uint32_t(mesh.vertices.size());
        for (int k = 0; k < 4; ++k) {
            khy::ModelVertex v;
            v.position = c[faces[f][k]] * size;
            v.normal = n;
            mesh.vertices.push_back(v);
        }
        mesh.indices.insert(mesh.indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
    }
    return m;
}

// Edges, as placed now, whose way back no face has: a crack (or a hole).
size_t openEdges(const khy::DentedBody& body) {
    std::map<std::pair<Place, Place>, int> edges;
    for (const std::vector<glm::vec3>& part : body.positions)
        for (size_t t = 0; t + 2 < part.size(); t += 3)
            for (int e = 0; e < 3; ++e) ++edges[{ placeOf(part[t + size_t(e)]), placeOf(part[t + size_t((e + 1) % 3)]) }];
    size_t open = 0;
    for (const auto& [edge, n] : edges) {
        const auto back = edges.find({ edge.second, edge.first });
        if (back == edges.end() || back->second != n) ++open;
    }
    return open;
}

} // namespace

TEST(VehicleFlex, ADentIsDeepestAtItsMiddleFlatThereAndGoneAtItsRim) {
    EXPECT_FLOAT_EQ(khy::metalDentShape(0.0f, 0.5f), 1.0f);
    EXPECT_FLOAT_EQ(khy::metalDentShape(0.2f, 0.5f), 1.0f) << "a flat bottom over the inner 40%";
    EXPECT_NEAR(khy::metalDentShape(0.35f, 0.5f), 0.5f, 1e-5f);
    EXPECT_FLOAT_EQ(khy::metalDentShape(0.5f, 0.5f), 0.0f);
    EXPECT_FLOAT_EQ(khy::metalDentShape(0.8f, 0.5f), 0.0f);
    float last = 1.0f;
    for (int i = 0; i <= 50; ++i) {
        const float f = khy::metalDentShape(0.01f * float(i), 0.5f);
        EXPECT_LE(f, last + 1e-6f);
        last = f;
    }
}

TEST(VehicleFlex, AMeshIsCutFinerWithoutOpeningItsSeams) {
    // A 1 m square of two triangles, its UVs its place.
    khy::ModelMesh quad;
    for (const glm::vec2 p : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(1, 1), glm::vec2(0, 1) }) {
        khy::ModelVertex v;
        v.position = glm::vec3(p, 0.0f);
        v.normal = glm::vec3(0, 0, 1);
        v.uv = p;
        quad.vertices.push_back(v);
    }
    quad.indices = { 0, 1, 2, 0, 2, 3 };
    const std::vector<khy::ModelVertex> soup = khy::refineToSoup(quad, 0.1f, 100000);
    ASSERT_EQ(soup.size() % 3, 0u);
    EXPECT_GT(soup.size() / 3, 100u);
    float area = 0.0f, longest = 0.0f;
    for (size_t t = 0; t < soup.size(); t += 3) {
        const glm::vec3 n = glm::cross(soup[t + 1].position - soup[t].position, soup[t + 2].position - soup[t].position);
        EXPECT_GT(n.z, 0.0f) << "every piece winds as the square did";
        area += 0.5f * glm::length(n);
        for (int e = 0; e < 3; ++e) longest = std::max(longest, glm::length(soup[t + size_t((e + 1) % 3)].position - soup[t + size_t(e)].position));
    }
    EXPECT_NEAR(area, 1.0f, 1e-4f);
    EXPECT_LE(longest, 0.1f + 1e-5f);
    for (const khy::ModelVertex& v : soup) {
        EXPECT_NEAR(v.uv.x, v.position.x, 1e-5f) << "the picture stays where it was";
        EXPECT_NEAR(v.uv.y, v.position.y, 1e-5f);
    }
    // Past the budget no new long edge is cut.
    EXPECT_LE(khy::refineToSoup(quad, 0.1f, 20).size() / 3, 40u);
}

TEST(VehicleFlex, ABodyIsCutFinerOnlyWhereItIsDentedAndStaysClosed) {
    const glm::vec3 size(1.8f, 1.4f, 4.5f); // a car's box: x across, y up, z along
    const khy::ModelData model = flatBox(size);
    khy::DentedBody body = khy::makeDentedBody(model);
    ASSERT_EQ(body.rest.size(), 2u);
    EXPECT_EQ(body.triangles(), 12u) << "its own triangles until a dent lands";
    EXPECT_EQ(openEdges(body), 0u);
    // A hit in the middle of the left door (the x = 1.8 face, four corners 2 m and more away), pushing in along -x.
    const glm::vec3 hit(1.8f, 0.7f, 2.25f), in(-1.0f, 0.0f, 0.0f);
    ASSERT_TRUE(khy::dentMetal(body, hit, in, 0.05f, 0.4f, 0.2f, 0.07f));
    const size_t after = body.triangles();
    EXPECT_GT(after, 100u) << "cut finer where the dent landed";
    EXPECT_LT(after, 3000u) << "and only there";
    EXPECT_EQ(openEdges(body), 0u) << "no seam opened, also where the two parts meet";
    float deepest = 0.0f;
    for (size_t p = 0; p < body.positions.size(); ++p)
        for (size_t i = 0; i < body.positions[p].size(); ++i) {
            const glm::vec3 now = body.positions[p][i], was = body.rest[p][i].position;
            deepest = std::max(deepest, glm::dot(now - was, in));
            if (glm::length(was - hit) > 0.4f + 1e-4f) { EXPECT_EQ(now, was) << "outside the dent nothing moves"; }
            if (glm::length(was - hit) < 0.15f) { EXPECT_NEAR(glm::dot(now - was, in), 0.05f, 1e-4f) << "its flat bottom"; }
        }
    EXPECT_NEAR(deepest, 0.05f, 1e-4f);
    // On the dent's slope the faces turned with it; far away they face as made.
    bool tilted = false;
    for (size_t p = 0; p < body.positions.size(); ++p)
        for (size_t i = 0; i < body.positions[p].size(); ++i) {
            const float d = glm::length(body.rest[p][i].position - hit);
            const glm::vec3 n = body.normals[p][i];
            EXPECT_NEAR(glm::length(n), 1.0f, 1e-4f);
            if (d > 0.2f && d < 0.35f && std::fabs(body.rest[p][i].position.x - size.x) < 1e-4f && (std::fabs(n.y) > 0.05f || std::fabs(n.z) > 0.05f))
                tilted = true;
            if (d > 1.0f) { EXPECT_EQ(n, body.rest[p][i].normal); }
        }
    EXPECT_TRUE(tilted) << "the dent's slope catches the light";
    // The same place hit again: no more cut there, deeper, but never past the metal's limit.
    for (int i = 0; i < 10; ++i) khy::dentMetal(body, hit + in * 0.05f, in, 0.05f, 0.4f, 0.12f, 0.07f);
    EXPECT_LT(body.triangles(), after + after / 2);
    float most = 0.0f;
    for (size_t p = 0; p < body.positions.size(); ++p)
        for (size_t i = 0; i < body.positions[p].size(); ++i)
            most = std::max(most, glm::length(body.positions[p][i] - body.rest[p][i].position));
    EXPECT_LE(most, 0.12f + 1e-5f);
    EXPECT_GT(most, 0.11f);
    EXPECT_EQ(openEdges(body), 0u);
}

TEST(VehicleFlex, ATyreSquashesUnderItsLoadAndItsAir) {
    const khy::TyreFlex flex;
    EXPECT_NEAR(khy::tyreDeflection(flex, 4000.0f, 2.2f, 0.33f), 4000.0f / 230000.0f, 1e-5f) << "a car's corner: about 2 cm";
    EXPECT_NEAR(khy::tyreDeflection(flex, 4000.0f, 1.1f, 0.33f), 4000.0f / 130000.0f, 1e-5f) << "half the air, more squash";
    EXPECT_NEAR(khy::tyreDeflection(flex, 4000.0f, 0.0f, 0.33f), 0.45f * 0.33f * (1.0f - 0.68f), 1e-5f) << "flat: down to its limit";
    EXPECT_FLOAT_EQ(khy::tyreDeflection(flex, 0.0f, 2.2f, 0.33f), 0.0f) << "in the air";
    khy::TyreFlex twice = flex;
    twice.scale = 2.0f;
    EXPECT_NEAR(khy::tyreDeflection(twice, 4000.0f, 2.2f, 0.33f), 2.0f * 4000.0f / 230000.0f, 1e-5f);
}

TEST(VehicleFlex, ASquashedTyreIsFlatOnTheRoadBulgesAtItsSidesAndKeepsItsRim) {
    // A wheel: the tread a 0.33 m ring 0.2 m wide, the sidewalls at 0.25 and 0.29 m, the rim at 0.2 m (inside 0.68 of it).
    khy::ModelData wheel;
    wheel.meshes.resize(1);
    khy::ModelMesh& m = wheel.meshes[0];
    const int around = 72;
    auto ring = [&](float r, float x) {
        for (int i = 0; i < around; ++i) {
            const float a = 2.0f * glm::pi<float>() * float(i) / float(around);
            khy::ModelVertex v;
            v.position = glm::vec3(x, -r * std::cos(a), r * std::sin(a)); // i = 0 at the bottom
            m.vertices.push_back(v);
        }
    };
    for (const float x : { -0.1f, -0.05f, 0.0f, 0.05f, 0.1f }) ring(0.33f, x);
    for (const float x : { -0.1f, 0.1f }) {
        ring(0.29f, x);
        ring(0.25f, x);
        ring(0.2f, x);
    }
    const khy::WheelShape shape = khy::measureWheel(wheel);
    EXPECT_NEAR(shape.radius, 0.33f, 1e-5f);
    EXPECT_NEAR(shape.halfWidth, 0.1f, 1e-6f);
    const khy::TyreFlex flex;
    std::vector<std::vector<glm::vec3>> squashed, sideways;
    EXPECT_FALSE(khy::flexTyre(wheel, shape, flex, glm::vec3(0, -1, 0), 0.0f, squashed)) << "no load, no squash";
    ASSERT_TRUE(khy::flexTyre(wheel, shape, flex, glm::vec3(0, -1, 0), 0.02f, squashed));
    ASSERT_EQ(squashed.size(), 1u);
    ASSERT_EQ(squashed[0].size(), m.vertices.size());
    float lowest = 0.0f;
    for (size_t i = 0; i < m.vertices.size(); ++i) {
        const glm::vec3 was = m.vertices[i].position, now = squashed[0][i];
        lowest = std::min(lowest, now.y);
        const float r = std::sqrt(was.y * was.y + was.z * was.z);
        if (r < 0.68f * 0.33f) { EXPECT_EQ(now, was) << "the rim keeps its shape"; }
        if (was.y > 0.0f) { EXPECT_EQ(now, was) << "its top half is as made"; }
    }
    EXPECT_NEAR(lowest, -0.31f, 1e-5f) << "nothing of it below the road, the patch on it";
    // The tread's bottom corner sits on the road; the sidewall's, halfway up it, bulges out.
    EXPECT_NEAR(squashed[0][size_t(2 * around)].y, -0.31f, 1e-5f);
    const size_t sidewall = khy::toIndex(5 * around); // ring(0.29, -0.1), its bottom corner
    EXPECT_LT(squashed[0][sidewall].x, -0.105f) << "bulged out along the axle";
    // Which way is down along the axle doesn't matter (camber): the same squash.
    ASSERT_TRUE(khy::flexTyre(wheel, shape, flex, glm::vec3(0.3f, -1, 0), 0.02f, sideways));
    for (size_t i = 0; i < m.vertices.size(); ++i) EXPECT_NEAR(glm::length(sideways[0][i] - squashed[0][i]), 0.0f, 1e-6f);
}
