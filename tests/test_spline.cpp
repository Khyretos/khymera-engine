// Paths and roads as curves (khy/Spline.h, G781): the curve through its points and handles, a point put in without
// bending it, the paths file, the road mesh lying on the ground, the racing game's maths kept exactly, and spline.* in Lua.
#include "TestEnv.h"
#include "khy/ModelAsset.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWater.h"
#include "khy/Spline.h"

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace khy;

namespace {

Spline through(const std::vector<glm::vec3>& pts, float width = 4.0f) {
    Spline s;
    for (const glm::vec3& p : pts) {
        SplinePoint sp;
        sp.at = p;
        sp.width = width;
        s.points.push_back(sp);
    }
    return s;
}

void expectNear(const glm::vec3& a, const glm::vec3& b, float tol = 1e-4f) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

// The racing game's open curve as it was before it moved into the engine (games/racing/src/Track.cpp, smoothOpen): the
// shared catmullRomThrough must give the same points, so the tracks do not change.
std::vector<glm::vec3> oldSmoothOpen(const std::vector<glm::vec3>& pts, float spacing) {
    std::vector<glm::vec3> out;
    const size_t n = pts.size();
    auto at = [&](long i) { return pts[static_cast<size_t>(std::clamp(i, 0L, static_cast<long>(n) - 1))]; };
    auto flat = [](const glm::vec3& v) { return glm::vec2(v.x, v.y); };
    for (size_t i = 0; i + 1 < n; ++i) {
        const long k = static_cast<long>(i);
        glm::vec3 p0 = at(k - 1), p1 = at(k), p2 = at(k + 1), p3 = at(k + 2);
        if (i == 0) p0 = p1 * 2.0f - p2;
        if (i + 2 >= n) p3 = p2 * 2.0f - p1;
        auto knot = [&](const glm::vec3& a, const glm::vec3& b) { return std::sqrt(std::max(glm::length(flat(b) - flat(a)), 1e-3f)); };
        const float t0 = 0.0f, t1 = t0 + knot(p0, p1), t2 = t1 + knot(p1, p2), t3 = t2 + knot(p2, p3);
        const int steps = std::max(4, static_cast<int>(glm::length(flat(p2) - flat(p1)) / spacing));
        for (int s = 0; s < steps; ++s) {
            const float t = t1 + (t2 - t1) * static_cast<float>(s) / static_cast<float>(steps);
            const glm::vec3 a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1;
            const glm::vec3 a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2;
            const glm::vec3 a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3;
            const glm::vec3 b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2;
            const glm::vec3 b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3;
            out.push_back((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2);
        }
    }
    out.push_back(pts.back());
    return out;
}

// The closed loop as Track.cpp had it (smoothLoop, flat points).
std::vector<glm::vec2> oldSmoothLoop(const std::vector<glm::vec2>& pts, float spacing) {
    std::vector<glm::vec2> out;
    const size_t n = pts.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 p0 = pts[(i + n - 1) % n], p1 = pts[i], p2 = pts[(i + 1) % n], p3 = pts[(i + 2) % n];
        auto knot = [](const glm::vec2& a, const glm::vec2& b) { return std::sqrt(std::max(glm::length(b - a), 1e-3f)); };
        const float t0 = 0.0f, t1 = t0 + knot(p0, p1), t2 = t1 + knot(p1, p2), t3 = t2 + knot(p2, p3);
        const int steps = std::max(4, static_cast<int>(glm::length(p2 - p1) / spacing));
        for (int k = 0; k < steps; ++k) {
            const float t = t1 + (t2 - t1) * static_cast<float>(k) / static_cast<float>(steps);
            const glm::vec2 a1 = (t1 - t) / (t1 - t0) * p0 + (t - t0) / (t1 - t0) * p1;
            const glm::vec2 a2 = (t2 - t) / (t2 - t1) * p1 + (t - t1) / (t2 - t1) * p2;
            const glm::vec2 a3 = (t3 - t) / (t3 - t2) * p2 + (t - t2) / (t3 - t2) * p3;
            const glm::vec2 b1 = (t2 - t) / (t2 - t0) * a1 + (t - t0) / (t2 - t0) * a2;
            const glm::vec2 b2 = (t3 - t) / (t3 - t1) * a2 + (t - t1) / (t3 - t1) * a3;
            out.push_back((t2 - t) / (t2 - t1) * b1 + (t - t1) / (t2 - t1) * b2);
        }
    }
    return out;
}

} // namespace

TEST(Spline, AStraightPathIsStraightAndAsLongAsItsPoints) {
    const Spline s = through({ { 0, 0, 0 }, { 10, 0, 0 }, { 20, 0, 0 } });
    EXPECT_EQ(s.segments(), 2u);
    EXPECT_NEAR(s.length(), 20.0f, 0.01f);
    const std::vector<SplineSample> samples = s.sample(1.0f);
    ASSERT_GE(samples.size(), 21u);
    expectNear(samples.front().at, { 0, 0, 0 });
    expectNear(samples.back().at, { 20, 0, 0 });
    EXPECT_NEAR(samples.back().distance, 20.0f, 0.01f);
    for (const SplineSample& one : samples) {
        EXPECT_NEAR(one.at.y, 0.0f, 1e-5f);
        EXPECT_NEAR(one.at.z, 0.0f, 1e-5f);
        EXPECT_NEAR(one.width, 4.0f, 1e-5f);
        expectNear(one.along, { 1, 0, 0 });
    }
    EXPECT_EQ(Spline().segments(), 0u);
    EXPECT_TRUE(through({ { 1, 2, 3 } }).sample(1.0f).empty()); // one point: no curve
}

