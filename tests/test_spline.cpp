// Paths and roads as curves (khy/Spline.h, G781): the curve through its points and handles, a point put in without
// bending it, the paths file, the road mesh lying on the ground, the racing game's maths kept exactly, and spline.* in Lua.
#include "TestEnv.h"
#include "khy/ModelAsset.h"
#include "khy/ScriptVM.h"
#include "khy/Spline.h"

#include <glm/glm.hpp>
#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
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

TEST(Spline, TheRacingTrackCurveIsExactlyAsItWas) {
    const std::vector<glm::vec3> open = { { 0, 0, 0 }, { 30, 10, 2 }, { 55, -5, 4 }, { 90, 0, 1 }, { 120, 40, 0 } };
    const std::vector<glm::vec3> before = oldSmoothOpen(open, 0.5f);
    const std::vector<glm::vec3> now = catmullRomThrough(open, false, 0.5f, glm::vec3(1.0f, 1.0f, 0.0f));
    ASSERT_EQ(now.size(), before.size());
    for (size_t i = 0; i < now.size(); ++i) expectNear(now[i], before[i], 1e-4f);
    const std::vector<glm::vec2> ring = { { 0, 0 }, { 100, 0 }, { 120, 60 }, { 40, 90 }, { -20, 50 } };
    const std::vector<glm::vec2> ringBefore = oldSmoothLoop(ring, 0.5f);
    std::vector<glm::vec3> flat;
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
    std::vector<NamedSpline> paths(1);
    paths[0].name = "Main street";
    paths[0].spline = through({ { 0, 0, 0 }, { 50, 0, 0 } }, 6.0f);
    std::ofstream(scenePathsFile(game, "town")) << splinesToJson(paths);
    ScriptVM vm;
    const std::filesystem::path file = scenePathsFile(game, "town");
    bindSplineLua(vm, [file] { return file; });
    ASSERT_TRUE(vm.runString(R"(
      local line = spline.sample({ Vec(0, 0, 0), Vec(10, 0, 0) }, { spacing = 1 })
      count = #line
      lastX = line[#line].x
      len = spline.length({ Vec(0, 0, 0), Vec(10, 0, 0), Vec(10, 0, 10) })
      names = table.concat(spline.paths(), ",")
      local p = spline.path("Main street", 5)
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
    EXPECT_EQ(str("names"), "Main street");
    EXPECT_NEAR(num("pathLen"), 50.0, 0.01);
    EXPECT_NEAR(num("pathWidth"), 6.0, 1e-5);
    EXPECT_EQ(num("pathSamples"), 11.0);
    EXPECT_EQ(str("missing"), "nil");
    EXPECT_EQ(str("onePoint"), "false");
    EXPECT_EQ(str("badSpacing"), "false");
    std::filesystem::remove_all(game);
}
