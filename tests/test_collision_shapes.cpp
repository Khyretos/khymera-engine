// Why collision shapes aren't the render mesh (Kees 2026-11-28: "the 3D object is all shape, why not collide with its
// faces?"). One hollow container and one vase, each as a box, one convex hull, convex pieces (khy::convexPieces) and the
// exact triangle mesh, static and moving, 1, 50 and 500 of them. The quick tests check what each shape does (a ball
// dropped into the container); the benchmark (KHY_BENCH_COLLISION=1) prints ms per step, memory and stability for
// docs/PHYSICS.md, "Why collision shapes aren't the render mesh".
#include "khy/ConvexPieces.h"
#include "khy/Platform.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct TriMesh {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    glm::vec3 lo{1e30f}, hi{-1e30f};
    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d) {
        const uint32_t n = static_cast<uint32_t>(points.size());
        for (const glm::vec3& p : { a, b, c, d }) {
            points.push_back(p);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) indices.push_back(n + i);
    }
    void tri(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
        const uint32_t n = static_cast<uint32_t>(points.size());
        for (const glm::vec3& p : { a, b, c }) {
            points.push_back(p);
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        for (uint32_t i : { 0u, 1u, 2u }) indices.push_back(n + i);
    }
};

// A plate from `o` along u and v, `t` thick (along the normal), its long side corrugated like a shipping container's
// (ridges along v, `ridges` of them), both faces: about as many triangles as a game's container model.
void plate(TriMesh& m, glm::vec3 o, glm::vec3 u, glm::vec3 v, float t, int ridges, int rows) {
    const glm::vec3 n = glm::normalize(glm::cross(u, v));
    const int cols = std::max(1, ridges * 2);
    auto at = [&](int i, int j, float side) {
        const float depth = ridges > 0 && (i % 2) ? 0.03f : 0.0f;
        return o + u * (float(i) / float(cols)) + v * (float(j) / float(rows)) + n * (side * t + depth);
    };
    for (int i = 0; i < cols; ++i)
        for (int j = 0; j < rows; ++j)
            for (float side : { 0.0f, 1.0f }) m.quad(at(i, j, side), at(i + 1, j, side), at(i + 1, j + 1, side), at(i, j + 1, side));
    // The rims at both ends, so the plate is closed.
    m.quad(at(0, 0, 0), at(0, rows, 0), at(0, rows, 1), at(0, 0, 1));
    m.quad(at(cols, 0, 0), at(cols, rows, 0), at(cols, rows, 1), at(cols, 0, 1));
}

// An open-top container (a skip): 6 x 2.4 x 2.4 m, 5 cm steel walls, corrugated sides.
TriMesh container() {
    TriMesh m;
    const float L = 6.0f, W = 2.4f, H = 2.4f, t = 0.05f;
    plate(m, { -L / 2, 0, -W / 2 }, { L, 0, 0 }, { 0, 0, W }, t, 0, 4);              // floor
    plate(m, { -L / 2, 0, -W / 2 }, { 0, H, 0 }, { L, 0, 0 }, t, 0, 1);              // long side
    plate(m, { -L / 2, 0, W / 2 - t }, { 0, H, 0 }, { L, 0, 0 }, t, 0, 1);           // long side
    plate(m, { -L / 2, 0, -W / 2 }, { 0, 0, W }, { 0, H, 0 }, t, 12, 8);             // end
    plate(m, { L / 2 - t, 0, -W / 2 }, { 0, 0, W }, { 0, H, 0 }, t, 12, 8);          // end
    // The long sides corrugated: 48 ridges over 8 rows each, both faces (most of a real container's triangles).
    plate(m, { -L / 2, 0, -W / 2 }, { L, 0, 0 }, { 0, H, 0 }, t, 48, 8);
    plate(m, { -L / 2, 0, W / 2 - t }, { L, 0, 0 }, { 0, H, 0 }, t, 48, 8);
    return m;
}

