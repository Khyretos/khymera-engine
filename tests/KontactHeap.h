#pragma once
// The Kontact bench's heap (G806, SHAPE-4 of the Kontact report; Kees 2026-12-14: "verify that it is actually efficient for us to
// use, either to determine convex shapes or to use the shapes as is"). One tipper's tray, open at the top, 1.2 x 0.5 x 0.8 m with
// 4 cm walls (a hollow thing: a load goes in), given six ways, and 200 of one kind dropped into a heap:
//   wrap1      one convex wrap (the hollow filled: nothing goes in)
//   wraps5     five convex pieces (khy::convexPieces)
//   boxes10    ten boxes placed by hand (floor and walls in halves), BodyDesc::primitives
//   capsules10 ten capsules along its edges and across the floor (a cage; a cost reference)
//   map        the distance map on its real faces (Kontact, Shape::DistanceMap, 32 cells)
//   cooked     what the shape cook makes of its mesh (khy/ShapeCook.h, G816)
// Used by tests/test_kontact_bench.cpp (KHY_BENCH_KONTACT=1: ms per step, memory, awake, fell through) and by khy_bench
// (kontact_heap_* cases: the same heap on one thread, PC and phone).
#include "khy/ConvexPieces.h"
#include "khy/RigidWorld.h"
#include "khy/ShapeCook.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace kontact_heap {

struct TriMesh {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    // A quad a b c d, turned so its face points along `out`.
    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 out) {
        if (glm::dot(glm::cross(b - a, c - a), out) < 0.0f) std::swap(b, d);
        const uint32_t n = static_cast<uint32_t>(points.size());
        points.insert(points.end(), {a, b, c, d});
        for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) indices.push_back(n + i);
    }
};

constexpr float kHalfX = 0.6f, kHeight = 0.5f, kHalfZ = 0.4f, kWall = 0.04f;

// The tray: outer faces, inner faces and the rim, closed (its corners meet where they touch).
inline TriMesh tray() {
    TriMesh m;
    const glm::vec3 lo(-kHalfX, 0.0f, -kHalfZ), hi(kHalfX, kHeight, kHalfZ);
    const glm::vec3 il(lo.x + kWall, kWall, lo.z + kWall), ih(hi.x - kWall, kHeight, hi.z - kWall);
    auto box5 = [&](glm::vec3 l, glm::vec3 h, float sign) { // five sides, no top; sign -1 = faces turned into the hollow
        m.quad({l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, l.y, h.z}, {l.x, l.y, h.z}, glm::vec3(0, -1, 0) * sign);
        m.quad({l.x, l.y, l.z}, {l.x, h.y, l.z}, {l.x, h.y, h.z}, {l.x, l.y, h.z}, glm::vec3(-1, 0, 0) * sign);
        m.quad({h.x, l.y, l.z}, {h.x, h.y, l.z}, {h.x, h.y, h.z}, {h.x, l.y, h.z}, glm::vec3(1, 0, 0) * sign);
        m.quad({l.x, l.y, l.z}, {h.x, l.y, l.z}, {h.x, h.y, l.z}, {l.x, h.y, l.z}, glm::vec3(0, 0, -1) * sign);
        m.quad({l.x, l.y, h.z}, {h.x, l.y, h.z}, {h.x, h.y, h.z}, {l.x, h.y, h.z}, glm::vec3(0, 0, 1) * sign);
    };
    box5(lo, hi, 1.0f);
    box5(il, ih, -1.0f);
    const float y = kHeight;
    m.quad({lo.x, y, lo.z}, {hi.x, y, lo.z}, {ih.x, y, il.z}, {il.x, y, il.z}, {0, 1, 0});
    m.quad({lo.x, y, hi.z}, {hi.x, y, hi.z}, {ih.x, y, ih.z}, {il.x, y, ih.z}, {0, 1, 0});
    m.quad({lo.x, y, lo.z}, {lo.x, y, hi.z}, {il.x, y, ih.z}, {il.x, y, il.z}, {0, 1, 0});
    m.quad({hi.x, y, lo.z}, {hi.x, y, hi.z}, {ih.x, y, ih.z}, {ih.x, y, il.z}, {0, 1, 0});
    return m;
}

