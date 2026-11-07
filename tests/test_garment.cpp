#include "kke/Garment.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

// Sewing patterns (kke/Garment.h): panels cut into even cloth triangles,
// edges that are sewn together getting the same vertices, templates that
// make sense, and patterns that survive a trip through JSON.

namespace {

float triArea2d(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) { return 0.5f * ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)); }

// Smallest angle of a triangle, degrees.
float minAngle(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c) {
    auto ang = [](const glm::vec2& p, const glm::vec2& q, const glm::vec2& r) {
        const glm::vec2 u = glm::normalize(q - p), v = glm::normalize(r - p);
        return glm::degrees(std::acos(std::clamp(glm::dot(u, v), -1.0f, 1.0f)));
    };
    return std::min(ang(a, b, c), std::min(ang(b, c, a), ang(c, a, b)));
}

// Edges used by exactly one triangle: the cut's outline.
std::set<std::pair<uint32_t, uint32_t>> openEdges(const kke::ClothMesh& m) {
    std::map<std::pair<uint32_t, uint32_t>, int> n;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = m.indices[t + size_t(k)], b = m.indices[t + size_t((k + 1) % 3)];
            ++n[{ std::min(a, b), std::max(a, b) }];
        }
    std::set<std::pair<uint32_t, uint32_t>> out;
    for (const auto& [e, c] : n)
        if (c == 1) out.insert(e);
    return out;
}

} // namespace

TEST(Garment, APanelIsCutIntoEvenTriangles) {
    kke::GarmentPattern p;
    kke::PatternPanel r;
    r.name = "square";
    r.outline = { { 0.0f, 0.0f }, { 0.4f, 0.0f }, { 0.4f, 0.3f }, { 0.0f, 0.3f } };
    p.panels.push_back(r);
    const kke::GarmentBuild g = kke::buildGarment(p, 0.02f);
    ASSERT_TRUE(g.problems.empty()) << g.problems.front();
    ASSERT_FALSE(g.mesh.indices.empty());
    float area = 0.0f, worst = 180.0f;
    for (size_t t = 0; t + 2 < g.mesh.indices.size(); t += 3) {
        const glm::vec2 a = g.mesh.uvs[g.mesh.indices[t]], b = g.mesh.uvs[g.mesh.indices[t + 1]], c = g.mesh.uvs[g.mesh.indices[t + 2]];
        const float ar = triArea2d(a, b, c);
        EXPECT_GT(ar, 0.0f) << "every triangle faces out";
        area += ar;
        worst = std::min(worst, minAngle(a, b, c));
    }
    std::printf("%zu vertices, %zu triangles, smallest angle %.1f deg\n", g.mesh.positions.size(), g.mesh.indices.size() / 3, worst);
    EXPECT_NEAR(area, 0.12f, 0.0005f) << "the triangles cover the panel exactly";
    EXPECT_GT(worst, 20.0f) << "no slivers: cloth hangs the same every way";
    // Its outline is the cut's: 2 * (0.4 + 0.3) / 0.02 = 70 open edges, no holes.
    EXPECT_EQ(openEdges(g.mesh).size(), 70u);
    // Placed flat at the origin, facing +Z.
    for (size_t i = 0; i < g.mesh.positions.size(); ++i) {
        EXPECT_NEAR(g.mesh.positions[i].z, 0.0f, 1e-6f);
        EXPECT_NEAR(g.mesh.positions[i].x, g.mesh.uvs[i].x, 1e-6f);
    }
}

TEST(Garment, CurvesBowOutOrIn) {
    kke::PatternPanel r;
    r.outline = { { 0.0f, 0.0f }, { 0.4f, 0.0f }, { 0.4f, 0.3f }, { 0.0f, 0.3f } };
    const float flat = kke::patternArea(r);
    r.curve = { 0.0f, 0.0f, 0.1f, 0.0f }; // the top bows out (up) by 4 cm
    const std::vector<glm::vec2> top = kke::patternEdge(r, 2, 10);
    EXPECT_NEAR(top[5].y, 0.34f, 0.002f);
    EXPECT_NEAR(top.front().x, 0.4f, 1e-6f);
    EXPECT_NEAR(top.back().x, 0.0f, 1e-6f);
    // A parabola's bulge: 2/3 * 0.4 * 0.04 more area.
    EXPECT_NEAR(kke::patternArea(r) - flat, 2.0f / 3.0f * 0.4f * 0.04f, 0.0005f);
    r.curve[2] = -0.1f; // in (a neckline)
    EXPECT_NEAR(kke::patternEdge(r, 2, 10)[5].y, 0.26f, 0.002f);
    // Points evenly along the curve, not bunched at its ends.
    const std::vector<glm::vec2> e = kke::patternEdge(r, 2, 10);
    float lo = 1e9f, hi = 0.0f;
    for (size_t k = 0; k + 1 < e.size(); ++k) {
        lo = std::min(lo, glm::length(e[k + 1] - e[k]));
        hi = std::max(hi, glm::length(e[k + 1] - e[k]));
    }
    EXPECT_LT(hi / lo, 1.05f);
}