// A vase: a turned profile, 32 round, 24 high, 1 cm wall, open at the top.
TriMesh vase() {
    TriMesh m;
    const int seg = 32, rings = 24;
    const float h = 0.5f, t = 0.01f;
    auto radius = [&](float y) { return 0.10f + 0.07f * std::sin(3.14159f * y / h) - 0.04f * (y / h) * (y / h); };
    auto p = [&](int s, int r, float in) {
        const float a = 6.2831853f * float(s) / float(seg), y = h * float(r) / float(rings), rr = radius(y) - in;
        return glm::vec3(rr * std::cos(a), y, rr * std::sin(a));
    };
    for (int s = 0; s < seg; ++s)
        for (int r = 0; r < rings; ++r) {
            m.quad(p(s, r, 0), p(s + 1, r, 0), p(s + 1, r + 1, 0), p(s, r + 1, 0));
            m.quad(p(s, r, t), p(s, r + 1, t), p(s + 1, r + 1, t), p(s + 1, r, t));
        }
    for (int s = 0; s < seg; ++s) { // the bottom, both faces, and the lip
        const float a0 = 6.2831853f * float(s) / float(seg), a1 = 6.2831853f * float(s + 1) / float(seg);
        for (float y : { 0.0f, t }) m.tri({ 0, y, 0 }, { radius(0) * std::cos(a1), y, radius(0) * std::sin(a1) }, { radius(0) * std::cos(a0), y, radius(0) * std::sin(a0) });
        m.quad(p(s, rings, 0), p(s + 1, rings, 0), p(s + 1, rings, t), p(s, rings, t));
    }
    return m;
}

enum class Kind { Box, Hull, Pieces, Mesh };
const char* kindName(Kind k) {
    switch (k) {
    case Kind::Box: return "box";
    case Kind::Hull: return "one convex hull";
    case Kind::Pieces: return "convex pieces";
    case Kind::Mesh: return "exact mesh";
    }
    return "";
}

khy::RigidWorld::BodyDesc shapeOf(const TriMesh& m, Kind k, bool moving, const std::string& key, int pieces) {
    khy::RigidWorld::BodyDesc d;
    d.motion = moving ? khy::RigidWorld::Motion::Dynamic : khy::RigidWorld::Motion::Static;
    d.density = 600.0f;
    switch (k) {
    case Kind::Box:
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = (m.hi - m.lo) * 0.5f;
        break;
    case Kind::Hull:
        d.shape = khy::RigidWorld::Shape::ConvexHull;
        d.points = m.points;
        d.shareKey = key;
        break;
    case Kind::Pieces:
        d.shape = khy::RigidWorld::Shape::Compound;
        d.parts = khy::convexPieces(m.points, m.indices, pieces);
        break;
    case Kind::Mesh:
        d.shape = khy::RigidWorld::Shape::Mesh;
        d.points = m.points;
        d.indices = m.indices;
        d.exactMoving = moving;
        d.shareKey = key;
        break;
    }
    return d;
}

// Where the shape's own origin sits against the mesh's (a box is centred on its bounds).
glm::vec3 originOffset(const TriMesh& m, Kind k) { return k == Kind::Box ? (m.lo + m.hi) * 0.5f : glm::vec3(0.0f); }

khy::RigidWorld::BodyId ground(khy::RigidWorld& w, float half) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(half, 0.5f, half);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    return w.add(g);
}

// A 0.4 m ball dropped from above into the open container: where it ends up (its height).
float ballInContainer(Kind k) {
    khy::RigidWorld w;
    ground(w, 20.0f);
    const TriMesh c = container();
    khy::RigidWorld::BodyDesc d = shapeOf(c, k, false, "", 16);
    d.position = originOffset(c, k);
    w.add(d);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = 0.2f;
    b.position = glm::vec3(0.0f, 4.0f, 0.0f);
    const auto ball = w.add(b);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    return w.position(ball).y;
}

} // namespace

TEST(CollisionShapes, AHollowContainerHoldsWhatIsDroppedInOnlyWithPiecesOrItsMesh) {
    // The box and the hull are solid: the ball lands on the lid that isn't there (2.4 m up). Pieces and the mesh
    // are hollow: it falls in onto the floor (5 cm).
    for (Kind k : { Kind::Box, Kind::Hull, Kind::Pieces, Kind::Mesh }) {
        const float y = ballInContainer(k);
        std::printf("[ collision ] ball in the container, %s: rests at %.2f m\n", kindName(k), double(y));
        if (k == Kind::Box || k == Kind::Hull) EXPECT_GT(y, 2.4f) << kindName(k);
        else EXPECT_LT(y, 0.5f) << kindName(k);
    }
}

TEST(CollisionShapes, ConvexPiecesKeepThinWallsThin) {
    const TriMesh c = container();
    const auto pieces = khy::convexPieces(c.points, c.indices, 16);
    ASSERT_GE(pieces.size(), 8u);
    EXPECT_LE(pieces.size(), 16u);
    for (const auto& p : pieces) EXPECT_GE(p.size(), 4u);
}

