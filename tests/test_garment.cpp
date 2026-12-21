#include "khy/AnimRig.h"
#include "khy/BodyProxies.h"
#include "khy/Garment.h"
#include "khy/Human.h"
#include "khy/HumanPack.h"
#include "khy/ModelAsset.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <set>

// Sewing patterns (khy/Garment.h): panels cut into even cloth triangles,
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
std::set<std::pair<uint32_t, uint32_t>> openEdges(const khy::ClothMesh& m) {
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
    khy::GarmentPattern p;
    khy::PatternPanel r;
    r.name = "square";
    r.outline = { { 0.0f, 0.0f }, { 0.4f, 0.0f }, { 0.4f, 0.3f }, { 0.0f, 0.3f } };
    p.panels.push_back(r);
    const khy::GarmentBuild g = khy::buildGarment(p, 0.02f);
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
    std::printf("%zu vertices, %zu triangles, smallest angle %.1f deg\n", g.mesh.positions.size(), g.mesh.indices.size() / 3, double(worst));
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
    khy::PatternPanel r;
    r.outline = { { 0.0f, 0.0f }, { 0.4f, 0.0f }, { 0.4f, 0.3f }, { 0.0f, 0.3f } };
    const float flat = khy::patternArea(r);
    r.curve = { 0.0f, 0.0f, 0.1f, 0.0f }; // the top bows out (up) by 4 cm
    const std::vector<glm::vec2> top = khy::patternEdge(r, 2, 10);
    EXPECT_NEAR(top[5].y, 0.34f, 0.002f);
    EXPECT_NEAR(top.front().x, 0.4f, 1e-6f);
    EXPECT_NEAR(top.back().x, 0.0f, 1e-6f);
    // A parabola's bulge: 2/3 * 0.4 * 0.04 more area.
    EXPECT_NEAR(khy::patternArea(r) - flat, 2.0f / 3.0f * 0.4f * 0.04f, 0.0005f);
    r.curve[2] = -0.1f; // in (a neckline)
    EXPECT_NEAR(khy::patternEdge(r, 2, 10)[5].y, 0.26f, 0.002f);
    // Points evenly along the curve, not bunched at its ends.
    const std::vector<glm::vec2> e = khy::patternEdge(r, 2, 10);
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
    khy::GarmentPattern p;
    khy::PatternPanel a, b;
    a.name = "a";
    a.outline = { { 0.0f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 0.2f }, { 0.0f, 0.2f } };
    b.name = "b";
    b.outline = { { 0.0f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 0.35f }, { 0.0f, 0.35f } };
    b.position = glm::vec3(0.5f, 0.0f, 0.0f);
    p.panels = { a, b };
    p.seams.push_back({ "a", 1, "b", 3, true });
    const khy::GarmentBuild g = khy::buildGarment(p, 0.02f);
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
    for (const std::string& name : khy::garmentTemplateNames()) {
        const khy::GarmentPattern p = khy::garmentTemplate(name);
        ASSERT_FALSE(p.panels.empty()) << name;
        const khy::GarmentBuild g = khy::buildGarment(p, 0.02f);
        EXPECT_TRUE(g.problems.empty()) << name << ": " << (g.problems.empty() ? "" : g.problems.front());
        EXPECT_FALSE(g.stitches.empty()) << name;
        // Sewn vertices start near each other on these (placed round the
        // body): no stitch longer than the gap between front and back.
        float longest = 0.0f;
        for (const auto& [x, y] : g.stitches) longest = std::max(longest, glm::length(g.mesh.positions[x] - g.mesh.positions[y]));
        std::printf("%s: %zu panels, %zu vertices, %zu triangles, %zu stitches, longest %.2f m\n", name.c_str(), p.panels.size(), g.mesh.positions.size(),
                    g.mesh.indices.size() / 3, g.stitches.size(), double(longest));
        EXPECT_LT(longest, 0.35f) << name;
    }
    // The tube rolls round to meet itself: its seam starts closed.
    const khy::GarmentBuild tube = khy::buildGarment(khy::garmentTemplate("tube"), 0.02f);
    for (const auto& [x, y] : tube.stitches) EXPECT_LT(glm::length(tube.mesh.positions[x] - tube.mesh.positions[y]), 1e-3f);
    // The T-shirt's front faces forward and its back backward.
    const khy::GarmentBuild tee = khy::buildGarment(khy::garmentTemplate("tshirt"), 0.03f);
    for (size_t i = 0; i < tee.mesh.positions.size(); ++i) EXPECT_EQ(tee.mesh.positions[i].z > 0.0f, tee.panel[i] == 0);
}

TEST(Garment, MistakesAreReportedNotCrashed) {
    khy::GarmentPattern p = khy::garmentTemplate("skirt");
    p.seams.push_back({ "front", 9, "back", 1, true });    // no edge 9
    p.seams.push_back({ "pocket", 0, "back", 1, true });   // no such panel
    khy::PatternPanel cw;
    cw.name = "clockwise";
    cw.outline = { { 0.0f, 0.0f }, { 0.0f, 0.2f }, { 0.2f, 0.2f }, { 0.2f, 0.0f } };
    p.panels.push_back(cw);
    const khy::GarmentBuild g = khy::buildGarment(p, 0.03f);
    EXPECT_EQ(g.problems.size(), 3u);
    for (const std::string& s : g.problems) std::printf("  %s\n", s.c_str());
    EXPECT_FALSE(g.mesh.indices.empty()) << "the good panels are still built";
}