TEST(Garment, SeamsSewVertexToVertex) {
    // Two panels whose sewn edges differ in length (one gathers into the
    // other): both get the same number of vertices.
    kke::GarmentPattern p;
    kke::PatternPanel a, b;
    a.name = "a";
    a.outline = { { 0.0f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 0.2f }, { 0.0f, 0.2f } };
    b.name = "b";
    b.outline = { { 0.0f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 0.35f }, { 0.0f, 0.35f } };
    b.position = glm::vec3(0.5f, 0.0f, 0.0f);
    p.panels = { a, b };
    p.seams.push_back({ "a", 1, "b", 3, true });
    const kke::GarmentBuild g = kke::buildGarment(p, 0.02f);
    ASSERT_TRUE(g.problems.empty()) << g.problems.front();
    // The longer edge decides: 0.35 / 0.02 = 17.5 -> 18 steps, 19 pairs.
    ASSERT_EQ(g.stitches.size(), 19u);
    // In order, start to end: a's edge 1 goes up, b's edge 3 goes down,
    // so bottom meets bottom.
    const auto& first = g.stitches.front();
    const uint32_t va = g.panel[first.first] == 0 ? first.first : first.second;
    const uint32_t vb = va == first.first ? first.second : first.first;
    EXPECT_NEAR(g.mesh.uvs[va].y, 0.0f, 1e-5f);
    EXPECT_NEAR(g.mesh.uvs[vb].y, 0.0f, 1e-5f);
    for (const auto& [x, y] : g.stitches) EXPECT_NE(g.panel[x], g.panel[y]);
}

TEST(Garment, TemplatesBuildWithoutProblems) {
    for (const std::string& name : kke::garmentTemplateNames()) {
        const kke::GarmentPattern p = kke::garmentTemplate(name);
        ASSERT_FALSE(p.panels.empty()) << name;
        const kke::GarmentBuild g = kke::buildGarment(p, 0.02f);
        EXPECT_TRUE(g.problems.empty()) << name << ": " << (g.problems.empty() ? "" : g.problems.front());
        EXPECT_FALSE(g.stitches.empty()) << name;
        // Sewn vertices start near each other on these (placed round the
        // body): no stitch longer than the gap between front and back.
        float longest = 0.0f;
        for (const auto& [x, y] : g.stitches) longest = std::max(longest, glm::length(g.mesh.positions[x] - g.mesh.positions[y]));
        std::printf("%s: %zu panels, %zu vertices, %zu triangles, %zu stitches, longest %.2f m\n", name.c_str(), p.panels.size(), g.mesh.positions.size(),
                    g.mesh.indices.size() / 3, g.stitches.size(), longest);
        EXPECT_LT(longest, 0.3f) << name;
    }
    // The tube rolls round to meet itself: its seam starts closed.
    const kke::GarmentBuild tube = kke::buildGarment(kke::garmentTemplate("tube"), 0.02f);
    for (const auto& [x, y] : tube.stitches) EXPECT_LT(glm::length(tube.mesh.positions[x] - tube.mesh.positions[y]), 1e-3f);
    // The T-shirt's front faces forward and its back backward.
    const kke::GarmentBuild tee = kke::buildGarment(kke::garmentTemplate("tshirt"), 0.03f);
    for (size_t i = 0; i < tee.mesh.positions.size(); ++i) EXPECT_EQ(tee.mesh.positions[i].z > 0.0f, tee.panel[i] == 0);
}

TEST(Garment, MistakesAreReportedNotCrashed) {
    kke::GarmentPattern p = kke::garmentTemplate("skirt");
    p.seams.push_back({ "front", 9, "back", 1, true });    // no edge 9
    p.seams.push_back({ "pocket", 0, "back", 1, true });   // no such panel
    kke::PatternPanel cw;
    cw.name = "clockwise";
    cw.outline = { { 0.0f, 0.0f }, { 0.0f, 0.2f }, { 0.2f, 0.2f }, { 0.2f, 0.0f } };
    p.panels.push_back(cw);
    const kke::GarmentBuild g = kke::buildGarment(p, 0.03f);
    EXPECT_EQ(g.problems.size(), 3u);
    for (const std::string& s : g.problems) std::printf("  %s\n", s.c_str());
    EXPECT_FALSE(g.mesh.indices.empty()) << "the good panels are still built";
}

TEST(Garment, JsonRoundTrip) {
    const kke::GarmentPattern p = kke::garmentTemplate("tshirt");
    const std::string text = kke::garmentPatternToJson(p);
    kke::GarmentPattern q;
    std::string error;
    ASSERT_TRUE(kke::garmentPatternFromJson(text, q, &error)) << error;
    EXPECT_EQ(kke::garmentPatternToJson(q), text);
    ASSERT_EQ(q.panels.size(), 2u);
    EXPECT_EQ(q.seams.size(), 6u);
    EXPECT_FALSE(kke::garmentPatternFromJson("{\"panels\": [{\"outline\": [[0, 1, 2]]}]}", q, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(kke::garmentPatternFromJson("not json", q, &error));
}