TEST(Spline, TheCurvePassesThroughItsPointsAndBendsSmoothly) {
    Spline s = through({ { 0, 0, 0 }, { 10, 0, 0 }, { 10, 0, 10 } });
    expectNear(s.pointOn(0, 0.0f), { 0, 0, 0 });
    expectNear(s.pointOn(0, 1.0f), { 10, 0, 0 });
    expectNear(s.pointOn(1, 1.0f), { 10, 0, 10 });
    // A smooth middle point: the curve runs the same way on both sides of it, from the point before towards the one after.
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1, 0, 1));
    expectNear(s.alongOn(0, 1.0f), diagonal, 1e-3f);
    expectNear(s.alongOn(1, 0.0f), diagonal, 1e-3f);
    // Its handles: a third of the way to each neighbour, in that direction.
    EXPECT_NEAR(glm::length(s.handleOut(1)), 10.0f / 3.0f, 1e-4f);
    EXPECT_NEAR(glm::length(s.handleIn(1)), 10.0f / 3.0f, 1e-4f);
    // A handle dragged: the curve leaves the point that way.
    s.points[1].smooth = false;
    s.points[1].handle = glm::vec3(0, 0, 4);
    expectNear(s.alongOn(1, 0.0f), { 0, 0, 1 });
    expectNear(s.handleIn(1), { 0, 0, -4 });
    // Widths blend smoothly between the points.
    s.points[0].width = 2.0f;
    s.points[1].width = 6.0f;
    EXPECT_NEAR(s.widthOn(0, 0.0f), 2.0f, 1e-5f);
    EXPECT_NEAR(s.widthOn(0, 0.5f), 4.0f, 1e-5f);
    EXPECT_NEAR(s.widthOn(0, 1.0f), 6.0f, 1e-5f);
    // A loop comes back to its start.
    Spline loop = through({ { 0, 0, 0 }, { 10, 0, 0 }, { 10, 0, 10 }, { 0, 0, 10 } });
    loop.closed = true;
    EXPECT_EQ(loop.segments(), 4u);
    expectNear(loop.sample(1.0f).back().at, { 0, 0, 0 });
    EXPECT_GT(loop.length(), 41.0f); // round the square through its corners, bulging out a little (about 43.5 m)
    EXPECT_LT(loop.length(), 46.0f);
}

TEST(Spline, APointPutInLeavesTheCurveWhereItWas) {
    Spline s = through({ { 0, 0, 0 }, { 20, 0, 0 } });
    s.points[0].smooth = s.points[1].smooth = false;
    s.points[0].handle = glm::vec3(5, 0, 8);
    s.points[1].handle = glm::vec3(6, 0, 4);
    const glm::vec3 quarter = s.pointOn(0, 0.25f), middle = s.pointOn(0, 0.5f), threeQuarters = s.pointOn(0, 0.75f);
    const size_t at = s.insert(0, 0.5f);
    EXPECT_EQ(at, 1u);
    ASSERT_EQ(s.points.size(), 3u);
    expectNear(s.points[1].at, middle);
    expectNear(s.pointOn(0, 0.5f), quarter, 1e-3f);
    expectNear(s.pointOn(1, 0.5f), threeQuarters, 1e-3f);
    // Smooth points: the new one lies on the curve, its width between theirs.
    Spline w = through({ { 0, 0, 0 }, { 10, 0, 0 }, { 20, 0, 5 } });
    w.points[0].width = 2.0f;
    w.points[1].width = 4.0f;
    const glm::vec3 on = w.pointOn(0, 0.5f);
    const size_t i = w.insert(0, 0.5f);
    expectNear(w.points[i].at, on);
    EXPECT_NEAR(w.points[i].width, 3.0f, 1e-5f);
    EXPECT_TRUE(w.points[i].smooth);
}

TEST(Spline, NearestFindsTheSpotOnTheCurve) {
    const Spline s = through({ { 0, 0, 0 }, { 10, 0, 0 }, { 20, 0, 0 } });
    SplineSample n;
    ASSERT_TRUE(s.nearest({ 13.0f, 0.0f, 3.0f }, n));
    EXPECT_NEAR(n.at.x, 13.0f, 0.2f);
    EXPECT_EQ(n.segment, 1u);
    EXPECT_FALSE(Spline().nearest({ 0, 0, 0 }, n));
}