enum class Kind { Wrap1, Wraps5, Boxes10, Capsules10, Map, Cooked };
inline constexpr Kind kKinds[] = {Kind::Wrap1, Kind::Wraps5, Kind::Boxes10, Kind::Capsules10, Kind::Map, Kind::Cooked};
inline const char* kindName(Kind k) {
    switch (k) {
    case Kind::Wrap1: return "wrap1";
    case Kind::Wraps5: return "wraps5";
    case Kind::Boxes10: return "boxes10";
    case Kind::Capsules10: return "capsules10";
    case Kind::Map: return "map";
    case Kind::Cooked: return "cooked";
    }
    return "";
}

using Primitive = khy::RigidWorld::BodyDesc::Primitive;
using Shape = khy::RigidWorld::Shape;

inline Primitive box(glm::vec3 centre, glm::vec3 half) {
    Primitive p;
    p.shape = Shape::Box;
    p.centre = centre;
    p.halfExtents = half;
    return p;
}

// A capsule from a to b (its own y turned onto a -> b).
inline Primitive capsule(glm::vec3 a, glm::vec3 b, float radius) {
    Primitive p;
    p.shape = Shape::Capsule;
    p.centre = 0.5f * (a + b);
    p.radius = radius;
    p.halfHeight = std::max(0.005f, 0.5f * glm::length(b - a) - radius);
    p.rotation = glm::quat(glm::vec3(0.0f, 1.0f, 0.0f), glm::normalize(b - a)); // the turn from one unit vector onto another
    return p;
}

// The ten hand-made boxes: the floor and each wall in two halves, as someone would type them.
inline std::vector<Primitive> handBoxes() {
    const float t = 0.5f * kWall, wallY = 0.5f * (kHeight + kWall), wallH = 0.5f * (kHeight - kWall);
    const float innerX = kHalfX - kWall;
    return {
        box({-0.5f * kHalfX, t, 0.0f}, {0.5f * kHalfX, t, kHalfZ}),
        box({0.5f * kHalfX, t, 0.0f}, {0.5f * kHalfX, t, kHalfZ}),
        box({-kHalfX + t, wallY, -0.5f * kHalfZ}, {t, wallH, 0.5f * kHalfZ}),
        box({-kHalfX + t, wallY, 0.5f * kHalfZ}, {t, wallH, 0.5f * kHalfZ}),
        box({kHalfX - t, wallY, -0.5f * kHalfZ}, {t, wallH, 0.5f * kHalfZ}),
        box({kHalfX - t, wallY, 0.5f * kHalfZ}, {t, wallH, 0.5f * kHalfZ}),
        box({-0.5f * innerX, wallY, -kHalfZ + t}, {0.5f * innerX, wallH, t}),
        box({0.5f * innerX, wallY, -kHalfZ + t}, {0.5f * innerX, wallH, t}),
        box({-0.5f * innerX, wallY, kHalfZ - t}, {0.5f * innerX, wallH, t}),
        box({0.5f * innerX, wallY, kHalfZ - t}, {0.5f * innerX, wallH, t}),
    };
}

// Ten capsules: the four bottom edges, the four rim edges and two rods across the floor.
inline std::vector<Primitive> edgeCapsules() {
    const float r = 0.5f * kWall + 0.01f, x = kHalfX - r, z = kHalfZ - r, lo = r, hi = kHeight - r;
    std::vector<Primitive> out;
    for (float y : {lo, hi}) {
        out.push_back(capsule({-kHalfX, y, -z}, {kHalfX, y, -z}, r));
        out.push_back(capsule({-kHalfX, y, z}, {kHalfX, y, z}, r));
        out.push_back(capsule({-x, y, -kHalfZ}, {-x, y, kHalfZ}, r));
        out.push_back(capsule({x, y, -kHalfZ}, {x, y, kHalfZ}, r));
    }
    out.push_back(capsule({-kHalfX, lo, -z / 3.0f}, {kHalfX, lo, -z / 3.0f}, r));
    out.push_back(capsule({-kHalfX, lo, z / 3.0f}, {kHalfX, lo, z / 3.0f}, r));
    return out;
}