namespace {

// The engine's own reading (/proc on Linux, GetProcessMemoryInfo on Windows): the test builds everywhere.
long rssKb() { return static_cast<long>(khy::platform::residentMemoryMb() * 1024.0); }

struct BenchResult {
    double addMs = 0.0, stepMs = 0.0, restMs = 0.0, worstMs = 0.0;
    long memKb = 0;
    int fellThrough = 0, overlapping = 0;
    float restSpeed = 0.0f;
};

BenchResult bench(const TriMesh& m, Kind k, bool moving, int count, int pieces) {
    BenchResult r;
    khy::RigidWorld w;
    const glm::vec3 size = m.hi - m.lo;
    const int side = static_cast<int>(std::ceil(std::sqrt(double(count))));
    ground(w, std::max(size.x, size.z) * float(side) + 10.0f);
    const long mem0 = rssKb();
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<khy::RigidWorld::BodyId> ids;
    for (int n = 0; n < count; ++n) {
        khy::RigidWorld::BodyDesc d = shapeOf(m, k, moving, "bench", pieces);
        // Moving: a loose pile (neighbours 0.9 of a size apart, rows stacked) so they land on each other.
        const float gap = moving ? 0.9f : 1.2f;
        const int layer = moving ? n / (side * side / 4 + 1) : 0;
        const int cell = moving ? n % (side * side / 4 + 1) : n;
        const int row = static_cast<int>(std::sqrt(double(side * side / 4 + 1)));
        const int sx = moving ? std::max(1, row) : side;
        d.position = glm::vec3(float(cell % sx) * size.x * gap, (moving ? 0.5f + float(layer) * size.y * 1.1f : 0.0f), float(cell / sx) * size.z * gap) +
                     originOffset(m, k);
        d.rotation = glm::angleAxis(moving ? 0.3f * float(n % 7) : 0.0f, glm::normalize(glm::vec3(0.2f, 1.0f, 0.1f)));
        ids.push_back(w.add(d));
    }
    r.addMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    r.memKb = rssKb() - mem0;
    // Things to hit the static ones: a ball per object dropped in.
    if (!moving)
        for (int n = 0; n < count; ++n) {
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::Sphere;
            b.radius = std::min(0.2f, 0.25f * size.x);
            b.position = w.position(ids[static_cast<size_t>(n)]) + glm::vec3(0.0f, size.y + 1.0f, 0.0f);
            w.add(b);
        }
    const int steps = 240;
    double total = 0.0, rest = 0.0;
    for (int i = 0; i < steps; ++i) {
        const auto s0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count();
        total += ms;
        if (i >= steps - 60) rest += ms;
        r.worstMs = std::max(r.worstMs, ms);
    }
    r.stepMs = total / steps;
    r.restMs = rest / 60.0;
    if (moving) {
        for (auto id : ids) {
            if (w.position(id).y < -size.y) ++r.fellThrough;
            r.restSpeed += glm::length(w.velocity(id));
        }
        r.restSpeed /= float(ids.size());
        // Into each other: centres closer than a third of the smallest side (two solid things can't be).
        const float near = std::min({ size.x, size.y, size.z }) / 3.0f;
        for (size_t a = 0; a < ids.size(); ++a)
            for (size_t b = a + 1; b < ids.size(); ++b)
                if (glm::length(w.position(ids[a]) - w.position(ids[b])) < near) ++r.overlapping;
    }
    return r;
}

} // namespace

TEST(CollisionShapes, Benchmark) {
    if (!std::getenv("KHY_BENCH_COLLISION")) GTEST_SKIP() << "KHY_BENCH_COLLISION=1 runs the collision benchmark";
    struct Obj {
        const char* name;
        TriMesh mesh;
        int pieces;
    };
    const Obj objs[] = { { "container", container(), 16 }, { "vase", vase(), 12 } };
    for (const Obj& o : objs) {
        std::printf("[ bench ] %s: %zu triangles, %zu points\n", o.name, o.mesh.indices.size() / 3, o.mesh.points.size());
        for (bool moving : { false, true })
            for (Kind k : { Kind::Box, Kind::Hull, Kind::Pieces, Kind::Mesh })
                for (int count : { 1, 50, 500 }) {
                    const BenchResult r = bench(o.mesh, k, moving, count, o.pieces);
                    std::printf("[ bench ] %-9s | %-7s | %-15s | %3d | add %8.2f ms | step %7.3f ms | at rest %7.3f ms | worst %7.2f ms | mem %7ld KB | fell %3d | inside each other %4d | "
                                "rest speed %.3f m/s\n",
                                o.name, moving ? "moving" : "static", kindName(k), count, r.addMs, r.stepMs, r.restMs, r.worstMs, r.memKb, r.fellThrough, r.overlapping,
                                double(r.restSpeed));
                }
    }
}