TEST(Spline, PathsFileKeepsEveryPathAndRefusesABrokenOne) {
    std::vector<NamedSpline> paths(2);
    paths[0].name = "Main street";
    paths[0].spline = through({ { 0, 1, 0 }, { 30, 1.5f, 0 }, { 40, 2, 15 } }, 7.0f);
    paths[0].spline.points[1].smooth = false;
    paths[0].spline.points[1].handle = glm::vec3(3, 0, 1);
    paths[0].spline.baked = "editor#12";
    paths[1].name = "Main street"; // the same name: the second becomes "Main street 2"
    paths[1].spline = through({ { 0, 0, 0 }, { 5, 0, 0 }, { 5, 0, 5 } }, 2.0f);
    paths[1].spline.closed = true;
    paths[1].spline.look = splineLookPreset("pavement");
    paths[1].spline.look.texture = "textures/slabs.png";
    const std::string text = splinesToJson(paths);
    std::vector<NamedSpline> back;
    ASSERT_TRUE(splinesFromJson(text, back));
    ASSERT_EQ(back.size(), 2u);
    EXPECT_EQ(back[0].name, "Main street");
    EXPECT_EQ(back[1].name, "Main street 2");
    EXPECT_EQ(back[0].spline.baked, "editor#12");
    ASSERT_EQ(back[0].spline.points.size(), 3u);
    expectNear(back[0].spline.points[1].at, { 30, 1.5f, 0 });
    EXPECT_FALSE(back[0].spline.points[1].smooth);
    expectNear(back[0].spline.points[1].handle, { 3, 0, 1 });
    EXPECT_TRUE(back[0].spline.points[0].smooth);
    EXPECT_NEAR(back[0].spline.points[2].width, 7.0f, 1e-5f);
    EXPECT_TRUE(back[1].spline.closed);
    EXPECT_EQ(back[1].spline.look.preset, "pavement");
    EXPECT_EQ(back[1].spline.look.texture, "textures/slabs.png");
    EXPECT_NEAR(back[1].spline.look.lift, splineLookPreset("pavement").lift, 1e-5f);
    // Read and written again, the text stays the same (names made unique stay so, numbers do not drift).
    std::vector<NamedSpline> again;
    ASSERT_TRUE(splinesFromJson(splinesToJson(back), again));
    EXPECT_EQ(splinesToJson(again), splinesToJson(back));
    // Broken: false with why, and what was read before stays.
    std::string why;
    EXPECT_FALSE(splinesFromJson("{\"paths\": [{\"name\": \"x\", \"points\": [{\"at\": [1, 2]}]}]}", back, &why));
    EXPECT_NE(why.find("at"), std::string::npos);
    EXPECT_EQ(back.size(), 2u);
    EXPECT_FALSE(splinesFromJson("not json", back, &why));
    // Where a scene keeps them, and a scene with none.
    const std::filesystem::path game = khy_test::ownTemp("spline_paths_game");
    std::filesystem::remove_all(game);
    EXPECT_EQ(scenePathsFile(game, "town").filename().string(), "town.paths.json");
    EXPECT_EQ(scenePathsFile(game, "").filename().string(), "_world.paths.json");
    std::vector<NamedSpline> none(1);
    ASSERT_TRUE(loadScenePaths(scenePathsFile(game, "town"), none));
    EXPECT_TRUE(none.empty());
    std::filesystem::create_directories(game / "paths");
    std::ofstream(scenePathsFile(game, "town")) << text;
    std::vector<NamedSpline> read;
    ASSERT_TRUE(loadScenePaths(scenePathsFile(game, "town"), read));
    EXPECT_EQ(read.size(), 2u);
    std::ofstream(scenePathsFile(game, "bad")) << "{";
    EXPECT_FALSE(loadScenePaths(scenePathsFile(game, "bad"), read, &why));
    EXPECT_NE(why.find("bad.paths.json"), std::string::npos);
    std::filesystem::remove_all(game);
}

TEST(Spline, TheRoadLiesOnTheGroundAsWideAsThePath) {
    Spline s = through({ { 0, 5, 0 }, { 20, 5, 0 } }, 4.0f); // drawn 5 m up; the ground is at 1
    const SplineLook look = s.look;
    int asked = 0;
    const GroundHeight ground = [&](float, float, float& y) {
        ++asked;
        EXPECT_NEAR(y, 5.0f, 1e-4f); // asked near the curve, not from the sky
        y = 1.0f;
        return true;
    };
    const ModelData m = splineRoadMesh(s, ground);
    ASSERT_EQ(m.meshes.size(), 1u);
    ASSERT_EQ(m.materials.size(), 1u);
    EXPECT_GT(asked, 10);
    expectNear(m.materials[0].baseColor, look.colour);
    const ModelMesh& mesh = m.meshes[0];
    ASSERT_FALSE(mesh.indices.empty());
    EXPECT_EQ(mesh.indices.size() % 3, 0u);
    // The top at the ground plus its lift, 4 m across; the edges reach down by the thickness.
    float topY = -1e9f, lowY = 1e9f;
    for (const ModelVertex& v : mesh.vertices) {
        topY = std::max(topY, v.position.y);
        lowY = std::min(lowY, v.position.y);
    }
    EXPECT_NEAR(topY, 1.0f + look.lift, 1e-4f);
    EXPECT_NEAR(lowY, 1.0f + look.lift - look.thickness, 1e-4f);
    EXPECT_NEAR(m.boundsMax.z - m.boundsMin.z, 4.0f, 1e-3f);
    EXPECT_NEAR(m.boundsMin.x, 0.0f, 1e-3f);
    EXPECT_NEAR(m.boundsMax.x, 20.0f, 1e-3f);
    // Every triangle of the top faces the sky.
    size_t up = 0;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const glm::vec3 a = mesh.vertices[mesh.indices[i]].position, b = mesh.vertices[mesh.indices[i + 1]].position,
                        c = mesh.vertices[mesh.indices[i + 2]].position;
        const glm::vec3 n = glm::cross(b - a, c - a);
        if (std::abs(a.y - topY) < 1e-4f && std::abs(b.y - topY) < 1e-4f && std::abs(c.y - topY) < 1e-4f) {
            EXPECT_GT(n.y, 0.0f);
            ++up;
        }
    }
    EXPECT_GT(up, 10u);
    // Not on the ground: on the curve, lifted.
    s.look.followGround = false;
    const ModelData onCurve = splineRoadMesh(s, ground);
    EXPECT_NEAR(onCurve.boundsMax.y, 5.0f + look.lift, 1e-4f);
    EXPECT_NEAR(splineRoadMesh(s).boundsMax.y, 5.0f + look.lift, 1e-4f);
    // No edges asked: only the top.
    s.look.thickness = 0.0f;
    const ModelData flat = splineRoadMesh(s);
    EXPECT_LT(flat.meshes[0].vertices.size(), mesh.vertices.size());
    // Fewer than two points: nothing.
    EXPECT_TRUE(splineRoadMesh(through({ { 0, 0, 0 } })).meshes.empty());
}

