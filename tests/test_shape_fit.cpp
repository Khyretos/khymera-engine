// Fitting a few convex parts to a mesh (task 183, khy/ShapeFit.h): the primitive's distance, and what the fit makes of a box, a cylinder, a cone,
// two boxes side by side and a mesh that is not closed.
#include "TestEnv.h"
#include "khy/ShapeFit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>

using khy::shapefit::Collider;
using khy::shapefit::Frustum;

namespace {

struct Mesh {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> i;
};

// A closed box from lo to hi, outward faces.
void addBox(Mesh& m, glm::vec3 lo, glm::vec3 hi) {
    const uint32_t base = uint32_t(m.p.size());
    for (int k = 0; k < 8; ++k) m.p.push_back({ (k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z });
    static const uint32_t f[12][3] = { { 0, 2, 1 }, { 1, 2, 3 }, { 4, 5, 6 }, { 5, 7, 6 }, { 0, 1, 4 }, { 1, 5, 4 },
                                       { 2, 6, 3 }, { 3, 6, 7 }, { 0, 4, 2 }, { 2, 4, 6 }, { 1, 3, 5 }, { 3, 7, 5 } };
    for (const auto& t : f)
        for (uint32_t v : t) m.i.push_back(base + v);
}

// A closed cone or cylinder along z: radius r0 at z0, r1 at z1.
Mesh lathe(float r0, float r1, float z0, float z1, int sides = 32) {
    Mesh m;
    for (int s = 0; s < sides; ++s) {
        const float a = 6.2831853f * float(s) / float(sides);
        m.p.push_back({ r0 * std::cos(a), r0 * std::sin(a), z0 });
        m.p.push_back({ r1 * std::cos(a), r1 * std::sin(a), z1 });
    }
    const uint32_t c0 = uint32_t(m.p.size());
    m.p.push_back({ 0, 0, z0 });
    m.p.push_back({ 0, 0, z1 });
    for (int s = 0; s < sides; ++s) {
        const uint32_t a0 = uint32_t(2 * s), a1 = uint32_t(2 * s + 1), b0 = uint32_t(2 * ((s + 1) % sides)), b1 = uint32_t(2 * ((s + 1) % sides) + 1);
        for (uint32_t v : { a0, b0, a1, a1, b0, b1 }) m.i.push_back(v);
        for (uint32_t v : { c0, b0, a0 }) m.i.push_back(v);
        for (uint32_t v : { c0 + 1, a1, b1 }) m.i.push_back(v);
    }
    return m;
}

TEST(ShapeFit, ThePrimitiveHasADistanceThatIsNegativeInsideAndExactOnABox) {
    Frustum box;
    box.half = glm::vec3(1.0f, 0.5f, 2.0f);
    EXPECT_LT(box.sdf(glm::vec3(0.0f)), -0.49f);
    EXPECT_NEAR(box.sdf(glm::vec3(3.0f, 0.0f, 0.0f)), 2.0f, 1e-4f) << "two metres off the x face";
    EXPECT_NEAR(box.sdf(glm::vec3(1.0f, 0.5f, 2.0f)), 0.0f, 1e-4f) << "a corner is on the surface";
    EXPECT_NEAR(box.sdf(glm::vec3(2.0f, 1.5f, 0.0f)), std::sqrt(2.0f), 1e-4f) << "off an edge: the straight distance";
    Frustum ball;
    ball.half = glm::vec3(1.0f);
    ball.roundness = 1.0f;
    EXPECT_NEAR(ball.sdf(glm::vec3(0.0f, 0.0f, 0.0f)), -1.0f, 1e-4f);
    EXPECT_NEAR(ball.sdf(glm::vec3(2.0f, 0.0f, 0.0f)), 1.0f, 1e-4f) << "a cylinder: one metre off its side";
    Frustum cone = ball;
    cone.half = glm::vec3(1.0f, 1.0f, 1.0f);
    cone.taper = 0.8f;
    EXPECT_GT(cone.sdf(glm::vec3(0.8f, 0.0f, 0.9f)), 0.0f) << "the narrow end is outside the wide one's width";
    EXPECT_LT(cone.sdf(glm::vec3(0.8f, 0.0f, -0.9f)), 0.0f);
    Frustum grown = box;
    grown.dilation = 0.25f;
    EXPECT_NEAR(grown.sdf(glm::vec3(3.0f, 0.0f, 0.0f)), 1.75f, 1e-4f);
    const Frustum turned = [&] {
        Frustum f = box;
        f.rotation = glm::angleAxis(1.5707963f, glm::vec3(0, 0, 1));
        return f;
    }();
    EXPECT_NEAR(turned.sdf(glm::vec3(0.0f, 2.0f, 0.0f)), 1.0f, 1e-4f) << "turned a quarter: the 1 m half width is now along y";
}

TEST(ShapeFit, ABoxGivesOneBoxThatFitsIt) {
    Mesh m;
    addBox(m, { -1.0f, -0.5f, -2.0f }, { 1.0f, 0.5f, 2.0f });
    const auto r = khy::shapefit::fit(m.p, m.i);
    ASSERT_EQ(r.parts.size(), 1u);
    EXPECT_GT(r.coverage, 0.93f);
    EXPECT_LT(r.spill, 0.12f);
    EXPECT_NEAR(r.solidVolume, 8.0f, 1.2f);
    const Collider c = khy::shapefit::collider(r.parts[0]);
    EXPECT_EQ(c.kind, Collider::Kind::Box);
}

TEST(ShapeFit, ACylinderGivesARoundPartAndAConeATaperedOne) {
    {
        const Mesh m = lathe(0.5f, 0.5f, -1.5f, 1.5f);
        const auto r = khy::shapefit::fit(m.p, m.i);
        ASSERT_GE(r.parts.size(), 1u);
        EXPECT_GT(r.coverage, 0.9f);
        EXPECT_LT(r.spill, 0.15f);
        EXPECT_GT(r.parts[0].roundness, 0.5f) << "round, not square";
        EXPECT_LT(std::abs(r.parts[0].taper), 0.25f);
        const Collider c = khy::shapefit::collider(r.parts[0]);
        EXPECT_TRUE(c.kind == Collider::Kind::Capsule || c.kind == Collider::Kind::Hull);
    }
    {
        const Mesh m = lathe(0.8f, 0.2f, -1.5f, 1.5f);
        const auto r = khy::shapefit::fit(m.p, m.i);
        ASSERT_GE(r.parts.size(), 1u);
        EXPECT_GT(r.coverage, 0.85f);
        EXPECT_LT(r.spill, 0.2f);
        float best = 0.0f;
        for (const auto& p : r.parts) best = std::max(best, std::abs(p.taper));
        EXPECT_GT(best, 0.3f) << "a part that narrows";
        EXPECT_EQ(khy::shapefit::collider(r.parts[0]).kind, Collider::Kind::Hull);
        EXPECT_FALSE(khy::shapefit::collider(r.parts[0]).hull.empty());
    }
}

TEST(ShapeFit, TwoBoxesSideBySideAreMoreThanOnePart) {
    Mesh m;
    addBox(m, { -2.0f, -0.5f, -0.5f }, { 0.0f, 0.5f, 0.5f });
    addBox(m, { 0.0f, -0.5f, -0.5f }, { 0.4f, 2.5f, 0.5f }); // a post rising from the end
    khy::shapefit::Options o;
    o.maxParts = 4;
    const auto r = khy::shapefit::fit(m.p, m.i, o);
    EXPECT_GE(r.parts.size(), 2u);
    EXPECT_GT(r.coverage, 0.85f);
    EXPECT_LT(r.spill, 0.25f);
}

TEST(ShapeFit, TheSameMeshGivesTheSamePartsEveryTime) {
    Mesh m;
    addBox(m, { -1.0f, -0.5f, -2.0f }, { 1.0f, 0.5f, 2.0f });
    const auto a = khy::shapefit::fit(m.p, m.i);
    const auto b = khy::shapefit::fit(m.p, m.i);
    ASSERT_EQ(a.parts.size(), b.parts.size());
    for (size_t k = 0; k < a.parts.size(); ++k) {
        EXPECT_EQ(a.parts[k].centre, b.parts[k].centre);
        EXPECT_EQ(a.parts[k].half, b.parts[k].half);
    }
}

// G815: an open mesh is filled from the outside now (khy::SolidGrid): a box with a side gone is a hollow shell of walls, not nothing.
TEST(ShapeFit, AnEmptyMeshGivesNoPartsAndAnOpenBoxIsAHollowShell) {
    EXPECT_TRUE(khy::shapefit::fit({}, {}).parts.empty());
    Mesh m;
    addBox(m, { -1, -1, -1 }, { 1, 1, 1 });
    m.i.erase(m.i.begin() + 6, m.i.begin() + 12); // a whole side is gone: the flood comes in through it
    const auto open = khy::shapefit::fit(m.p, m.i);
    EXPECT_FALSE(open.parts.empty()) << "its walls";
    EXPECT_LT(open.solidVolume, 0.6f * 8.0f) << "hollow: the walls, not the 8 m^3 box";
    Mesh bad;
    bad.p = { { 0, 0, 0 } };
    bad.i = { 0, 1, 2 };
    EXPECT_TRUE(khy::shapefit::fit(bad.p, bad.i).parts.empty()) << "an index past the points";
}

TEST(ShapeFit, AVolumeIsCountedOnAFineGrid) {
    Frustum box;
    box.half = glm::vec3(1.0f, 0.5f, 2.0f);
    EXPECT_NEAR(khy::shapefit::volume(box), 8.0f, 0.9f);
    Frustum ball;
    ball.half = glm::vec3(1.0f);
    ball.roundness = 1.0f;
    EXPECT_NEAR(khy::shapefit::volume(ball), 3.14159f * 2.0f, 0.5f) << "a cylinder 1 m across and 2 m long";
}

} // namespace

namespace {

// A closed triangular prism (a tent, a ramp, the editor's Triangle): a triangle x wide and y high, z deep, standing on y = 0.
Mesh prism(float w, float h, float d) {
    Mesh m;
    const float x = 0.5f * w, z = 0.5f * d;
    m.p = { { -x, 0, z }, { x, 0, z }, { 0, h, z }, { -x, 0, -z }, { x, 0, -z }, { 0, h, -z } };
    m.i = { 0, 1, 2, 3, 5, 4, 0, 3, 4, 0, 4, 1, 1, 4, 5, 1, 5, 2, 2, 5, 3, 2, 3, 0 };
    return m;
}

} // namespace

// Mouse tests on b64: "Make collider from mesh" on the triangle fitted round tubes that stuck out past its faces and below it, and left the
// ridge bare; after Play it lay 14 cm up, tilted. A flat-sided convex mesh is now one exact hull of its own corners.
TEST(ShapeFit, APrismIsOneExactHullThatNeverReachesBelowIt) {
    const Mesh m = prism(1.0f, 1.0f, 1.0f);
    khy::shapefit::Options o;
    o.maxParts = 4;
    const auto r = khy::shapefit::fit(m.p, m.i, o);
    ASSERT_EQ(r.parts.size(), 1u);
    const Collider c = khy::shapefit::collider(r.parts[0]);
    ASSERT_EQ(c.kind, Collider::Kind::Hull);
    EXPECT_EQ(c.hull.size(), 6u) << "its six corners";
    EXPECT_EQ(r.parts[0].planes.size(), 5u) << "two triangles and three sides";
    float lowest = 1e9f, highest = -1e9f;
    for (const glm::vec3& p : c.hull) {
        lowest = std::min(lowest, p.y);
        highest = std::max(highest, p.y);
    }
    EXPECT_FLOAT_EQ(lowest, 0.0f) << "it stands on its own bottom face";
    EXPECT_FLOAT_EQ(highest, 1.0f) << "the ridge is covered";
    EXPECT_GT(r.coverage, 0.95f);
    EXPECT_LT(r.spill, 0.1f);
    EXPECT_EQ(khy::shapefit::outline(r.parts[0]).size(), 9u) << "a wireframe of its nine edges";
    EXPECT_LT(r.parts[0].sdf(glm::vec3(0.0f, 0.3f, 0.0f)), 0.0f);
    EXPECT_GT(r.parts[0].sdf(glm::vec3(0.0f, -0.1f, 0.0f)), 0.0f) << "below its floor is outside";
    EXPECT_GT(r.parts[0].sdf(glm::vec3(0.45f, 0.9f, 0.0f)), 0.0f) << "beside the ridge is outside";
    // A box still gets its box (one plain part fits it).
    Mesh box;
    addBox(box, { -1.0f, -0.5f, -2.0f }, { 1.0f, 0.5f, 2.0f });
    EXPECT_EQ(khy::shapefit::collider(khy::shapefit::fit(box.p, box.i).parts.at(0)).kind, Collider::Kind::Box);
}

// A shape that is not convex keeps its fitted parts, and none of them reaches below the model (it would stand on them, hovering).
TEST(ShapeFit, NoFittedPartReachesBelowTheModel) {
    Mesh m;
    addBox(m, { -2.0f, 0.0f, -0.5f }, { 0.0f, 1.0f, 0.5f });
    addBox(m, { 0.0f, 0.0f, -0.5f }, { 0.4f, 3.0f, 0.5f }); // an L: a post at the end of a low block
    khy::shapefit::Options o;
    o.maxParts = 4;
    const auto r = khy::shapefit::fit(m.p, m.i, o);
    ASSERT_GE(r.parts.size(), 2u);
    for (const Frustum& f : r.parts) {
        EXPECT_TRUE(f.points.empty());
        float lowest = 1e9f;
        for (const glm::vec3& p : khy::shapefit::hullPoints(f)) lowest = std::min(lowest, p.y);
        EXPECT_GE(lowest, -1e-4f) << "nothing below the floor";
    }
}

// G376: fits kept on disk between starts (Chaos Buddies fitted five props on every start).
TEST(ShapeFit, AFitKeptOnDiskComesBackTheSameAndAChangedModelFitsAgain) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / ("khy-fitcache-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const std::string model = (dir / "post.obj").string(), file = (dir / "fits.bin").string();
    { std::ofstream(model) << "v 0 0 0\n"; }
    Mesh m;
    addBox(m, { -2.0f, -0.5f, -0.5f }, { 0.0f, 0.5f, 0.5f });
    addBox(m, { 0.0f, -0.5f, -0.5f }, { 0.4f, 2.5f, 0.5f });
    khy::shapefit::Options o;
    o.maxParts = 4;
    const auto fitted = khy::shapefit::fit(m.p, m.i, o);
    ASSERT_GE(fitted.parts.size(), 2u);
    const std::string key = khy::shapefit::FitCache::keyFor(model, o);
    ASSERT_FALSE(key.empty());
    EXPECT_TRUE(khy::shapefit::FitCache::keyFor((dir / "missing.obj").string(), o).empty());
    {
        khy::shapefit::FitCache cache(file);
        khy::shapefit::Result r;
        EXPECT_FALSE(cache.find(key, r));
        cache.keep(key, fitted);
    }
    // A new start: read back from the file, every field the same.
    khy::shapefit::FitCache again(file);
    khy::shapefit::Result r;
    ASSERT_TRUE(again.find(key, r));
    ASSERT_EQ(r.parts.size(), fitted.parts.size());
    EXPECT_EQ(r.coverage, fitted.coverage);
    EXPECT_EQ(r.spill, fitted.spill);
    for (size_t k = 0; k < r.parts.size(); ++k) {
        EXPECT_EQ(r.parts[k].centre, fitted.parts[k].centre);
        EXPECT_EQ(r.parts[k].half, fitted.parts[k].half);
        EXPECT_EQ(r.parts[k].rotation, fitted.parts[k].rotation);
        EXPECT_EQ(r.parts[k].points, fitted.parts[k].points);
        EXPECT_EQ(r.parts[k].planes, fitted.parts[k].planes);
    }
    // Other options, or the model file changed: another key, so it is fitted again.
    khy::shapefit::Options six = o;
    six.maxParts = 6;
    EXPECT_NE(khy::shapefit::FitCache::keyFor(model, six), key);
    // The same file copied to another folder with a new time (an install): the same key, so it is not fitted again.
    fs::create_directories(dir / "installed");
    const fs::path copy = dir / "installed" / "post.obj";
    fs::copy_file(model, copy);
    fs::last_write_time(copy, fs::last_write_time(model) + std::chrono::hours(1));
    EXPECT_EQ(khy::shapefit::FitCache::keyFor(copy.string(), o), key);
    // Same size, other contents: another key.
    { std::ofstream(model) << "v 0 0 1\n"; }
    EXPECT_NE(khy::shapefit::FitCache::keyFor(model, o), key);
    { std::ofstream(model) << "v 0 0 0\nv 1 0 0\n"; }
    EXPECT_NE(khy::shapefit::FitCache::keyFor(model, o), key);
    // A file of another format is started over by the next keep, and then reads.
    { std::ofstream(file, std::ios::trunc) << "not a fit file"; }
    khy::shapefit::FitCache bad(file);
    EXPECT_FALSE(bad.find(key, r));
    bad.keep(key, fitted);
    khy::shapefit::FitCache fixed(file);
    EXPECT_TRUE(fixed.find(key, r));
    fs::remove_all(dir);
}

// G813 (docs/NETWORKING.md "Same shapes everywhere"): a packaged game ships its fits; they are found without fitting,
// never written into the user's cache, and their number is the same whatever the order of the records, the same for
// float noise far under 0.1 mm, and different when a part moved 1 mm.
TEST(ShapeFit, ShippedFitsAreFoundAndTheirNumberChangesOnlyWhenAShapeMoves) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / ("khy-shipfits-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    Mesh m;
    addBox(m, { -2.0f, -0.5f, -0.5f }, { 0.0f, 0.5f, 0.5f });
    addBox(m, { 0.0f, -0.5f, -0.5f }, { 0.4f, 2.5f, 0.5f });
    khy::shapefit::Options o;
    o.maxParts = 4;
    const auto post = khy::shapefit::fit(m.p, m.i, o);
    Mesh cube;
    addBox(cube, { -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f });
    const auto box = khy::shapefit::fit(cube.p, cube.i, o);
    ASSERT_FALSE(post.parts.empty());
    ASSERT_FALSE(box.parts.empty());

    // Two shipped files with the same fits kept in the other order.
    const std::string ab = (dir / "ab.bin").string(), ba = (dir / "ba.bin").string();
    {
        khy::shapefit::FitCache w(ab);
        w.keep("post.obj|a", post);
        w.keep("box.obj|b", box);
    }
    {
        khy::shapefit::FitCache w(ba);
        w.keep("box.obj|b", box);
        w.keep("post.obj|a", post);
    }
    const uint32_t n = khy::shapefit::shapesNumber(ab);
    EXPECT_NE(n, 0u);
    EXPECT_EQ(khy::shapefit::shapesNumber(ba), n);
    EXPECT_EQ(khy::shapefit::shapesNumber((dir / "missing.bin").string()), 0u);

    std::map<std::string, khy::shapefit::Result> fits{ { "post.obj|a", post }, { "box.obj|b", box } };
    EXPECT_EQ(khy::shapefit::shapesNumber(fits), n);
    fits["box.obj|b"].parts[0].centre.x += 1e-6f; // float noise from another compiler
    fits["box.obj|b"].coverage += 0.01f;          // not a shape
    EXPECT_EQ(khy::shapefit::shapesNumber(fits), n);
    fits["box.obj|b"].parts[0].centre.x += 0.001f; // a millimetre
    EXPECT_NE(khy::shapefit::shapesNumber(fits), n);
    fits = { { "post.obj|a", post }, { "box.obj|b", box } };
    fits["box.obj|b"].parts[0].rotation = -fits["box.obj|b"].parts[0].rotation; // the same turn written the other way
    EXPECT_EQ(khy::shapefit::shapesNumber(fits), n);

    // A user's cache that reads the shipped file finds both without fitting, and its own file stays without them.
    const std::string user = (dir / "user.bin").string();
    {
        khy::shapefit::FitCache cache(user);
        ASSERT_TRUE(cache.readShipped(ab));
        EXPECT_EQ(cache.shippedNumber(), n);
        EXPECT_EQ(khy::shapefit::shippedShapesNumber(), n);
        khy::shapefit::Result r;
        ASSERT_TRUE(cache.find("box.obj|b", r));
        EXPECT_EQ(r.parts.size(), box.parts.size());
        EXPECT_TRUE(cache.find("post.obj|a", r));
        EXPECT_FALSE(cache.readShipped((dir / "missing.bin").string()));
    }
    EXPECT_FALSE(fs::exists(user)) << "shipped fits are not copied into the user's cache";
    fs::remove_all(dir);
}