TEST(Garment, JsonRoundTrip) {
    const khy::GarmentPattern p = khy::garmentTemplate("tshirt");
    const std::string text = khy::garmentPatternToJson(p);
    khy::GarmentPattern q;
    std::string error;
    ASSERT_TRUE(khy::garmentPatternFromJson(text, q, &error)) << error;
    EXPECT_EQ(khy::garmentPatternToJson(q), text);
    ASSERT_EQ(q.panels.size(), 2u);
    EXPECT_EQ(q.seams.size(), 6u);
    EXPECT_FALSE(khy::garmentPatternFromJson("{\"panels\": [{\"outline\": [[0, 1, 2]]}]}", q, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(khy::garmentPatternFromJson("not json", q, &error));
}

namespace {

// A simple dummy, T-pose: a torso and arms as capsules.
struct Dummy {
    struct Part { glm::vec3 a, b; float r; };
    std::vector<Part> parts = { { { 0.0f, 0.95f, 0.0f }, { 0.0f, 1.36f, 0.0f }, 0.11f }, { { -0.6f, 1.40f, 0.0f }, { 0.6f, 1.40f, 0.0f }, 0.055f } };
    void addTo(khy::RigidWorld& w) const {
        for (const Part& p : parts) {
            khy::RigidWorld::BodyDesc d;
            d.motion = khy::RigidWorld::Motion::Static;
            d.shape = khy::RigidWorld::Shape::Capsule;
            d.clothOnly = true;
            d.radius = p.r;
            d.position = 0.5f * (p.a + p.b);
            d.halfHeight = 0.5f * glm::length(p.b - p.a);
            const glm::vec3 dir = glm::normalize(p.b - p.a);
            const glm::vec3 y(0, 1, 0);
            d.rotation = glm::dot(dir, y) > 0.999f ? glm::quat(1, 0, 0, 0) : glm::angleAxis(std::acos(glm::dot(y, dir)), glm::normalize(glm::cross(y, dir)));
            w.add(d);
        }
    }
    // How far inside the dummy (m, 0 = outside).
    float depth(const glm::vec3& v) const {
        float d = 0.0f;
        for (const Part& p : parts) {
            const glm::vec3 ab = p.b - p.a;
            const float t = std::clamp(glm::dot(v - p.a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
            d = std::max(d, p.r - glm::length(v - (p.a + t * ab)));
        }
        return d;
    }
};

} // namespace

TEST(Garment, ATShirtIsSewnShutRoundTheBody) {
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    const Dummy body;
    body.addTo(w);
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt"), 0.025f);
    ASSERT_TRUE(g.problems.empty());
    float before = 0.0f;
    for (const auto& [a, b] : g.stitches) before = std::max(before, glm::length(g.mesh.positions[a] - g.mesh.positions[b]));
    const std::vector<glm::vec3> p = khy::sewGarment(w, g);
    ASSERT_EQ(p.size(), g.mesh.positions.size());
    float gap = 0.0f, deepest = 0.0f, lowest = 9.0f;
    for (const auto& [a, b] : g.stitches) gap = std::max(gap, glm::length(p[a] - p[b]));
    for (const glm::vec3& v : p) {
        EXPECT_TRUE(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
        deepest = std::max(deepest, body.depth(v));
        lowest = std::min(lowest, v.y);
    }
    // How much the fabric was stretched by being sewn (edge lengths against the flat cut).
    float stretched = 0.0f;
    for (size_t t = 0; t + 2 < g.mesh.indices.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = g.mesh.indices[t + size_t(k)], b = g.mesh.indices[t + size_t((k + 1) % 3)];
            stretched = std::max(stretched, glm::length(p[a] - p[b]) / glm::length(g.mesh.uvs[a] - g.mesh.uvs[b]) - 1.0f);
        }
    std::printf("seams %.0f mm apart before, %.1f mm after; deepest into the body %.1f mm; hem at %.2f m; most stretched edge %+.0f%%\n", double(1000.0f * before),
                double(1000.0f * gap), double(1000.0f * deepest), double(lowest), double(100.0f * stretched));
    EXPECT_LT(gap, 0.01f) << "every seam sewn shut";
    EXPECT_LT(deepest, 0.01f) << "the shirt stays out of the body";
    EXPECT_GT(lowest, 0.75f) << "it hangs on the shoulders, it doesn't fall off";
    // Welded: one mesh, the stitched pairs one vertex each.
    std::vector<uint32_t> remap;
    const khy::ClothMesh shirt = khy::weldGarment(g, p, &remap);
    EXPECT_LT(shirt.positions.size(), g.mesh.positions.size());
    for (const auto& [a, b] : g.stitches) EXPECT_EQ(remap[a], remap[b]);
    // Its only open edges are the hem, the neckline and the two cuffs: 4 holes.
    std::map<std::pair<uint32_t, uint32_t>, int> n;
    for (size_t t = 0; t + 2 < shirt.indices.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = shirt.indices[t + size_t(k)], b = shirt.indices[t + size_t((k + 1) % 3)];
            ++n[{ std::min(a, b), std::max(a, b) }];
        }
    std::map<uint32_t, std::vector<uint32_t>> next;
    for (const auto& [e, c] : n) {
        EXPECT_LE(c, 2) << "no edge in three triangles";
        if (c == 1) {
            next[e.first].push_back(e.second);
            next[e.second].push_back(e.first);
        }
    }
    int loops = 0;
    std::set<uint32_t> seen;
    for (const auto& [v, ns] : next) {
        if (seen.count(v)) continue;
        ++loops;
        std::vector<uint32_t> stack{ v };
        while (!stack.empty()) {
            const uint32_t u = stack.back();
            stack.pop_back();
            if (!seen.insert(u).second) continue;
            for (uint32_t x : next[u]) stack.push_back(x);
        }
    }
    EXPECT_EQ(loops, 4) << "hem, neck, two cuffs";
}

// What a non-tailor turns (room, sleeve length, shirt length, neckline):
// every shirt it gives still sews shut (under a centimetre before the seams
// are welded) and stays out of the body.
TEST(Garment, EveryStyleSewsShut) {
    const Dummy body;
    const khy::GarmentStyle styles[] = { {}, { 0.02f, 0.24f, 0.06f, 0.35f }, { 0.12f, 0.24f, 0.06f, 0.35f }, { 0.06f, 0.08f, 0.06f, 0.35f },
                                         { 0.06f, 0.45f, 0.06f, 0.35f }, { 0.06f, 0.24f, -0.15f, 0.35f }, { 0.06f, 0.24f, 0.2f, 0.0f }, { 0.06f, 0.24f, 0.06f, 0.6f } };
    for (const khy::GarmentStyle& s : styles) {
        khy::RigidWorld::Settings st;
        st.threads = 0;
        khy::RigidWorld w(st);
        body.addTo(w);
        const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt", {}, s), 0.025f);
        ASSERT_TRUE(g.problems.empty());
        khy::SewOptions o;
        o.settle = 0.0f; // the sewing itself: how close the stitches got before welding
        const std::vector<glm::vec3> p = khy::sewGarment(w, g, o);
        float gap = 0.0f, deepest = 0.0f;
        for (const auto& [a, b] : g.stitches) gap = std::max(gap, glm::length(p[a] - p[b]));
        for (const glm::vec3& v : p) deepest = std::max(deepest, body.depth(v));
        std::printf("ease %.2f sleeve %.2f length %+.2f neckline %.2f: seams %.1f mm apart, %.1f mm into the body\n", double(s.ease), double(s.sleeve), double(s.length), double(s.neckline),
                    double(1000.0f * gap), double(1000.0f * deepest));
        EXPECT_LT(gap, 0.01f);
        EXPECT_LT(deepest, 0.01f);
    }
}

TEST(Garment, AShirtCutToAMakeHumanBodyFitsAndHangs) {
    namespace fs = std::filesystem;
    const fs::path path = fs::path(KHY_SOURCE_DIR) / "assets/humans/makehuman.kkhpack";
    if (!fs::exists(path)) GTEST_SKIP() << "assets/humans/makehuman.kkhpack missing";
    const khy::HumanPack pack = khy::HumanPack::load(path.string());
    khy::Human human(pack);
    const khy::Human::Bake bake = human.bake();
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(bake.model, khy::dressingPose(bake.model));
    const khy::BodyMeasures m = khy::measureBody(bake.model, skin);
    std::printf("body %.2f m: neck at %.2f, shoulder %.2f %.2f, arm %.2f long %.3f thick, chest %.2f wide, %.2f..%.2f deep, hips at %.2f\n", double(m.height), double(m.neckY),
                double(m.shoulder.x), double(m.shoulder.y), double(m.armLength), double(m.armRadius), double(2.0f * m.chestHalfWidth), double(m.chestBack),
                double(m.chestFront), double(m.hipY));
    EXPECT_NEAR(m.height, 1.66f, 0.05f);
    EXPECT_GT(m.neckY, m.shoulder.y);
    EXPECT_GT(m.chestHalfWidth, 0.1f);
    EXPECT_LT(m.chestHalfWidth, 0.25f);
    // In the dressing pose the arms point straight out.
    const int wrist = bake.model.findBone("wrist.L");
    const glm::vec3 hand(skin[size_t(wrist)] * glm::inverse(bake.model.bones[size_t(wrist)].inverseBind) * glm::vec4(0, 0, 0, 1));
    EXPECT_NEAR(hand.y, m.shoulder.y, 0.02f);
    EXPECT_NEAR(hand.z, m.shoulder.z, 0.02f);

    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    const std::vector<khy::BodyProxy> proxies = khy::fitBodyProxies(bake.model);
    khy::BodyProxyColliders colliders;
    colliders.create(w, proxies, glm::mat4(1.0f), skin);
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt", m), 0.02f);
    ASSERT_TRUE(g.problems.empty());
    const std::vector<glm::vec3> sewn = khy::sewGarment(w, g);
    float gap = 0.0f;
    for (const auto& [a, b] : g.stitches) gap = std::max(gap, glm::length(sewn[a] - sewn[b]));
    // The welded shirt as Full cloth, hanging on the body for a second.
    khy::ClothDesc d;
    d.mesh = khy::weldGarment(g, sewn);
    d.fabric = khy::clothFabric("cotton");
    const auto shirt = w.addCloth(d);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    std::vector<glm::vec3> p;
    w.clothPositions(shirt, p);
    std::vector<glm::vec3> a(proxies.size()), b(proxies.size());
    for (size_t k = 0; k < proxies.size(); ++k) khy::placeBodyProxy(proxies[k], glm::mat4(1.0f), skin, a[k], b[k]);
    float deepest = 0.0f, lowest = 9.0f;
    for (const glm::vec3& v : p) {
        lowest = std::min(lowest, v.y);
        for (size_t k = 0; k < proxies.size(); ++k) {
            const glm::vec3 ab = b[k] - a[k];
            const float l2 = glm::dot(ab, ab);
            const float t = l2 > 0.0f ? std::clamp(glm::dot(v - a[k], ab) / l2, 0.0f, 1.0f) : 0.0f;
            deepest = std::max(deepest, proxies[k].radius - glm::length(v - (a[k] + t * ab)));
        }
    }
    std::printf("sewn: seams %.1f mm apart; after a second on the body: deepest %.1f mm into it, hem at %.2f m (hips at %.2f)\n", double(1000.0f * gap),
                double(1000.0f * deepest), double(lowest), double(m.hipY));
    EXPECT_LT(gap, 0.01f);
    EXPECT_LT(deepest, 0.01f) << "the shirt stays out of the body";
    EXPECT_GT(lowest, m.hipY - 0.2f) << "it stays on the shoulders";
    colliders.remove(w);
}

TEST(Garment, TheShirtFollowsTheArmsDown) {
    namespace fs = std::filesystem;
    const fs::path path = fs::path(KHY_SOURCE_DIR) / "assets/humans/makehuman.kkhpack";
    if (!fs::exists(path)) GTEST_SKIP() << "assets/humans/makehuman.kkhpack missing";
    const khy::HumanPack pack = khy::HumanPack::load(path.string());
    khy::Human human(pack);
    const khy::Human::Bake bake = human.bake();
    const khy::ModelData& model = bake.model;
    const std::vector<glm::mat4> dressing = khy::dressingPose(model);
    std::vector<glm::mat4> rest;
    rest.reserve(model.bones.size());
    for (const khy::ModelBone& b : model.bones) rest.push_back(b.localRest);
    std::vector<glm::mat4> skin = khy::computeSkinMatrices(model, dressing);
    const khy::BodyMeasures m = khy::measureBody(model, skin);
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    const std::vector<khy::BodyProxy> proxies = khy::fitBodyProxies(model);
    khy::BodyProxyColliders colliders;
    colliders.create(w, proxies, glm::mat4(1.0f), skin);
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt", m), 0.02f);
    const std::vector<glm::vec3> sewn = khy::sewGarment(w, g);
    khy::ClothDesc d;
    d.mesh = khy::weldGarment(g, sewn);
    d.fabric = khy::clothFabric("cotton");
    khy::skinGarment(d, model, dressing);
    ASSERT_EQ(d.skin.size(), d.mesh.positions.size());
    ASSERT_EQ(d.bindPose.size(), model.bones.size());
    const auto shirt = w.addCloth(d);
    // Arms down from the T to the rest pose (MakeHuman's A) in a second, then a second more.
    auto pose = [&](float k) {
        std::vector<glm::mat4> l(rest.size());
        for (size_t i = 0; i < rest.size(); ++i) {
            if (dressing[i] == rest[i]) {
                l[i] = rest[i];
                continue;
            }
            const glm::quat a = glm::quat_cast(glm::mat3(dressing[i])), b = glm::quat_cast(glm::mat3(rest[i]));
            l[i] = glm::mat4_cast(glm::slerp(a, b, k));
            l[i][3] = glm::mix(dressing[i][3], rest[i][3], k);
        }
        return l;
    };
    auto worlds = [&](const std::vector<glm::mat4>& l) {
        std::vector<glm::mat4> wm(l.size());
        for (size_t i = 0; i < l.size(); ++i) wm[i] = model.bones[i].parent >= 0 ? wm[size_t(model.bones[i].parent)] * l[i] : l[i];
        return wm;
    };
    float deepest = 0.0f;
    std::vector<glm::vec3> p, a(proxies.size()), b(proxies.size());
    for (int i = 1; i <= 120; ++i) {
        const float k = std::min(1.0f, float(i) / 60.0f);
        const std::vector<glm::mat4> l = pose(k * k * (3.0f - 2.0f * k));
        skin = khy::computeSkinMatrices(model, l);
        colliders.update(w, glm::mat4(1.0f), skin, 1.0f / 60.0f);
        w.setClothJoints(shirt, worlds(l));
        w.step(1.0f / 60.0f);
        if (i % 10 != 0) continue;
        w.clothPositions(shirt, p);
        for (size_t q = 0; q < proxies.size(); ++q) khy::placeBodyProxy(proxies[q], glm::mat4(1.0f), skin, a[q], b[q]);
        for (const glm::vec3& v : p)
            for (size_t q = 0; q < proxies.size(); ++q) {
                const glm::vec3 ab = b[q] - a[q];
                const float l2 = glm::dot(ab, ab);
                const float t = l2 > 0.0f ? std::clamp(glm::dot(v - a[q], ab) / l2, 0.0f, 1.0f) : 0.0f;
                deepest = std::max(deepest, proxies[q].radius - glm::length(v - (a[q] + t * ab)));
            }
    }
    // Where the sleeves are: their lowest point should now be well under the shoulders.
    float lowestSleeve = 9.0f, lowest = 9.0f;
    for (const glm::vec3& v : p) {
        lowest = std::min(lowest, v.y);
        if (std::fabs(v.x) > m.chestHalfWidth + 0.08f) lowestSleeve = std::min(lowestSleeve, v.y);
    }
    std::printf("arms down: deepest %.1f mm into the body, sleeves down to %.2f m (shoulders %.2f), hem %.2f m\n", double(1000.0f * deepest), double(lowestSleeve),
                double(m.shoulder.y), double(lowest));
    EXPECT_LT(deepest, 0.015f) << "the shirt stays out of the body as the arms come down";
    EXPECT_LT(lowestSleeve, m.shoulder.y - 0.1f) << "the sleeves came down with the arms";
    EXPECT_GT(lowest, m.hipY - 0.25f) << "still on";
    colliders.remove(w);
}

// Welded into one piece to simulate, a garment is still drawn panel by
// panel: each keeps its own uvs up to the seam (with one uv per welded
// vertex, Kees saw the texture smear into a flat band along the side seams).
TEST(Garment, AWeldedShirtIsDrawnWithEachPanelsOwnUvs) {
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt"), 0.025f);
    ASSERT_EQ(g.mesh.uvs.size(), g.mesh.positions.size());
    const khy::ClothMesh m = khy::weldGarment(g, g.mesh.positions);
    ASSERT_EQ(m.drawFrom.size(), g.mesh.positions.size());
    ASSERT_EQ(m.drawUvs.size(), m.drawFrom.size());
    EXPECT_EQ(m.drawIndices.size(), m.indices.size()) << "a drawn triangle for every simulated one";
    for (uint32_t v : m.drawFrom) EXPECT_LT(v, m.positions.size());
    for (size_t t = 0; t < m.indices.size(); ++t) EXPECT_EQ(m.drawFrom[m.drawIndices[t]], m.indices[t]) << "drawn on the same corners";
    // A seam's two sides: welded into one vertex, drawn as two with different uvs.
    int split = 0;
    for (const auto& [a, b] : g.stitches)
        if (m.drawFrom[a] == m.drawFrom[b] && glm::distance(m.drawUvs[a], m.drawUvs[b]) > 1e-4f) ++split;
    EXPECT_GT(split, 10) << "seams keep both panels' uvs";
}

// G716: a seam that stays open is listed by name, not sewn shut silently.
TEST(Garment, AnOpenSeamIsListedByName) {
    khy::GarmentPattern p;
    khy::PatternPanel a, b;
    a.name = "front";
    a.outline = { { 0.0f, 0.0f }, { 0.3f, 0.0f }, { 0.3f, 0.2f }, { 0.0f, 0.2f } };
    b.name = "back";
    b.outline = a.outline;
    b.position = glm::vec3(0.5f, 0.0f, 0.0f);
    p.panels = { a, b };
    p.seams.push_back({ "front", 1, "back", 3, true });
    const khy::GarmentBuild g = khy::buildGarment(p, 0.02f);
    ASSERT_TRUE(g.problems.empty());
    ASSERT_EQ(g.stitchSeam.size(), g.stitches.size());
    ASSERT_EQ(g.seamNames.size(), 1u);
    // Sewn shut: nothing to report.
    std::vector<glm::vec3> shut = g.mesh.positions;
    for (const auto& [x, y] : g.stitches) shut[y] = shut[x];
    EXPECT_TRUE(khy::openStitches(g, shut).empty());
    // One stitch left 107 mm apart (the UBC sleeve's case): the seam is named with its widest gap.
    std::vector<glm::vec3> open = shut;
    open[g.stitches[2].second] += glm::vec3(0.107f, 0.0f, 0.0f);
    const std::vector<std::string> found = khy::openStitches(g, open);
    ASSERT_EQ(found.size(), 1u);
    EXPECT_NE(found[0].find("front:1 - back:3"), std::string::npos) << found[0];
    EXPECT_NE(found[0].find("widest 107 mm"), std::string::npos) << found[0];
    EXPECT_NE(found[0].find("1 of"), std::string::npos) << found[0];
    // A tunable threshold: 120 mm lets it through.
    EXPECT_TRUE(khy::openStitches(g, open, 0.12f).empty());
}

// G712: UAL/UBC bone names (upperarm_l, hand_l, neck_01, thigh_l), and a body facing -Z like UAL's mannequin: the dressing
// pose turns each arm out to the body's own side (its left is -X here), and the measures come in the body's frame.
TEST(Garment, AUalSkeletonFacingBackIsPosedAndMeasured) {
    khy::ModelData model;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        model.bones.push_back(b);
        return int(model.bones.size()) - 1;
    };
    const int root = bone("root", -1, glm::vec3(0.0f));
    const int pelvis = bone("pelvis", root, glm::vec3(0, 1.0f, 0));
    const int spine = bone("spine_01", pelvis, glm::vec3(0, 0.2f, 0));
    bone("neck_01", spine, glm::vec3(0, 0.45f, 0));
    int arm[2], hand[2];
    for (int s = 0; s < 2; ++s) {
        const float x = s == 0 ? -0.18f : 0.18f; // facing -Z, the left is -X
        arm[s] = bone(s == 0 ? "upperarm_l" : "upperarm_r", spine, glm::vec3(x, 0.38f, 0));
        const int fore = bone(s == 0 ? "lowerarm_l" : "lowerarm_r", arm[s], glm::vec3(0, -0.3f, 0)); // hanging down
        hand[s] = bone(s == 0 ? "hand_l" : "hand_r", fore, glm::vec3(0, -0.26f, 0));
        bone(s == 0 ? "thigh_l" : "thigh_r", pelvis, glm::vec3(s == 0 ? -0.1f : 0.1f, -0.05f, 0));
    }
    // Bind pose = rest pose.
    std::vector<glm::mat4> rest;
    rest.reserve(model.bones.size());
    for (const khy::ModelBone& b : model.bones) rest.push_back(b.localRest);
    std::vector<glm::mat4> world(rest.size());
    for (size_t i = 0; i < rest.size(); ++i) world[i] = model.bones[i].parent >= 0 ? world[size_t(model.bones[i].parent)] * rest[i] : rest[i];
    for (size_t i = 0; i < rest.size(); ++i) model.bones[i].inverseBind = glm::inverse(world[i]);
    EXPECT_LT(khy::modelForward(model).z, -0.99f) << "set up facing -Z";

    const std::vector<glm::mat4> pose = khy::dressingPose(model);
    std::vector<glm::mat4> posed(pose.size());
    for (size_t i = 0; i < pose.size(); ++i) posed[i] = model.bones[i].parent >= 0 ? posed[size_t(model.bones[i].parent)] * pose[i] : pose[i];
    for (int s = 0; s < 2; ++s) {
        const glm::vec3 d = glm::normalize(glm::vec3(posed[size_t(hand[s])][3]) - glm::vec3(posed[size_t(arm[s])][3]));
        EXPECT_NEAR(d.x, s == 0 ? -1.0f : 1.0f, 1e-3f) << (s == 0 ? "the left arm points out to the body's left (-X)" : "the right arm to +X");
    }
    const khy::BodyMeasures m = khy::measureBody(model, khy::computeSkinMatrices(model, pose));
    EXPECT_NEAR(m.shoulder.x, 0.18f, 1e-3f) << "the left shoulder at +X in the body's frame (the defaults would be 0.18 too, so also:)";
    EXPECT_NEAR(m.shoulder.y, 1.58f, 1e-3f) << "read from the bones, not the default 1.40";
    EXPECT_NEAR(m.neckY, 1.65f, 1e-3f);
    EXPECT_NEAR(m.hipY, 0.95f, 1e-3f);
    EXPECT_NEAR(m.armLength, 0.56f, 1e-3f);
}

// G712: Quaternius' UBC woman (the jiggle demo's body, on UAL's skeleton) is read: her arms go out level in the dressing
// pose and her measures are a person's, not the defaults.
TEST(Garment, TheUbcBodyIsPosedAndMeasured) {
    namespace fs = std::filesystem;
    const fs::path bodyFile = fs::path(KHY_SOURCE_DIR) / "assets/bodies/ubc_female/Superhero_Female_FullBody.fbx";
    if (!fs::exists(bodyFile)) GTEST_SKIP() << bodyFile << " missing";
    const khy::ModelData body = khy::loadModel(bodyFile.string());
    ASSERT_TRUE(body.isSkinned());
    const std::vector<glm::mat4> skin = khy::computeSkinMatrices(body, khy::dressingPose(body));
    const khy::BodyMeasures m = khy::measureBody(body, skin);
    std::printf("UBC body %.2f m: neck at %.2f, shoulder %.2f %.2f, arm %.2f long %.3f thick, chest %.2f wide, %.2f..%.2f deep, hips at %.2f\n", double(m.height),
                double(m.neckY), double(m.shoulder.x), double(m.shoulder.y), double(m.armLength), double(m.armRadius), double(2.0f * m.chestHalfWidth),
                double(m.chestBack), double(m.chestFront), double(m.hipY));
    EXPECT_GT(m.height, 1.4f);
    EXPECT_LT(m.height, 2.1f);
    EXPECT_GT(m.neckY, m.shoulder.y);
    EXPECT_GT(m.shoulder.y, m.hipY);
    EXPECT_GT(m.shoulder.x, 0.05f) << "her left shoulder on her left (+X in the body's frame)";
    EXPECT_GT(m.chestFront, m.chestBack);
    EXPECT_GT(m.chestHalfWidth, 0.08f);
    EXPECT_LT(m.chestHalfWidth, 0.25f);
    EXPECT_GT(m.armLength, 0.35f);
    // In the dressing pose her left hand is level with her shoulder.
    int wrist = -1;
    for (size_t i = 0; i < body.bones.size(); ++i)
        if (wrist < 0 && khy::canonicalBoneName(body.bones[i].name) == "hand_l") wrist = int(i);
    ASSERT_GE(wrist, 0);
    const glm::vec3 hand(skin[size_t(wrist)] * glm::inverse(body.bones[size_t(wrist)].inverseBind) * glm::vec4(0, 0, 0, 1));
    EXPECT_NEAR(hand.y, m.shoulder.y, 0.03f);
}

// G717: a top-down sewing that leaves a stitch wider than maxOpenGap is sewn again with every seam at once, and the
// tighter of the two is kept. A gap limit no sewing can meet forces the retry here, so both runs happen.
TEST(Garment, AnOpenTopDownSewingIsSewnAgainAllAtOnce) {
    const Dummy body;
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt", {}, {}), 0.025f);
    ASSERT_TRUE(g.problems.empty());
    auto sew = [&](bool topDown, bool retry, float maxGap, bool* allAtOnce) {
        khy::RigidWorld::Settings st;
        st.threads = 0;
        khy::RigidWorld w(st);
        body.addTo(w);
        khy::SewOptions o;
        o.settle = 0.0f;
        o.topDown = topDown;
        o.retryAllAtOnce = retry;
        o.maxOpenGap = maxGap;
        o.sewnAllAtOnce = allAtOnce;
        return khy::widestStitch(g, khy::sewGarment(w, g, o));
    };
    const float topDown = sew(true, false, 0.02f, nullptr);
    const float together = sew(false, false, 0.02f, nullptr);
    bool usedAllAtOnce = false;
    const float kept = sew(true, true, 1e-6f, &usedAllAtOnce);
    std::printf("widest stitch: top-down %.1f mm, all at once %.1f mm, kept %.1f mm (%s)\n", double(1000.0f * topDown), double(1000.0f * together),
                double(1000.0f * kept), usedAllAtOnce ? "all at once" : "top-down");
    // The retry runs in the world the first sewing left (its cloth removed): as good as either alone, within 2 mm.
    EXPECT_LE(kept, topDown + 1e-4f);
    EXPECT_LE(kept, std::min(topDown, together) + 0.002f);
    if (std::fabs(together - topDown) > 0.004f) {
        EXPECT_EQ(usedAllAtOnce, together < topDown);
    }
    // A shirt that sews shut top-down is not sewn twice.
    bool again = true;
    const float shut = sew(true, true, 0.02f, &again);
    if (topDown <= 0.02f) {
        EXPECT_FALSE(again);
        EXPECT_NEAR(shut, topDown, 1e-4f);
    }
}

// G714: a garment nothing holds up (a skirt sewn with no body to rest on, as unskinned shorts) fell in the gravity
// settle; now its waistband is pinned where it was sewn when it drops, and the rest hangs from it.
TEST(Garment, AGarmentNothingHoldsUpKeepsItsWaistbandInTheSettle) {
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("skirt"), 0.03f);
    ASSERT_TRUE(g.problems.empty());
    auto top = [](const std::vector<glm::vec3>& p) {
        float y = -1e30f;
        for (const glm::vec3& v : p) y = std::max(y, v.y);
        return y;
    };
    auto sew = [&](float settle, bool hold, bool* held) {
        khy::RigidWorld::Settings st;
        st.threads = 0;
        khy::RigidWorld w(st);
        khy::SewOptions o;
        o.settle = settle;
        o.holdIfFalls = hold;
        o.heldTop = held;
        return top(khy::sewGarment(w, g, o));
    };
    const float sewn = sew(0.0f, true, nullptr);
    bool fellHeld = true, keptHeld = false;
    const float fell = sew(0.5f, false, &fellHeld);
    const float kept = sew(0.5f, true, &keptHeld);
    std::printf("waistband top: sewn %.3f m, settled free %.3f m, settled held %.3f m\n", double(sewn), double(fell), double(kept));
    EXPECT_FALSE(fellHeld);
    EXPECT_LT(fell, sewn - 0.05f) << "with nothing under it, it falls";
    EXPECT_TRUE(keptHeld);
    EXPECT_NEAR(kept, sewn, 0.01f);
    EXPECT_EQ(khy::garmentTopBand({ { 0, 1.0f, 0 }, { 0, 0.98f, 0 }, { 0, 0.9f, 0 } }, 0.03f), (std::vector<uint32_t>{ 0, 1 }));
}

namespace {
// A flat sheet of n x n squares, `size` m a side, its corner at `at`, facing +y (counter-clockwise seen from above).
void sheet(int n, float size, const glm::vec3& at, std::vector<glm::vec3>& p, std::vector<uint32_t>& idx) {
    p.clear();
    idx.clear();
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) p.push_back(at + glm::vec3(size * float(x) / float(n), 0.0f, size * float(z) / float(n)));
    auto v = [n](int x, int z) { return uint32_t(z * (n + 1) + x); };
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) idx.insert(idx.end(), { v(x, z), v(x, z + 1), v(x + 1, z), v(x + 1, z), v(x, z + 1), v(x + 1, z + 1) });
}
} // namespace

// G729: the under layer's triangles an outer garment covers are hidden (no poke-through); what it leaves bare, or
// what lies further than the reach under it, stays drawn.
TEST(Garment, AnOuterGarmentHidesTheLayerUnderIt) {
    std::vector<glm::vec3> under, outer;
    std::vector<uint32_t> underIdx, outerIdx;
    sheet(8, 0.4f, glm::vec3(0.0f), under, underIdx); // 128 triangles facing up
    // A shirt 2 cm over all of it: everything hidden.
    sheet(4, 0.5f, glm::vec3(-0.05f, 0.02f, -0.05f), outer, outerIdx);
    std::vector<uint8_t> hidden = khy::coveredTriangles(under, underIdx, outer, outerIdx);
    ASSERT_EQ(hidden.size(), 128u);
    EXPECT_EQ(std::count(hidden.begin(), hidden.end(), 1), 128);
    EXPECT_TRUE(khy::withoutTriangles(underIdx, hidden).empty());
    // Over half of it (x 0 .. 0.2): only that half hidden; the triangles the edge crosses stay drawn.
    sheet(4, 0.2f, glm::vec3(0.0f, 0.02f, 0.0f), outer, outerIdx);
    for (glm::vec3& v : outer) v.z *= 2.0f; // 0.2 wide, 0.4 deep
    hidden = khy::coveredTriangles(under, underIdx, outer, outerIdx);
    const long half = std::count(hidden.begin(), hidden.end(), 1);
    EXPECT_GE(half, 56);
    EXPECT_LE(half, 64);
    for (size_t t = 0; t < hidden.size(); ++t) {
        const float x = (under[underIdx[t * 3]].x + under[underIdx[t * 3 + 1]].x + under[underIdx[t * 3 + 2]].x) / 3.0f;
        if (x > 0.21f) {
            EXPECT_EQ(hidden[t], 0) << "triangle " << t << " at x " << x;
        }
    }
    EXPECT_EQ(khy::withoutTriangles(underIdx, hidden).size(), underIdx.size() - size_t(half) * 3u);
    // A coat 8 cm out, past the 5 cm reach: nothing hidden (the gap shows); with a 10 cm reach, all of it.
    sheet(4, 0.5f, glm::vec3(-0.05f, 0.08f, -0.05f), outer, outerIdx);
    hidden = khy::coveredTriangles(under, underIdx, outer, outerIdx);
    EXPECT_EQ(std::count(hidden.begin(), hidden.end(), 1), 0);
    hidden = khy::coveredTriangles(under, underIdx, outer, outerIdx, 0.1f);
    EXPECT_EQ(std::count(hidden.begin(), hidden.end(), 1), 128);
    // Under it, not over it: the outer layer behind the under layer's front hides nothing.
    sheet(4, 0.5f, glm::vec3(-0.05f, -0.02f, -0.05f), outer, outerIdx);
    hidden = khy::coveredTriangles(under, underIdx, outer, outerIdx);
    EXPECT_EQ(std::count(hidden.begin(), hidden.end(), 1), 0);
}

// G715: layer order, ease and back depth are data on each garment (kept in its file), with each layer's usual values,
// so an outfit is dressed inner layers first without hand tuning.
TEST(Garment, EachGarmentCarriesHowItIsWornAmongOthers) {
    // The defaults are what the templates were tuned to: a shirt, 6 cm of room, its back laid 4 cm behind the body.
    const khy::GarmentPattern shirt = khy::garmentTemplate("tshirt");
    EXPECT_EQ(shirt.wear.layer, 1);
    EXPECT_FLOAT_EQ(shirt.wear.ease, 0.06f);
    EXPECT_FLOAT_EQ(shirt.wear.backDepth, 0.04f);
    const khy::BodyMeasures body;
    float backZ = 0.0f;
    for (const khy::PatternPanel& p : shirt.panels)
        if (p.name == "back") backZ = p.position.z;
    EXPECT_NEAR(backZ, 0.5f * (body.chestFront + body.chestBack) - 0.5f * (body.chestFront - body.chestBack) - 0.04f, 1e-6f);
    // Each layer out has 4 to 5 cm more room and a deeper back.
    for (int layer = 1; layer <= 3; ++layer) {
        const khy::GarmentWear in = khy::garmentWearForLayer(layer - 1), out = khy::garmentWearForLayer(layer);
        EXPECT_NEAR(out.ease - in.ease, 0.04f, 0.011f);
        EXPECT_GT(out.backDepth, in.backDepth);
    }
    EXPECT_EQ(khy::garmentWearForLayer(9).layer, 3);
    // A jacket cut from the layer's style: more room, its back further back, and it says so in its file.
    const khy::GarmentPattern jacket = khy::garmentTemplate("tshirt", body, khy::garmentStyleForLayer(2));
    EXPECT_EQ(jacket.wear.layer, 2);
    float jacketBackZ = 0.0f, jacketHalf = 0.0f, shirtHalf = 0.0f;
    for (const khy::PatternPanel& p : jacket.panels)
        if (p.name == "back") jacketBackZ = p.position.z;
    // The body's half width at the hem (gate 38: the widest point of the whole outline is the sleeve's cuff, which a
    // layer's room does not move, so it read 0.42 for both).
    auto hemHalf = [](const khy::PatternPanel& p) {
        float low = 1e9f, half = 0.0f;
        for (const glm::vec2& v : p.outline) low = std::min(low, v.y);
        for (const glm::vec2& v : p.outline)
            if (v.y <= low + 1e-4f) half = std::max(half, std::abs(v.x));
        return half;
    };
    jacketHalf = hemHalf(jacket.panels[0]);
    shirtHalf = hemHalf(shirt.panels[0]);
    EXPECT_LT(jacketBackZ, backZ - 0.02f);
    EXPECT_NEAR(jacketHalf - shirtHalf, khy::garmentWearForLayer(2).ease - shirt.wear.ease, 1e-4f) << "the layer's extra room, each side";
    khy::GarmentPattern read;
    ASSERT_TRUE(khy::garmentPatternFromJson(khy::garmentPatternToJson(jacket), read));
    EXPECT_EQ(read.wear.layer, 2);
    EXPECT_FLOAT_EQ(read.wear.ease, jacket.wear.ease);
    EXPECT_FLOAT_EQ(read.wear.backDepth, jacket.wear.backDepth);
    // An older file with no "wear" is a shirt's.
    ASSERT_TRUE(khy::garmentPatternFromJson("{\"panels\": []}", read));
    EXPECT_EQ(read.wear.layer, 1);
    // Dressing order: inner first, the given order kept within a layer.
    const khy::GarmentPattern pants = khy::garmentTemplate("skirt"), under = khy::garmentTemplate("tube", body, khy::garmentStyleForLayer(0));
    const std::vector<khy::GarmentPattern> outfit = { jacket, shirt, under, pants };
    EXPECT_EQ(khy::dressingOrder(outfit), (std::vector<size_t>{ 2, 1, 3, 0 }));
}