namespace {

// Every triangle of a mesh, as its three corners.
std::vector<std::array<glm::vec3, 3>> splineTriangles(const ModelMesh& m) {
    std::vector<std::array<glm::vec3, 3>> out;
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3)
        out.push_back({ m.vertices[m.indices[i]].position, m.vertices[m.indices[i + 1]].position, m.vertices[m.indices[i + 2]].position });
    return out;
}

float splineTopY(const ModelMesh& m) {
    float y = -1e9f;
    for (const auto& t : splineTriangles(m))
        for (const glm::vec3& p : t) y = std::max(y, p.y);
    return y;
}

// a - b in degrees, folded into -180..180.
float splineTurnApart(float a, float b) {
    float d = std::fmod(a - b, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return d;
}

} // namespace

TEST(Spline, AStreetHasAKerbAndAPavementEachSide) {
    Spline s = through({ { 0, 0, 0 }, { 20, 0, 0 } }, 6.0f);
    s.look = splineLookPreset("street");
    ASSERT_GT(s.look.pavement, 0.0f);
    const ModelData m = splineRoadMesh(s);
    ASSERT_EQ(m.meshes.size(), 2u);
    ASSERT_EQ(m.materials.size(), 2u);
    EXPECT_EQ(m.meshes[1].name, "pavement");
    EXPECT_EQ(m.meshes[1].material, 1u);
    expectNear(m.materials[1].baseColor, s.look.pavementColour);
    // The road at its lift, the pavement a kerb higher, out to the pavement's width each side.
    EXPECT_NEAR(splineTopY(m.meshes[0]), s.look.lift, 1e-4f);
    EXPECT_NEAR(splineTopY(m.meshes[1]), s.look.lift + s.look.kerb, 1e-4f);
    EXPECT_NEAR(m.boundsMax.z - m.boundsMin.z, 6.0f + 2.0f * s.look.pavement, 1e-3f);
    EXPECT_NEAR(m.boundsMax.y, s.look.lift + s.look.kerb, 1e-4f);
    // The kerb: upright faces along the road's edges (|z| = 3), facing the road; the pavement's top faces the sky.
    size_t kerb = 0, top = 0;
    for (const auto& t : splineTriangles(m.meshes[1])) {
        const glm::vec3 n = glm::cross(t[1] - t[0], t[2] - t[0]);
        const bool atEdge = std::abs(std::abs(t[0].z) - 3.0f) < 1e-3f && std::abs(std::abs(t[1].z) - 3.0f) < 1e-3f &&
                            std::abs(std::abs(t[2].z) - 3.0f) < 1e-3f;
        if (atEdge && std::abs(n.y) < 1e-4f) {
            EXPECT_LT(n.z * t[0].z, 0.0f); // towards the road
            ++kerb;
        }
        if (std::abs(t[0].y - splineTopY(m.meshes[1])) < 1e-4f && std::abs(t[1].y - t[0].y) < 1e-4f && std::abs(t[2].y - t[0].y) < 1e-4f) {
            EXPECT_GT(n.y, 0.0f);
            ++top;
        }
    }
    EXPECT_GE(kerb, 4u);
    EXPECT_GE(top, 4u);
    // No pavement: one mesh, as before.
    s.look.pavement = 0.0f;
    EXPECT_EQ(splineRoadMesh(s).meshes.size(), 1u);
}