// The body of one tray of kind k (moving), at the origin; `cooked` from khy::shapecook::cook of the same tray.
inline khy::RigidWorld::BodyDesc shapeOf(const TriMesh& m, Kind k, const khy::shapecook::Result& cooked) {
    khy::RigidWorld::BodyDesc d;
    d.motion = khy::RigidWorld::Motion::Dynamic;
    d.density = 800.0f;
    switch (k) {
    case Kind::Wrap1:
        d.shape = Shape::ConvexHull;
        d.points = m.points;
        d.shareKey = "kontact/tray/wrap";
        break;
    case Kind::Wraps5:
        d.shape = Shape::Compound;
        d.parts = khy::convexPieces(m.points, m.indices, 5);
        break;
    case Kind::Boxes10:
        d.shape = Shape::Compound;
        d.primitives = handBoxes();
        break;
    case Kind::Capsules10:
        d.shape = Shape::Compound;
        d.primitives = edgeCapsules();
        break;
    case Kind::Map:
        d.shape = Shape::DistanceMap;
        d.points = m.points;
        d.indices = m.indices;
        d.mapCells = 32;
        d.shareKey = "kontact/tray/map";
        break;
    case Kind::Cooked:
        d.shape = Shape::Compound;
        for (const khy::shapecook::Part& p : cooked.parts) {
            if (p.box()) {
                Primitive b = box(p.shape.centre, p.shape.half);
                b.rotation = p.shape.rotation;
                d.primitives.push_back(b);
            } else {
                d.parts.push_back(p.shape.points);
            }
        }
        break;
    }
    return d;
}

// How many parts kind k gives the tray (1 for the map: it is one shape).
inline size_t partsOf(const khy::RigidWorld::BodyDesc& d) {
    return d.shape == Shape::Compound ? d.parts.size() + d.primitives.size() : 1;
}

// `count` trays of kind k dropped in layers of 5 x 5 over a floor, each turned a little (the same on every machine): they land in
// and on each other. threads: RigidWorld::Settings::threads (0 = one thread, as khy_bench runs).
struct Heap {
    std::shared_ptr<khy::RigidWorld> world;
    std::vector<khy::RigidWorld::BodyId> trays;
    size_t parts = 0;
};
inline Heap heap(Kind k, int count, int threads) {
    Heap h;
    h.world = std::make_shared<khy::RigidWorld>([threads] {
        khy::RigidWorld::Settings s;
        s.threads = threads;
        return s;
    }());
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    h.world->add(g);
    const TriMesh m = tray();
    const khy::shapecook::Result cooked = k == Kind::Cooked ? khy::shapecook::cook(m.points, m.indices, {}) : khy::shapecook::Result{};
    const khy::RigidWorld::BodyDesc d0 = shapeOf(m, k, cooked);
    h.parts = partsOf(d0);
    uint32_t seed = 12345u;
    auto next = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / float(1u << 24);
    };
    for (int n = 0; n < count; ++n) {
        khy::RigidWorld::BodyDesc d = d0;
        const int layer = n / 25, cell = n % 25;
        d.position = glm::vec3((float(cell % 5) - 2.0f) * 1.1f + 0.3f * (next() - 0.5f), 0.3f + float(layer) * 0.75f,
                               (float(cell / 5) - 2.0f) * 0.75f + 0.3f * (next() - 0.5f));
        d.rotation = glm::angleAxis(0.6f * (next() - 0.5f), glm::normalize(glm::vec3(next() - 0.5f, 1.0f, next() - 0.5f)));
        h.trays.push_back(h.world->add(d));
    }
    return h;
}

} // namespace kontact_heap