TEST(Spline, AT_JunctionJoinsWithNoOverlap) {
    // A wide street along x and a narrower one coming in from +z, ending on the wide one's middle.
    Spline major = through({ { -30, 0, 0 }, { 30, 0, 0 } }, 8.0f);
    Spline minor = through({ { 0, 0, 30 }, { 0, 0, 0 } }, 4.0f);
    major.look = splineLookPreset("street");
    minor.look = splineLookPreset("street");
    EXPECT_FLOAT_EQ(major.widest(), 8.0f);
    const ModelData minorAlone = splineRoadMesh(minor);
    const ModelData majorAlone = splineRoadMesh(major);
    const ModelData minorMet = splineRoadMesh(minor, {}, { { &major, true } });
    const ModelData majorMet = splineRoadMesh(major, {}, { { &minor, false } });
    // The one giving way stops at the wide road's edge (|z| 4) and lies a little lower, so the two never share a plane.
    EXPECT_NEAR(splineTopY(majorMet.meshes[0]), major.look.lift, 1e-4f);
    EXPECT_LT(splineTopY(minorMet.meshes[0]), major.look.lift - 0.01f);
    EXPECT_LT(minorMet.meshes[0].indices.size(), minorAlone.meshes[0].indices.size());
    float reach = 1e9f;
    for (const auto& t : splineTriangles(minorMet.meshes[0])) {
        const float far = std::max({ std::abs(t[0].z), std::abs(t[1].z), std::abs(t[2].z) });
        EXPECT_GT(far, 3.9f) << "a bit of the narrow road lies inside the wide one";
        for (const glm::vec3& p : t) reach = std::min(reach, std::abs(p.z));
    }
    EXPECT_LE(reach, 4.0f + 1e-3f) << "the narrow road stops short of the wide one (a gap)";
    // The wide road's pavement opens where the narrow road comes in (|x| < 2 at z 4..6), and stays shut on the other side.
    auto pavementAt = [](const ModelData& m, float x, float z) {
        for (const auto& t : splineTriangles(m.meshes[1])) {
            const glm::vec3 c = (t[0] + t[1] + t[2]) / 3.0f;
            if (std::abs(c.x - x) < 1.5f && std::abs(c.z - z) < 1.0f) return true;
        }
        return false;
    };
    EXPECT_TRUE(pavementAt(majorAlone, 0.0f, 5.0f));
    EXPECT_FALSE(pavementAt(majorMet, 0.0f, 5.0f));
    EXPECT_TRUE(pavementAt(majorMet, 0.0f, -5.0f));
    EXPECT_TRUE(pavementAt(majorMet, 10.0f, 5.0f));
    // The narrow road's pavement stops at the wide road's pavement edge (|z| 6): nothing of it on the wide road.
    ASSERT_EQ(minorMet.meshes.size(), 2u);
    for (const auto& t : splineTriangles(minorMet.meshes[1]))
        for (const glm::vec3& p : t) EXPECT_GT(std::abs(p.z), 5.9f);
    EXPECT_TRUE(pavementAt(minorMet, 3.0f, 10.0f));
    // A road given itself, or one with no points, changes nothing.
    EXPECT_EQ(splineRoadMesh(minor, {}, { { &minor, true }, { nullptr, true } }).meshes[0].indices.size(), minorAlone.meshes[0].indices.size());
}

TEST(Spline, PropsStandInRowsAlongThePath) {
    Spline s = through({ { 0, 0, 0 }, { 45, 0, 0 } }, 6.0f);
    s.look = splineLookPreset("street"); // 2 m pavement each side
    SplineProps row;
    row.asset = "POLYGON_Town/SM_Prop_LightPole_01";
    row.spacing = 10.0f;
    row.offset = 0.5f;
    row.turn = 90.0f;
    const GroundHeight ground = [](float, float, float& y) {
        y = 2.0f;
        return true;
    };
    const std::vector<SplinePlace> both = splinePropPlaces(s, row, ground);
    ASSERT_EQ(both.size(), 10u); // at 0, 10, 20, 30, 40 m, each side
    for (const SplinePlace& p : both) {
        EXPECT_NEAR(p.at.y, 2.0f, 1e-5f);
        // Out past the road (3 m) and its pavement (2 m) by the offset: left of +x is -z.
        EXPECT_NEAR(p.at.z, p.side < 0 ? -5.5f : 5.5f, 1e-3f);
        // Turned 90 from facing along: each faces the road (yaw 0 faces -z).
        EXPECT_NEAR(splineTurnApart(p.yawDegrees, p.side < 0 ? 180.0f : 0.0f), 0.0f, 1e-2f);
    }
    EXPECT_NEAR(both[2].at.x, 10.0f, 1e-2f);
    row.side = "left";
    row.startAt = 5.0f;
    const std::vector<SplinePlace> left = splinePropPlaces(s, row, {});
    ASSERT_EQ(left.size(), 5u); // 5, 15, 25, 35, 45
    for (const SplinePlace& p : left) {
        EXPECT_EQ(p.side, -1);
        EXPECT_LT(p.at.z, 0.0f);
    }
    EXPECT_NEAR(left[0].at.x, 5.0f, 1e-2f);
    // A random turn: within its reach, the same every time for one seed, another for another seed.
    row.randomTurn = 20.0f;
    const std::vector<SplinePlace> a = splinePropPlaces(s, row, {}), again = splinePropPlaces(s, row, {});
    row.seed = 7;
    const std::vector<SplinePlace> other = splinePropPlaces(s, row, {});
    ASSERT_EQ(a.size(), left.size());
    bool differs = false;
    for (size_t i = 0; i < a.size(); ++i) {
        EXPECT_LE(std::abs(splineTurnApart(a[i].yawDegrees, left[i].yawDegrees)), 20.0f + 1e-3f);
        EXPECT_FLOAT_EQ(a[i].yawDegrees, again[i].yawDegrees);
        differs = differs || std::abs(splineTurnApart(a[i].yawDegrees, other[i].yawDegrees)) > 0.5f;
    }
    EXPECT_TRUE(differs);
    // Nothing for a path of one point or a spacing of nothing.
    EXPECT_TRUE(splinePropPlaces(through({ { 0, 0, 0 } }), row, {}).empty());
    row.spacing = 0.0f;
    EXPECT_TRUE(splinePropPlaces(s, row, {}).empty());
}

TEST(Spline, PathsFileKeepsPavementsAndRowsOfProps) {
    std::vector<NamedSpline> paths(1);
    paths[0].name = "High street";
    paths[0].spline = through({ { 0, 0, 0 }, { 30, 0, 0 } }, 7.0f);
    paths[0].spline.look = splineLookPreset("street");
    paths[0].spline.look.kerb = 0.15f;
    paths[0].spline.look.pavementColour = glm::vec3(0.6f, 0.5f, 0.4f);
    SplineProps row;
    row.asset = "POLYGON_Town/SM_Prop_LightPole_01";
    row.spacing = 14.0f;
    row.offset = -0.25f;
    row.startAt = 3.0f;
    row.side = "right";
    row.turn = 90.0f;
    row.randomTurn = 5.0f;
    row.seed = 42;
    row.placed = { "editor#3", "editor#4" };
    paths[0].spline.props.push_back(row);
    std::vector<NamedSpline> back;
    ASSERT_TRUE(splinesFromJson(splinesToJson(paths), back));
    ASSERT_EQ(back.size(), 1u);
    const Spline& s = back[0].spline;
    EXPECT_NEAR(s.look.pavement, 2.0f, 1e-5f);
    EXPECT_NEAR(s.look.kerb, 0.15f, 1e-5f);
    expectNear(s.look.pavementColour, { 0.6f, 0.5f, 0.4f });
    ASSERT_EQ(s.props.size(), 1u);
    const SplineProps& r = s.props[0];
    EXPECT_EQ(r.asset, row.asset);
    EXPECT_NEAR(r.spacing, 14.0f, 1e-5f);
    EXPECT_NEAR(r.offset, -0.25f, 1e-5f);
    EXPECT_NEAR(r.startAt, 3.0f, 1e-5f);
    EXPECT_EQ(r.side, "right");
    EXPECT_NEAR(r.turn, 90.0f, 1e-5f);
    EXPECT_NEAR(r.randomTurn, 5.0f, 1e-5f);
    EXPECT_EQ(r.seed, 42u);
    EXPECT_EQ(r.placed, row.placed);
    // A street with its pavement taken away stays without one (not the preset's 2 m again).
    paths[0].spline.look.pavement = 0.0f;
    ASSERT_TRUE(splinesFromJson(splinesToJson(paths), back));
    EXPECT_EQ(back[0].spline.look.pavement, 0.0f);
    // A row that is not an object, or a side that is not one: refused, or read as both.
    std::string why;
    EXPECT_FALSE(splinesFromJson("{\"paths\": [{\"name\": \"x\", \"points\": [], \"props\": [3]}]}", back, &why));
    EXPECT_NE(why.find("props"), std::string::npos);
    ASSERT_TRUE(splinesFromJson("{\"paths\": [{\"name\": \"x\", \"points\": [], \"props\": [{\"side\": \"up\"}]}]}", back));
    EXPECT_EQ(back[0].spline.props[0].side, "both");
}

TEST(Spline, TagsAreReadAsWordsAndKeptInThePathsFile) {
    EXPECT_EQ(splineTagsFromText("ai_road, patrol  ai_road;;race"), (std::vector<std::string>{ "ai_road", "patrol", "race" }));
    EXPECT_TRUE(splineTagsFromText(" , ").empty());
    EXPECT_EQ(splineTagsText({ "ai_road", "patrol" }), "ai_road, patrol");
    std::vector<NamedSpline> paths(2);
    paths[0].name = "Ring road";
    paths[0].spline = through({ { 0, 0, 0 }, { 10, 0, 0 } });
    paths[0].spline.tags = { "ai_road", "race" };
    paths[1].name = "Footpath";
    paths[1].spline = through({ { 0, 0, 5 }, { 10, 0, 5 } });
    std::vector<NamedSpline> back;
    ASSERT_TRUE(splinesFromJson(splinesToJson(paths), back));
    EXPECT_EQ(back[0].spline.tags, paths[0].spline.tags);
    EXPECT_TRUE(back[0].spline.hasTag("race"));
    EXPECT_FALSE(back[0].spline.hasTag("patrol"));
    EXPECT_TRUE(back[1].spline.tags.empty());
    EXPECT_EQ(splinesToJson(paths).find("\"tags\": []"), std::string::npos) << "no tags, no list";
    // Repeats and empty words read once; a list that is not words refused.
    ASSERT_TRUE(splinesFromJson("{\"paths\": [{\"name\": \"x\", \"points\": [], \"tags\": [\"a\", \"\", \"a\", \"b\"]}]}", back));
    EXPECT_EQ(back[0].spline.tags, (std::vector<std::string>{ "a", "b" }));
    std::string why;
    EXPECT_FALSE(splinesFromJson("{\"paths\": [{\"name\": \"x\", \"points\": [], \"tags\": [1]}]}", back, &why));
    EXPECT_NE(why.find("tag"), std::string::npos);
}

TEST(Spline, ARetainingWallStandsFromUnderTheGroundToItsHeight) {
    Spline s = through({ { 0, 3, 0 }, { 12, 3, 0 } }, 4.0f);
    s.look = splineLookPreset("wall");
    ASSERT_TRUE(s.isWall());
    for (SplinePoint& p : s.points) p.width = 0.5f; // as the panel makes a wall of a road
    const GroundHeight ground = [](float, float, float& y) {
        y = 1.0f; // the low side's ground, 2 m under the curve
        return true;
    };
    const ModelData m = splineWallMesh(s, ground);
    ASSERT_EQ(m.meshes.size(), 1u);
    ASSERT_EQ(m.materials.size(), 1u);
    expectNear(m.materials[0].baseColor, s.look.colour);
    // Top at the curve plus its height (a level wall), bottom its footing under the ground, as thick as the path is wide.
    EXPECT_NEAR(m.boundsMax.y, 3.0f + s.look.height, 1e-4f);
    EXPECT_NEAR(m.boundsMin.y, 1.0f - s.look.thickness, 1e-4f);
    EXPECT_NEAR(m.boundsMax.z - m.boundsMin.z, 0.5f, 1e-3f);
    EXPECT_NEAR(m.boundsMax.x - m.boundsMin.x, 12.0f, 1e-3f);
    // Closed: the top faces up, the two long faces face out, the ends face along.
    size_t up = 0, sides = 0, ends = 0;
    for (const auto& t : splineTriangles(m.meshes[0])) {
        const glm::vec3 n = glm::normalize(glm::cross(t[1] - t[0], t[2] - t[0]));
        const glm::vec3 c = (t[0] + t[1] + t[2]) / 3.0f;
        if (n.y > 0.99f) ++up;
        else if (std::abs(n.z) > 0.99f) {
            EXPECT_GT(n.z * c.z, 0.0f) << "a long face looks into the wall";
            ++sides;
        } else if (std::abs(n.x) > 0.99f) {
            EXPECT_GT(n.x * (c.x - 6.0f), 0.0f) << "an end looks into the wall";
            ++ends;
        }
    }
    EXPECT_GE(up, 2u);
    EXPECT_GE(sides, 4u);
    EXPECT_EQ(ends, 4u);
    // Lie on the ground: the top follows the ground instead.
    s.look.followGround = true;
    EXPECT_NEAR(splineWallMesh(s, ground).boundsMax.y, 1.0f + s.look.height, 1e-4f);
    EXPECT_TRUE(splineWallMesh(through({ { 0, 0, 0 } })).meshes.empty());
}

TEST(Spline, AStreamIsFlowingWaterAtItsPointsHeights) {
    Spline s = through({ { 0, 2, 0 }, { 20, 1, 0 }, { 40, 0, 5 } }, 3.0f);
    s.look = splineLookPreset("stream");
    ASSERT_TRUE(s.isStream());
    EXPECT_GT(s.look.depth, 0.0f);
    EXPECT_LT(s.look.lift, 0.0f) << "the water lies a little below the points, in the dug bed";
    const std::vector<glm::vec3> line = splineWaterLine(s);
    ASSERT_GT(line.size(), 30u);
    expectNear(line.front(), { 0.0f, 2.0f + s.look.lift, 0.0f }, 1e-3f);
    expectNear(line.back(), { 40.0f, s.look.lift, 5.0f }, 1e-3f);
    // The engine's water (no app: nothing drawn, the surface still answers height()).
    ScriptWater water{ nullptr };
    const int id = water.addRiver(line, s.widest(), ScriptWater::kRiverFlow, "scene paths");
    EXPECT_GT(id, 0);
    float h = 0.0f;
    ASSERT_TRUE(water.height(glm::vec2(20.0f, 0.0f), h));
    EXPECT_NEAR(h, 1.0f + s.look.lift, 0.3f);
    EXPECT_FALSE(water.height(glm::vec2(20.0f, 30.0f), h)) << "dry away from the stream";
    water.release("scene paths");
    EXPECT_FALSE(water.height(glm::vec2(20.0f, 0.0f), h));
    EXPECT_EQ(water.addRiver({ glm::vec3(0.0f) }, 3.0f, 0.6f, "x"), 0) << "one point is no river";
    // Kept in the paths file with its depth; a wall's height too.
    std::vector<NamedSpline> paths(2);
    paths[0].name = "Brook";
    paths[0].spline = s;
    paths[0].spline.look.depth = 1.25f;
    paths[1].name = "Wall";
    paths[1].spline = through({ { 0, 0, 0 }, { 5, 0, 0 } }, 0.5f);
    paths[1].spline.look = splineLookPreset("wall");
    paths[1].spline.look.height = 3.5f;
    std::vector<NamedSpline> back;
    ASSERT_TRUE(splinesFromJson(splinesToJson(paths), back));
    EXPECT_TRUE(back[0].spline.isStream());
    EXPECT_NEAR(back[0].spline.look.depth, 1.25f, 1e-5f);
    EXPECT_NEAR(back[0].spline.look.lift, s.look.lift, 1e-5f);
    EXPECT_FALSE(back[0].spline.look.followGround);
    EXPECT_TRUE(back[1].spline.isWall());
    EXPECT_NEAR(back[1].spline.look.height, 3.5f, 1e-5f);
}

TEST(Spline, TheRacingTrackCurveIsExactlyAsItWas) {
    const std::vector<glm::vec3> open = { { 0, 0, 0 }, { 30, 10, 2 }, { 55, -5, 4 }, { 90, 0, 1 }, { 120, 40, 0 } };
    const std::vector<glm::vec3> before = oldSmoothOpen(open, 0.5f);
    const std::vector<glm::vec3> now = catmullRomThrough(open, false, 0.5f, glm::vec3(1.0f, 1.0f, 0.0f));
    ASSERT_EQ(now.size(), before.size());
    for (size_t i = 0; i < now.size(); ++i) expectNear(now[i], before[i], 1e-4f);
    const std::vector<glm::vec2> ring = { { 0, 0 }, { 100, 0 }, { 120, 60 }, { 40, 90 }, { -20, 50 } };
    const std::vector<glm::vec2> ringBefore = oldSmoothLoop(ring, 0.5f);
    std::vector<glm::vec3> flat;
    flat.reserve(ring.size());
    for (const glm::vec2& p : ring) flat.emplace_back(p.x, p.y, 0.0f);
    const std::vector<glm::vec3> ringNow = catmullRomThrough(flat, true, 0.5f);
    ASSERT_EQ(ringNow.size(), ringBefore.size());
    for (size_t i = 0; i < ringNow.size(); ++i) {
        EXPECT_NEAR(ringNow[i].x, ringBefore[i].x, 1e-4f);
        EXPECT_NEAR(ringNow[i].y, ringBefore[i].y, 1e-4f);
    }
}

TEST(Spline, ScriptsSampleCurvesAndReadTheEditorsPaths) {
    const std::filesystem::path game = khy_test::ownTemp("spline_lua_game");
    std::filesystem::remove_all(game);
    std::filesystem::create_directories(game / "paths");
    std::vector<NamedSpline> paths(2);
    paths[0].name = "Main street";
    paths[0].spline = through({ { 0, 0, 0 }, { 50, 0, 0 } }, 6.0f);
    paths[0].spline.tags = { "ai_road", "bus" };
    paths[0].spline.look = splineLookPreset("street");
    paths[1].name = "Brook";
    paths[1].spline = through({ { 0, 0, 20 }, { 50, 0, 20 } }, 2.0f);
    paths[1].spline.look = splineLookPreset("stream");
    std::ofstream(scenePathsFile(game, "town")) << splinesToJson(paths);
    ScriptVM vm;
    const std::filesystem::path file = scenePathsFile(game, "town");
    bindSplineLua(vm, [file] { return std::filesystem::path(file); });
    ASSERT_TRUE(vm.runString(R"(
      local line = spline.sample({ Vec(0, 0, 0), Vec(10, 0, 0) }, { spacing = 1 })
      count = #line
      lastX = line[#line].x
      len = spline.length({ Vec(0, 0, 0), Vec(10, 0, 0), Vec(10, 0, 10) })
      names = table.concat(spline.paths(), ",")
      roads = table.concat(spline.paths("ai_road"), ",")
      none = #spline.paths("patrol")
      local p = spline.path("Main street", 5)
      tags = table.concat(p.tags, ",")
      kind = p.kind .. "," .. spline.path("Brook").kind
      pathLen = p.length
      pathWidth = p.widths[1]
      pathSamples = #p.line
      missing = tostring(spline.path("No such road"))
      onePoint = tostring(pcall(spline.sample, { Vec(0, 0, 0) }))
      badSpacing = tostring(pcall(spline.sample, { Vec(0, 0, 0), Vec(1, 0, 0) }, { spacing = 0 }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto num = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        const double d = lua_tonumber(vm.state(), -1);
        lua_pop(vm.state(), 2);
        return d;
    };
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(num("count"), 11.0); // ten spans of a metre and the last point
    EXPECT_NEAR(num("lastX"), 10.0, 1e-5);
    EXPECT_GT(num("len"), 20.0); // through the corner, a little round it (about 20.4 m)
    EXPECT_LT(num("len"), 21.0);
    EXPECT_EQ(str("names"), "Main street,Brook");
    EXPECT_EQ(str("roads"), "Main street");
    EXPECT_EQ(num("none"), 0.0);
    EXPECT_EQ(str("tags"), "ai_road,bus");
    EXPECT_EQ(str("kind"), "street,stream");
    EXPECT_NEAR(num("pathLen"), 50.0, 0.01);
    EXPECT_NEAR(num("pathWidth"), 6.0, 1e-5);
    EXPECT_EQ(num("pathSamples"), 11.0);
    EXPECT_EQ(str("missing"), "nil");
    EXPECT_EQ(str("onePoint"), "false");
    EXPECT_EQ(str("badSpacing"), "false");
    std::filesystem::remove_all(game);
}
