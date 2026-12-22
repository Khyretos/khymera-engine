// RigidWorld::Shape::DistanceMap for Jolt (JoltDistanceMap.h): a Jolt shape type of our own. A body is its points and
// its distance map (khy/DistanceMap.h). Two such bodies touch where the points of one are inside the map of the other,
// both ways round, so a ring keeps its hole and a cup its inside with no hand-made collision shapes.
//
// Three rules turn the touching points into contacts the solver stays calm with (measured in the contact theory tests
// of 2026-11-30, research/contact-theory.md, sections 8 and 11):
//  - One plane per pair: every touching point of one pair that pushes about the same way becomes one flat patch of at
//    most four spread-out corners (the deepest, the one farthest from it, and the widest to each side), all pushing
//    along one direction. Without it the solver gets a slightly different push for every point and the body jitters;
//    the step of a pile of 1 000 went from 19.3 ms to 10.1 ms with it.
//  - The gap rule: before two bodies touch, only the nearest point counts, as "this gap may close and no more". Far
//    points never vote on the direction. Bodies more than 20 mm inside each other went from 22.5% of the touches to
//    8.6% (0.7% with two physics steps per frame).
//  - Points count from 2 mm without the gap rule, not from Jolt's 20 mm look-ahead: many near-misses round a curve
//    each push a little differently.
//  - Look at the next frame (the path check, castMapOntoMap below): a fast body is stopped where its path first
//    touches, so it is never centimetres inside something before a contact exists. With the gap rule, two steps per
//    frame and 1 mm of allowed overlap, a pile of 1 000 ended with no pair deeper than 7 mm, as hulls do (section 14).
// Against a box (floors and walls) the points are tested against the box's sides; against a convex hull (a crate: a
// shape without dents is its own hull) against the hull's sides, and the hull's corners in the map; against a ball its
// middle is looked up in the map. Against every other shape (a level's triangle mesh, a character's capsule) the body
// answers as its convex hull, the way it would without a map.
#include "JoltDistanceMap.h"

#include "khy/DevTools.h"
#include "khy/DistanceMap.h"

#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollidePointResult.h>
#include <Jolt/Core/Profiler.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollideSoftBodyVertexIterator.h>
#include <Jolt/Physics/Collision/CollisionDispatch.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/TransformedShape.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <utility>

#if defined(JPH_EXTERNAL_PROFILE)
using JPH::ExternalProfileMeasurement; // JPH_PROFILE names it without JPH:: (G361, KHY_JOLT_PROFILE builds only)
#endif


namespace khy {
namespace {

constexpr JPH::EShapeSubType kMapType = JPH::EShapeSubType::User1;
constexpr float kTouch = 0.002f;  // m: closer than this is touching
constexpr float kSameWayCos = 0.996f; // touches that push within about 5 degrees of each other are one patch
constexpr float kPlaneCos = 0.7f; // pushes within about 45 degrees of the pair's own direction are its plane

glm::vec3 toG(JPH::Vec3Arg v) { return glm::vec3(v.GetX(), v.GetY(), v.GetZ()); }
JPH::Vec3 toJ(const glm::vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }

// A placement: p' = R p + t, R kept as its three columns.
struct Place {
    glm::vec3 c0, c1, c2, t;
    explicit Place(JPH::Mat44Arg m) : c0(toG(m.GetAxisX())), c1(toG(m.GetAxisY())), c2(toG(m.GetAxisZ())), t(toG(m.GetTranslation())) {}
    glm::vec3 point(const glm::vec3& p) const { return c0 * p.x + c1 * p.y + c2 * p.z + t; }
    glm::vec3 dir(const glm::vec3& d) const { return c0 * d.x + c1 * d.y + c2 * d.z; }
    glm::vec3 invPoint(const glm::vec3& p) const {
        const glm::vec3 q = p - t;
        return {glm::dot(c0, q), glm::dot(c1, q), glm::dot(c2, q)};
    }
};

class MapShape final : public JPH::Shape {
public:
    MapShape() : JPH::Shape(JPH::EShapeType::User1, kMapType) {}

    std::vector<glm::vec3> points; // what this body is felt with, relative to its centre of mass
    DistanceMap map;               // of its faces, in the same space
    JPH::ShapeRefC hull;           // its convex hull: mass, and what every shape but a map body or a box meets
    JPH::AABox bounds;
    JPH::MassProperties mass;
    float volume = 0.0f, radius = 0.0f;
    JoltMapRules rules;

    JPH::Vec3 GetCenterOfMass() const override { return hull->GetCenterOfMass(); }
    JPH::AABox GetLocalBounds() const override { return bounds; }
    // G300: the touches of one pair carry the way they push in their sub-shape id (kAxisBits, see add()).
    JPH::uint GetSubShapeIDBitsRecursive() const override;
    // The thinnest of: its wrap, and its own thickest part (a cup's wall). Jolt checks the path of a body that moves more
    // than a share of this in one step, so with the wrap's value alone a cup could jump its own wall's width unchecked.
    float GetInnerRadius() const override { return inner; }
    float inner = 0.0f;

    // The points in groups, made once when the shape is made ("prepare the model once", Kees 2026-11-30): a tree of
    // balls, each holding the points inside it. A touch test asks a whole ball first and skips every point in it when
    // the ball is too far from the other body, so two things that touch at one spot ask only the points near that spot.
    struct Group {
        glm::vec3 middle{0.0f};
        float radius = 0.0f;
        uint32_t first = 0, count = 0; // its points: points[first .. first + count)
        uint32_t left = 0, right = 0;  // its two halves (0: none, the points are asked one by one)
    };
    std::vector<Group> groups; // groups[0] holds everything
    void makeGroups() {
        groups.clear();
        if (points.empty()) return;
        groups.reserve(points.size() / 4 + 2);
        groups.push_back({});
        makeGroup(0, 0, uint32_t(points.size()));
    }
    // After points moved a little (a dent): every ball that holds a moved point is fitted again round its points. The
    // points stay in their groups, so nothing is sorted and most balls are left alone.
    void refitGroups(const std::vector<uint32_t>& moved) { // the moved points, lowest first
        for (Group& g : groups) {
            const auto next = std::lower_bound(moved.begin(), moved.end(), g.first);
            if (next == moved.end() || *next >= g.first + g.count) continue; // none of its points moved
            glm::vec3 lo(1e30f), hi(-1e30f);
            for (uint32_t i = g.first; i < g.first + g.count; ++i) {
                lo = glm::min(lo, points[i]);
                hi = glm::max(hi, points[i]);
            }
            g.middle = (lo + hi) * 0.5f;
            g.radius = 0.0f;
            for (uint32_t i = g.first; i < g.first + g.count; ++i) g.radius = std::max(g.radius, glm::length(points[i] - g.middle));
        }
    }
    // far(middle, radius): true when nothing within `radius` of `middle` can touch. each(point): one point to test.
    template <class Far, class Each>
    void pointsNear(const Far& far, const Each& each) const {
        if (groups.empty()) return;
        uint32_t stack[64];
        int top = 0;
        stack[top++] = 0;
        while (top > 0) {
            const Group& g = groups[stack[--top]];
            if (far(g.middle, g.radius)) continue;
            if (g.left == 0 || top + 2 > 64) {
                for (uint32_t i = g.first; i < g.first + g.count; ++i) each(points[i]);
                continue;
            }
            stack[top++] = g.left;
            stack[top++] = g.right;
        }
    }

private:
    void makeGroup(uint32_t index, uint32_t first, uint32_t count) {
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (uint32_t i = first; i < first + count; ++i) {
            lo = glm::min(lo, points[i]);
            hi = glm::max(hi, points[i]);
        }
        Group g;
        g.middle = (lo + hi) * 0.5f;
        g.first = first;
        g.count = count;
        for (uint32_t i = first; i < first + count; ++i) g.radius = std::max(g.radius, glm::length(points[i] - g.middle));
        if (count > 4) { // halved at the middle point along its longest side
            const glm::vec3 size = hi - lo;
            const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
            const uint32_t half = count / 2;
            std::nth_element(points.begin() + first, points.begin() + first + half, points.begin() + first + count,
                             [axis](const glm::vec3& a, const glm::vec3& b) { return a[axis] < b[axis]; });
            g.left = uint32_t(groups.size());
            groups.push_back({});
            g.right = uint32_t(groups.size());
            groups.push_back({});
            groups[index] = g;
            makeGroup(g.left, first, half);
            makeGroup(g.right, first + half, count - half);
            return;
        }
        groups[index] = g;
    }

public:
    JPH::MassProperties GetMassProperties() const override { return mass; }
    const JPH::PhysicsMaterial* GetMaterial(const JPH::SubShapeID&) const override { return JPH::PhysicsMaterial::sDefault; }
    JPH::Vec3 GetSurfaceNormal(const JPH::SubShapeID&, JPH::Vec3Arg p) const override { return toJ(map.wayOut(toG(p))); }
    // Floats as its hull would, scaled to its own volume (a cup is not yet filled by the water round it).
    void GetSubmergedVolume(JPH::Mat44Arg com, JPH::Vec3Arg scale, const JPH::Plane& surface, float& total, float& submerged,
                            JPH::Vec3& centre JPH_IF_DEBUG_RENDERER(, JPH::RVec3Arg base)) const override {
        hull->GetSubmergedVolume(com, scale, surface, total, submerged, centre JPH_IF_DEBUG_RENDERER(, base));
        const float share = total > 1e-9f ? volume / total : 1.0f;
        total *= share;
        submerged *= share;
    }
#ifdef JPH_DEBUG_RENDERER
    void Draw(JPH::DebugRenderer*, JPH::RMat44Arg, JPH::Vec3Arg, JPH::ColorArg, bool, bool) const override {}
#endif
    // A ray walks through the map in steps of the distance it reads there (sphere tracing, Hart 1996) until it is on the
    // surface or out of the box.
    bool CastRay(const JPH::RayCast& ray, const JPH::SubShapeIDCreator& creator, JPH::RayCastResult& hit) const override {
        const glm::vec3 o = toG(ray.mOrigin), d = toG(ray.mDirection);
        const float length = glm::length(d);
        if (length < 1e-9f) return false;
        const glm::vec3 lo = map.boxMin(), hi = map.boxMax();
        float t0 = 0.0f, t1 = 1.0f;
        for (int a = 0; a < 3; ++a) {
            if (std::fabs(d[a]) < 1e-12f) {
                if (o[a] < lo[a] || o[a] > hi[a]) return false;
                continue;
            }
            float x0 = (lo[a] - o[a]) / d[a], x1 = (hi[a] - o[a]) / d[a];
            if (x0 > x1) std::swap(x0, x1);
            t0 = std::max(t0, x0);
            t1 = std::min(t1, x1);
        }
        if (t0 > t1) return false;
        const float fine = map.cellSize() * 0.02f;
        float t = t0 + 1e-5f;
        for (int step = 0; step < 96 && t < t1; ++step) {
            float distance = 0.0f;
            if (!map.sample(o + d * t, distance)) break;
            if (distance <= fine) {
                if (t >= hit.mFraction) return false;
                hit.mFraction = t;
                hit.mSubShapeID2 = creator.GetID();
                return true;
            }
            t += std::max(distance, fine) / length;
        }
        return false;
    }
    void CastRay(const JPH::RayCast& ray, const JPH::RayCastSettings&, const JPH::SubShapeIDCreator& creator, JPH::CastRayCollector& collector,
                 const JPH::ShapeFilter&) const override {
        JPH::RayCastResult hit;
        hit.mFraction = collector.GetEarlyOutFraction();
        if (!CastRay(ray, creator, hit)) return;
        hit.mBodyID = JPH::TransformedShape::sGetBodyID(collector.GetContext());
        collector.AddHit(hit);
    }
    void CollidePoint(JPH::Vec3Arg p, const JPH::SubShapeIDCreator& creator, JPH::CollidePointCollector& collector, const JPH::ShapeFilter&) const override {
        float distance = 0.0f;
        if (map.sample(toG(p), distance) && distance < 0.0f)
            collector.AddHit({JPH::TransformedShape::sGetBodyID(collector.GetContext()), creator.GetID()});
    }
    void CollideSoftBodyVertices(JPH::Mat44Arg com, JPH::Vec3Arg scale, const JPH::CollideSoftBodyVertexIterator& vertices, JPH::uint count,
                                 int index) const override {
        if (!rules.clothOnFaces) {
            hull->CollideSoftBodyVertices(com, scale, vertices, count, index); // cloth lies on its hull
            return;
        }
        // Cloth on the real faces: every cloth point reads its distance in the map and gets the plane of the
        // nearest face. A point outside the map's box reads at the nearest spot of the box and adds the way there.
        // G442: away from the faces the way out comes from the same cell read as the distance (DistanceMap::sample
        // with a way out), and a point far from the box is dropped before any read. KHY_KONTACT_CLOTH_NORMAL=old: wayOut()'s six extra
        // samples, as before (same-build A/B).
        static const bool oldNormal = !clothWayOutFromOneRead(dev::env("KHY_KONTACT_CLOTH_NORMAL"));
        const JPH::Mat44 back = com.InversedRotationTranslation();
        const glm::vec3 lo = map.boxMin(), hi = map.boxMax();
        for (JPH::CollideSoftBodyVertexIterator v = vertices, end = vertices + int(count); v != end; ++v) {
            if (v.GetInvMass() <= 0.0f) continue;
            const JPH::Vec3 at = v.GetPosition();
            const glm::vec3 p = toG(back * at), q = glm::clamp(p, lo, hi);
            const glm::vec3 off = p - q;
            const float outside2 = glm::dot(off, off);
            if (outside2 > 0.25f * 0.25f) continue; // far from the box: nothing to rest on this step
            float distance = 0.0f;
            glm::vec3 out(0.0f, 1.0f, 0.0f);
            if (oldNormal ? !map.sample(q, distance) : !map.sample(q, distance, out)) continue;
            distance += std::sqrt(outside2);
            if (!v.UpdatePenetration(-distance)) continue;
            // Within a cell of the faces (touching, or inside a thin wall) the six-sample way out is kept: the one-cell
            // slope bends where a wall is thinner than a cell (DistanceMap.ASheetSinksIntoABowlOnItsRealFaces). Further
            // out a plane only has to hold the point off, and most points are there.
            if (oldNormal || distance < map.cellSize()) out = map.wayOut(q);
            const JPH::Vec3 normal = com.Multiply3x3(toJ(out)).NormalizedOr(JPH::Vec3::sAxisY());
            v.SetCollision(JPH::Plane::sFromPointAndNormal(at - normal * distance, normal), index);
        }
    }
    void GetTrianglesStart(GetTrianglesContext& context, const JPH::AABox& box, JPH::Vec3Arg position, JPH::QuatArg rotation, JPH::Vec3Arg scale) const override {
        hull->GetTrianglesStart(context, box, position, rotation, scale);
    }
    int GetTrianglesNext(GetTrianglesContext& context, int wanted, JPH::Float3* out, const JPH::PhysicsMaterial** materials) const override {
        return hull->GetTrianglesNext(context, wanted, out, materials);
    }
    Stats GetStats() const override { return Stats(sizeof(*this) + points.size() * sizeof(glm::vec3) + map.bytes(), 0); }
    float GetVolume() const override { return volume; }
};

// One touching point of a pair: where on each body, the direction body 2 has to move to come free, and how deep
// (negative: still that far apart).
struct Touch {
    glm::vec3 on1, on2, axis;
    float depth;
};

// G300 (QUICK WINS 2026-12-06: the DistanceMap tests stopped on a Jolt check of debug builds, the same contact pair
// reported twice). Jolt sorts a pair's touches into manifolds by their normal (PhysicsSystem's reduction collector: a
// touch joins the first manifold whose first normal is within mContactNormalCosMaxDeltaRotation, 5 degrees by
// default) and keeps each manifold under its pair of sub-shape ids. A distance map is one shape with no parts, so every
// touch had the same id and two manifolds of one pair (a ring touching a ring on both sides) collided in the contact
// cache (LockFreeHashMap::Create: the key is there already; a release build kept one and lost the other's warm start).
// Each touch now carries the cell of an octahedral map of its push direction, 120 x 120 cells of about 2.3 degrees: two
// touches in one cell are always within 5 degrees, so they join one manifold, and two manifolds never share an id. The
// same direction gets the same id frame after frame, so the warm start finds its manifold again (as a mesh's triangle
// ids do). 14 bits; the all-ones value (Jolt's "no id") is never used.
constexpr JPH::uint kAxisBits = 14;
constexpr int kAxisCells = 120;

JPH::uint axisCell(const glm::vec3& axis) {
    const float l1 = std::abs(axis.x) + std::abs(axis.y) + std::abs(axis.z);
    if (l1 < 1e-12f) return 0;
    glm::vec2 o(axis.x / l1, axis.z / l1);
    if (axis.y < 0.0f) o = glm::vec2((1.0f - std::abs(o.y)) * (o.x >= 0.0f ? 1.0f : -1.0f), (1.0f - std::abs(o.x)) * (o.y >= 0.0f ? 1.0f : -1.0f));
    const int u = std::clamp(int((o.x * 0.5f + 0.5f) * float(kAxisCells)), 0, kAxisCells - 1);
    const int v = std::clamp(int((o.y * 0.5f + 0.5f) * float(kAxisCells)), 0, kAxisCells - 1);
    return JPH::uint(u + v * kAxisCells);
}

void add(JPH::CollideShapeCollector& collector, const Touch& c, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2) {
    collector.AddHit(JPH::CollideShapeResult(toJ(c.on1), toJ(c.on2), toJ(c.axis), c.depth, s1.PushID(axisCell(c.axis), kAxisBits).GetID(), s2.GetID(),
                                             JPH::TransformedShape::sGetBodyID(collector.GetContext())));
}

JPH::uint MapShape::GetSubShapeIDBitsRecursive() const { return kAxisBits; }

// How the two bodies of the pair under test move (JoltMapLookAhead writes it, the touch tests take it).
struct PairMotion {
    bool known = false;
    const JPH::Shape* first = nullptr;                // body 1's shape, to tell which way round a test was handed the pair
    const JPH::Shape* second = nullptr;               // body 2's
    glm::vec3 v1{0.0f}, w1{0.0f}, v2{0.0f}, w2{0.0f}; // m/s and rad/s, body 1 and body 2
    float seconds = 0.0f;                             // one collision step
    glm::vec3 at1{0.0f}, at2{0.0f};                   // their centres of mass (the test fills these in)
    bool hit = false;                                 // something on the pair can travel more than kHitTravel this step
};
thread_local PairMotion t_motion;
// Worlds inside their step. Outside a step (a query) nothing a step left behind is ever used.
std::atomic<int> g_stepping{0};
// How many steps ahead a point that is closing its gap already counts. One, "predict one frame": measured on rings
// dropped over a pole, 0 steps leaves 25 to 38 mm overlap at the landing, 1 step 3 to 9.5 mm, 2 steps 2.5 to 7 mm but
// a pile of 300 then costs about half more (report section 25).
constexpr float kAhead = 1.0f;
// In a step where something on the pair can travel more than kHitTravel, every point within kHitNear counts, closing or
// not (rings tumbling onto rings: 30 mm overlap for a frame without, 5 mm with; at 2 cm or more for kHitNear, or in
// every step, a pile of 300 costs half more and rests worse; report section 25).
constexpr float kHitTravel = 0.02f, kHitNear = 0.01f;

// The pair's motion as a test sees it: its `shape1` is body 1 (Jolt hands some pairs over the other way round). Also
// widens `reach` to as far as anything on either body can close in within the look-ahead; r1, r2: how far each body
// reaches from its centre of mass.
PairMotion takeMotion(const JPH::Shape* shape1, const JPH::Shape* shape2, bool wanted, const glm::vec3& at1, const glm::vec3& at2, float r1, float r2, float& reach) {
    PairMotion m = t_motion;
    t_motion.known = false;
    m.known = m.known && wanted && g_stepping.load(std::memory_order_relaxed) > 0 &&
              ((m.first == shape1 && m.second == shape2) || (m.first == shape2 && m.second == shape1));
    if (!m.known) return m;
    if (m.first != shape1) {
        std::swap(m.v1, m.v2);
        std::swap(m.w1, m.w2);
    }
    m.at1 = at1;
    m.at2 = at2;
    const float fastest = glm::length(m.v1 - m.v2) + glm::length(m.w1) * r1 + glm::length(m.w2) * r2;
    reach = std::max(reach, std::min(kTouch + kAhead * fastest * m.seconds, r1 + r2));
    m.hit = reach > kHitTravel;
    return m;
}

// The gap rule: not touching yet = the nearest point alone; touching = the touching points alone. With the pair's
// motion known it looks ahead: a point also counts when it will close its gap within kAhead steps, and in the step
// of a hit when it is within kHitNear.
void gapRule(std::vector<Touch>& f, const PairMotion* motion) {
    if (f.empty()) return;
    if (motion && motion->known) {
        size_t nearest = 0, n = 0;
        for (size_t i = 1; i < f.size(); ++i)
            if (f[i].depth > f[nearest].depth) nearest = i;
        const Touch alone = f[nearest];
        for (size_t i = 0; i < f.size(); ++i) {
            const Touch& c = f[i];
            const float gap = -c.depth;
            bool counts = gap <= kTouch || (motion->hit && gap <= kHitNear);
            if (!counts) {
                const glm::vec3 passing = motion->v1 + glm::cross(motion->w1, c.on1 - motion->at1) - motion->v2 - glm::cross(motion->w2, c.on2 - motion->at2);
                counts = gap <= kTouch + glm::dot(passing, c.axis) * kAhead * motion->seconds; // axis: from body 1 towards body 2
            }
            if (counts) f[n++] = c;
        }
        f.resize(n);
        if (f.empty()) f.push_back(alone);
        return;
    }
    size_t best = 0;
    for (size_t i = 1; i < f.size(); ++i)
        if (f[i].depth > f[best].depth) best = i;
    if (f[best].depth < -kTouch) {
        const Touch keep = f[best];
        f.assign(1, keep);
        return;
    }
    size_t n = 0;
    for (size_t i = 0; i < f.size(); ++i)
        if (f[i].depth >= -kTouch) f[n++] = f[i];
    f.resize(n);
}

// One plane per pair, then to Jolt.
void emit(std::vector<Touch>& f, const JoltMapRules& rules, JPH::CollideShapeCollector& collector, const JPH::SubShapeIDCreator& s1,
          const JPH::SubShapeIDCreator& s2, const PairMotion* motion = nullptr, bool ruled = false) {
    if (rules.gapRule && !ruled) gapRule(f, motion);
    if (f.empty()) return;
    glm::vec3 n(0.0f);
    if (rules.onePlane)
        for (const Touch& c : f) n += c.axis * (std::max(c.depth, 0.0f) + kTouch); // deeper points weigh more
    const float l = glm::length(n);
    if (!rules.onePlane || l < 1e-9f) {
        // Every touch its own direction, but not every touch: touches that push the same way (within kSameWayCos) are
        // one patch, and of a patch its deepest and its three farthest-apart touches hold it as well as all of them.
        // No direction is changed. Six drops of a pile of 300: pairs deeper than 2 mm 13 to 30 against 32 to 51 with
        // every touch handed over, deepest 3.6 to 5.1 mm against 3.9 to 6.3; at 10 degrees a crate sat 13 mm in a cup.
        if (f.size() <= 4) {
            for (const Touch& c : f) add(collector, c, s1, s2);
            return;
        }
        thread_local std::vector<char> taken;
        thread_local std::vector<uint32_t> group;
        taken.assign(f.size(), 0);
        for (size_t left = f.size(); left > 0;) {
            size_t seed = f.size();
            for (size_t i = 0; i < f.size(); ++i)
                if (!taken[i] && (seed == f.size() || f[i].depth > f[seed].depth)) seed = i;
            group.clear();
            for (size_t i = 0; i < f.size(); ++i)
                if (!taken[i] && glm::dot(f[i].axis, f[seed].axis) > kSameWayCos) {
                    taken[i] = 1;
                    --left;
                    group.push_back(uint32_t(i));
                }
            if (group.size() <= 4) {
                for (uint32_t i : group) add(collector, f[i], s1, s2);
                continue;
            }
            uint32_t pick[4] = {uint32_t(seed), uint32_t(seed), uint32_t(seed), uint32_t(seed)};
            float far = -1.0f;
            for (uint32_t i : group) {
                const glm::vec3 d = f[i].on1 - f[seed].on1;
                const float v = glm::dot(d, d);
                if (v > far) { far = v; pick[1] = i; }
            }
            const glm::vec3 side = glm::cross(f[seed].axis, f[pick[1]].on1 - f[seed].on1);
            float hi = 0.0f, lo = 0.0f;
            for (uint32_t i : group) {
                const float v = glm::dot(f[i].on1 - f[seed].on1, side);
                if (v > hi) { hi = v; pick[2] = i; }
                if (v < lo) { lo = v; pick[3] = i; }
            }
            for (int i = 0; i < 4; ++i) {
                bool again = false;
                for (int j = 0; j < i; ++j) again = again || pick[j] == pick[i];
                if (!again) add(collector, f[pick[i]], s1, s2);
            }
        }
        return;
    }
    n /= l;
    thread_local std::vector<Touch> in;
    in.clear();
    for (const Touch& c : f) {
        if (glm::dot(c.axis, n) > kPlaneCos) in.push_back(c);
        else add(collector, c, s1, s2); // pushes another way (the far side of a ring's tube): its own contact
    }
    if (in.size() > 4) {
        size_t pick[4] = {0, 0, 0, 0};
        for (size_t i = 1; i < in.size(); ++i)
            if (in[i].depth > in[pick[0]].depth) pick[0] = i;
        float far = -1.0f;
        for (size_t i = 0; i < in.size(); ++i) {
            const glm::vec3 d = in[i].on1 - in[pick[0]].on1;
            const float v = glm::dot(d, d);
            if (v > far) {
                far = v;
                pick[1] = i;
            }
        }
        const glm::vec3 side = glm::cross(n, in[pick[1]].on1 - in[pick[0]].on1);
        float hi = 0.0f, lo = 0.0f;
        pick[2] = pick[3] = pick[0];
        for (size_t i = 0; i < in.size(); ++i) {
            const float v = glm::dot(in[i].on1 - in[pick[0]].on1, side);
            if (v > hi) {
                hi = v;
                pick[2] = i;
            }
            if (v < lo) {
                lo = v;
                pick[3] = i;
            }
        }
        const Touch keep[4] = {in[pick[0]], in[pick[1]], in[pick[2]], in[pick[3]]};
        in.clear();
        for (size_t i = 0; i < 4; ++i) {
            bool again = false;
            for (size_t j = 0; j < i; ++j) again = again || pick[j] == pick[i];
            if (!again) in.push_back(keep[i]);
        }
    }
    for (Touch& c : in) {
        c.axis = n;
        add(collector, c, s1, s2);
    }
}

// From how far apart points already count.
float reachOf(const JoltMapRules& rules, const JPH::CollideShapeSettings& settings) {
    return rules.gapRule ? settings.mMaxSeparationDistance : std::min(settings.mMaxSeparationDistance, kTouch);
}

// True when no point within `radius` of `q` (the map's space) can be a touch within `reach`: the ball lies outside the
// map's box, or the map reads more than radius + reach there. The map's distance never changes faster than the
// distance walked; a quarter cell is allowed for what its cells round off (they round a ridge down, which only asks
// more points, and bulge up by far less than that near a face). Skipping the balls outside the box took 40% off the
// touch finding of two map bodies in the landing second of a pile of 600 (report section 26).
bool tooFar(const DistanceMap& map, const glm::vec3& q, float radius, float reach) {
    const glm::vec3 lo = map.boxMin(), hi = map.boxMax();
    const glm::vec3 out = glm::max(glm::max(lo - q, q - hi), glm::vec3(0.0f));
    const float outside = glm::dot(out, out);
    // The map answers inside its box only, so points outside it are never touches: a ball wholly outside holds none.
    if (outside > radius * radius) return true;
    const float within = radius + reach + 0.25f * map.cellSize();
    float d = 0.0f;
    if (outside == 0.0f) return map.sample(q, d) && d > within;
    // Middle outside, ball reaching in: read the map at the nearest spot inside. The distance never changes faster
    // than the distance walked, so the ball's part inside is at least that reading less the walk from the faces.
    const glm::vec3 edge(0.01f * map.cellSize());
    return map.sample(glm::clamp(q, lo + edge, hi - edge), d) && d - std::sqrt(outside) - 0.02f * map.cellSize() > within;
}

void collideMapMap(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg, JPH::Vec3Arg, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                   const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                   JPH::CollideShapeCollector& collector, const JPH::ShapeFilter&) {
    JPH_PROFILE("kontact map vs map"); // G361: Kontact's own contact generation, a zone with KHY_JOLT_PROFILE
    const MapShape* a = static_cast<const MapShape*>(shape1);
    const MapShape* b = static_cast<const MapShape*>(shape2);
    const Place ta(com1), tb(com2);
    float reach = reachOf(a->rules, settings);
    // In a step of the world the pair's motion is known: look as far ahead as anything on either body can close in.
    const PairMotion motion = takeMotion(shape1, shape2, a->rules.gapRule, ta.t, tb.t, a->radius, b->radius, reach);
    const bool ahead = motion.known;
    const glm::vec3 apart = tb.t - ta.t;
    const float most = a->radius + b->radius + reach;
    if (glm::dot(apart, apart) > most * most) return;
    thread_local std::vector<Touch> f;
    f.clear();
    // First only how far each point is; the way out (six more readings of the map) is read for the points that count:
    // with the gap rule that is the nearest one alone until something touches.
    struct Near {
        glm::vec3 w, q;
        float d;
        bool aInB;
    };
    thread_local std::vector<Near> near;
    // How far to look at one spot. The pair's `reach` is as far as its fastest point can close in, but a point counts
    // only by how fast the two bodies pass each other where it is (the loop below): where a thing rolls or pivots on
    // another that is next to nothing, and most of what is read lies there. So with the motion known, a ball of points
    // is asked only as far as anything in it can count. The touches that come out are the same, bit for bit, with 41 to
    // 43% fewer points read in piles of 100, 300 and 600 (report section 43).
    const float spin = glm::length(motion.w1) + glm::length(motion.w2);
    const float step = kAhead * motion.seconds;
    const auto read = [&](bool tight) {
        near.clear();
        const auto within = [&](const glm::vec3& w, float radius) {
            if (!tight) return reach;
            const glm::vec3 passing = motion.v1 + glm::cross(motion.w1, w - ta.t) - motion.v2 - glm::cross(motion.w2, w - tb.t);
            const float counts = kTouch + (glm::length(passing) + spin * radius) * step;
            return std::min(reach, motion.hit ? std::max(counts, kHitNear) : counts);
        };
        a->pointsNear(
            [&](const glm::vec3& middle, float radius) {
                const glm::vec3 w = ta.point(middle);
                return tooFar(b->map, tb.invPoint(w), radius, within(w, radius));
            },
            [&](const glm::vec3& p) { // a's points in b's map
                const glm::vec3 w = ta.point(p), q = tb.invPoint(w);
                float d = 0.0f;
                if (b->map.sample(q, d) && d <= within(w, 0.0f)) near.push_back({w, q, d, true});
            });
        b->pointsNear(
            [&](const glm::vec3& middle, float radius) {
                const glm::vec3 w = tb.point(middle);
                return tooFar(a->map, ta.invPoint(w), radius, within(w, radius));
            },
            [&](const glm::vec3& p) { // b's points in a's map
                const glm::vec3 w = tb.point(p), q = ta.invPoint(w);
                float d = 0.0f;
                if (a->map.sample(q, d) && d <= within(w, 0.0f)) near.push_back({w, q, d, false});
            });
    };
    const bool tight = ahead && a->rules.gapRule;
    read(tight);
    if (near.empty() && !tight) return;
    float least = 1e30f;
    size_t nearest = 0;
    for (size_t i = 0; i < near.size(); ++i)
        if (near[i].d < least) {
            least = near[i].d;
            nearest = i;
        }
    // The gap rule, with its look-ahead: a point counts when it touches, or when at the speed it closes its gap it will
    // touch within kAhead steps. When no point counts, the nearest one alone does.
    const bool hit = motion.hit;
    bool counted = false;
    for (size_t i = 0; i < near.size(); ++i) {
        const Near& c = near[i];
        if (a->rules.gapRule && c.d > kTouch) {
            if (!ahead) continue;
            // How fast a's matter passes b's at this spot (the same for a point of a and a point of b, but for its sign).
            const glm::vec3 passing = motion.v1 + glm::cross(motion.w1, c.w - ta.t) - motion.v2 - glm::cross(motion.w2, c.w - tb.t);
            const float mostHere = kAhead * motion.seconds;
            // A hit: something on this pair can travel more than kHitTravel this step. What is hit can see-saw up into
            // what hits it at a spot that was not closing at all, so in such a step every point within kHitNear counts.
            if (hit && c.d <= kHitNear) {
                const glm::vec3 o = c.aInB ? tb.dir(b->map.wayOut(c.q)) : -ta.dir(a->map.wayOut(c.q));
                f.push_back(c.aInB ? Touch{c.w, c.w - o * c.d, -o, -c.d} : Touch{c.w + o * c.d, c.w, -o, -c.d});
                counted = true;
                continue;
            }
            if (c.d > kTouch + glm::length(passing) * mostHere) continue; // not even straight at it
            const glm::vec3 out = c.aInB ? tb.dir(b->map.wayOut(c.q)) : -ta.dir(a->map.wayOut(c.q)); // from b towards a
            if (c.d > kTouch - glm::dot(passing, out) * mostHere) continue;
            f.push_back(c.aInB ? Touch{c.w, c.w - out * c.d, -out, -c.d} : Touch{c.w + out * c.d, c.w, -out, -c.d});
            counted = true;
            continue;
        }
        if (c.aInB) {
            const glm::vec3 out = tb.dir(b->map.wayOut(c.q));
            f.push_back({c.w, c.w - out * c.d, -out, -c.d});
        } else {
            const glm::vec3 out = ta.dir(a->map.wayOut(c.q));
            f.push_back({c.w - out * c.d, c.w, out, -c.d});
        }
        counted = true;
    }
    if (!counted) {
        if (tight) { // nothing counts: the nearest point alone does, and that one is looked for as far as the pair reaches
            read(false);
            if (near.empty()) return;
            least = 1e30f;
            nearest = 0;
            for (size_t i = 0; i < near.size(); ++i)
                if (near[i].d < least) {
                    least = near[i].d;
                    nearest = i;
                }
        }
        const Near& c = near[nearest];
        if (c.aInB) {
            const glm::vec3 out = tb.dir(b->map.wayOut(c.q));
            f.push_back({c.w, c.w - out * c.d, -out, -c.d});
        } else {
            const glm::vec3 out = ta.dir(a->map.wayOut(c.q));
            f.push_back({c.w - out * c.d, c.w, out, -c.d});
        }
    }
    emit(f, a->rules, collector, s1, s2, nullptr, true);
}

// A map body against a box: its points against the box's sides.
void collideMapBox(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg, JPH::Vec3Arg scale2, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                   const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                   JPH::CollideShapeCollector& collector, const JPH::ShapeFilter&) {
    JPH_PROFILE("kontact map vs box"); // G361: Kontact's own contact generation, a zone with KHY_JOLT_PROFILE
    const MapShape* a = static_cast<const MapShape*>(shape1);
    const glm::vec3 h = toG(static_cast<const JPH::BoxShape*>(shape2)->GetHalfExtent() * scale2.Abs());
    const Place ta(com1), tb(com2);
    float reach = reachOf(a->rules, settings);
    const PairMotion motion = takeMotion(shape1, shape2, a->rules.gapRule, ta.t, tb.t, a->radius, glm::length(h), reach);
    thread_local std::vector<Touch> f;
    f.clear();
    const auto far = [&](const glm::vec3& middle, float radius) {
        const glm::vec3 q = tb.invPoint(ta.point(middle));
        return std::max({std::fabs(q.x) - h.x, std::fabs(q.y) - h.y, std::fabs(q.z) - h.z}) > radius + reach;
    };
    a->pointsNear(far, [&](const glm::vec3& p) {
        const glm::vec3 w = ta.point(p), q = tb.invPoint(w);
        const float dx = std::fabs(q.x) - h.x, dy = std::fabs(q.y) - h.y, dz = std::fabs(q.z) - h.z;
        const float d = std::max({dx, dy, dz});
        if (d > reach) return;
        glm::vec3 n(0.0f);
        if (d == dx) n.x = q.x < 0 ? -1.0f : 1.0f;
        else if (d == dy) n.y = q.y < 0 ? -1.0f : 1.0f;
        else n.z = q.z < 0 ? -1.0f : 1.0f;
        const glm::vec3 out = tb.dir(n);
        f.push_back({w, w - out * d, -out, -d});
    });
    emit(f, a->rules, collector, s1, s2, &motion);
}

void collideMapAsHull(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg scale1, JPH::Vec3Arg scale2, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                      const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                      JPH::CollideShapeCollector& collector, const JPH::ShapeFilter& filter);

// How far `p` (the hull's space) is outside a convex hull: the largest distance to one of its side planes, and that
// plane's direction. Exact inside and in front of a side; near an edge or a corner it reads a little short, which
// only makes a touch be seen a hair early.
float outsideHull(const JPH::ConvexHullShape* hull, const glm::vec3& p, glm::vec3& out) {
    float most = -1e30f;
    const JPH::Vec3 jp = toJ(p);
    for (const JPH::Plane& plane : hull->GetPlanes()) {
        const float d = plane.SignedDistance(jp);
        if (d > most) {
            most = d;
            out = toG(plane.GetNormal());
        }
    }
    return most;
}

// A map body against a convex hull (a crate, a plank: shapes without dents are hulls, their hull is their faces):
// the map body's points against the hull's sides, and the hull's corners in the map.
void collideMapHull(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg scale1, JPH::Vec3Arg scale2, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                    const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                    JPH::CollideShapeCollector& collector, const JPH::ShapeFilter& filter) {
    JPH_PROFILE("kontact map vs hull"); // G361: Kontact's own contact generation, a zone with KHY_JOLT_PROFILE
    if (!scale2.IsClose(JPH::Vec3::sReplicate(1.0f))) { // a scaled hull: as hull against hull
        collideMapAsHull(shape1, shape2, scale1, scale2, com1, com2, s1, s2, settings, collector, filter);
        return;
    }
    const MapShape* a = static_cast<const MapShape*>(shape1);
    const JPH::ConvexHullShape* hull = static_cast<const JPH::ConvexHullShape*>(shape2);
    const Place ta(com1), tb(com2);
    float reach = reachOf(a->rules, settings);
    const float hullRadius = hull->GetLocalBounds().GetExtent().Length();
    const PairMotion motion = takeMotion(shape1, shape2, a->rules.gapRule, ta.t, tb.t, a->radius, hullRadius, reach);
    const glm::vec3 apart = tb.t - ta.t;
    const float most = a->radius + hullRadius + reach;
    if (glm::dot(apart, apart) > most * most) return;
    thread_local std::vector<Touch> f;
    f.clear();
    const float r = hullRadius + reach;
    const auto far = [&](const glm::vec3& middle, float radius) { // outsideHull is the farthest side: never more than the true distance
        const glm::vec3 q = tb.invPoint(ta.point(middle));
        if (glm::dot(q, q) > (r + radius) * (r + radius)) return true;
        glm::vec3 n(0.0f, 1.0f, 0.0f);
        return outsideHull(hull, q, n) > radius + reach;
    };
    a->pointsNear(far, [&](const glm::vec3& p) { // the map body's points against the hull's sides
        const glm::vec3 w = ta.point(p), q = tb.invPoint(w);
        glm::vec3 n(0.0f, 1.0f, 0.0f);
        const float d = outsideHull(hull, q, n);
        if (d > reach) return;
        const glm::vec3 out = tb.dir(n);
        f.push_back({w, w - out * d, -out, -d});
    });
    const JPH::uint corners = hull->GetNumPoints();
    for (JPH::uint i = 0; i < corners; ++i) { // the hull's corners in the map
        const glm::vec3 w = tb.point(toG(hull->GetPoint(i))), q = ta.invPoint(w);
        float d = 0.0f;
        if (!a->map.sample(q, d) || d > reach) continue;
        const glm::vec3 out = ta.dir(a->map.wayOut(q));
        f.push_back({w - out * d, w, out, -d});
    }
    // The hull's edges in the map. A crate's edge can press into a round side between two of the map body's points and
    // with both its corners far outside; then neither loop above sees it. Each edge is walked through the map in steps
    // of the distance read there (the map never changes faster than 1 per metre), and its deepest spot is one touch.
    thread_local std::vector<JPH::uint> face;
    const float cell = a->map.cellSize();
    const glm::vec3 lo = a->map.boxMin(), hi = a->map.boxMax();
    const JPH::uint faces = hull->GetNumFaces();
    for (JPH::uint k = 0; k < faces; ++k) {
        const JPH::uint n = hull->GetNumVerticesInFace(k);
        face.resize(n);
        hull->GetFaceVertices(k, n, face.data());
        for (JPH::uint e = 0; e < n; ++e) {
            const JPH::uint i0 = face[e], i1 = face[(e + 1) % n];
            if (i0 > i1) continue; // every edge is on two faces: once
            const glm::vec3 p0 = ta.invPoint(tb.point(toG(hull->GetPoint(i0)))), dir = ta.invPoint(tb.point(toG(hull->GetPoint(i1)))) - p0;
            const float length = glm::length(dir);
            if (length < 2.0f * cell) continue; // its corners already speak for it
            float t0 = 0.0f, t1 = 1.0f; // the part of the edge inside the map's box
            for (int axis = 0; axis < 3 && t0 <= t1; ++axis) {
                if (std::fabs(dir[axis]) < 1e-9f) {
                    if (p0[axis] < lo[axis] || p0[axis] > hi[axis]) t1 = -1.0f;
                    continue;
                }
                float ta0 = (lo[axis] - p0[axis]) / dir[axis], ta1 = (hi[axis] - p0[axis]) / dir[axis];
                if (ta0 > ta1) std::swap(ta0, ta1);
                t0 = std::max(t0, ta0);
                t1 = std::min(t1, ta1);
            }
            if (t0 > t1) continue;
            float least = reach, where = -1.0f;
            for (float t = t0 + 1e-4f; t < t1;) {
                float d = 0.0f;
                if (!a->map.sample(p0 + dir * t, d)) d = cell;
                if (d < least) { least = d; where = t; }
                t += std::max(d - reach, 0.5f * cell) / length;
            }
            if (where < 0.0f || where * length < cell || (1.0f - where) * length < cell) continue; // nothing, or at a corner
            const glm::vec3 q = p0 + dir * where, w = ta.point(q);
            const glm::vec3 out = ta.dir(a->map.wayOut(q));
            f.push_back({w - out * least, w, out, -least});
        }
    }
    emit(f, a->rules, collector, s1, s2, &motion);
}

// A map body against a ball: the ball's middle in the map, less its radius.
void collideMapSphere(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg, JPH::Vec3Arg scale2, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                      const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                      JPH::CollideShapeCollector& collector, const JPH::ShapeFilter&) {
    JPH_PROFILE("kontact map vs sphere"); // G361: Kontact's own contact generation, a zone with KHY_JOLT_PROFILE
    const MapShape* a = static_cast<const MapShape*>(shape1);
    const float radius = static_cast<const JPH::SphereShape*>(shape2)->GetRadius() * std::fabs(scale2.GetX());
    const Place ta(com1);
    const glm::vec3 centre = toG(com2.GetTranslation()), q = ta.invPoint(centre);
    float reach = reachOf(a->rules, settings);
    const PairMotion motion = takeMotion(shape1, shape2, a->rules.gapRule, ta.t, centre, a->radius, radius, reach);
    const float most = a->radius + radius + reach;
    if (glm::dot(q, q) > most * most) return;
    // One reading of the map at the ball's middle settles most pairs: farther from the faces than the ball reaches.
    // (Where the map is off, in the middle of a hole, it reads too near, which only means looking closer.)
    float atMiddle = 0.0f;
    const bool inMap = a->map.sample(q, atMiddle);
    if (inMap && atMiddle > radius + reach + 0.25f * a->map.cellSize()) return;
    thread_local std::vector<Touch> f;
    f.clear();
    // The body's points against the ball: exact for a ball, and several touches at once (a ball on a ring's rim
    // rests on the rim all round; one touch at the nearest spot let it sink 37 mm to one side).
    const float within = radius + reach;
    a->pointsNear([&](const glm::vec3& middle, float groupRadius) { const glm::vec3 v = q - middle; return glm::dot(v, v) > (within + groupRadius) * (within + groupRadius); },
                  [&](const glm::vec3& p) {
                      const glm::vec3 v = q - p;
                      const float d2 = glm::dot(v, v);
                      if (d2 > within * within || d2 < 1e-12f) return;
                      const float far = std::sqrt(d2);
                      const glm::vec3 n = ta.dir(v / far);
                      f.push_back({ta.point(p), centre - n * radius, n, radius - far});
                  });
    // And the ball's middle in the map, for a ball small enough to press on a face between the body's points. Only
    // close to the surface: farther in or out the map is too coarse (down a pipe or through a ring's hole the
    // distance has a ridge the cells round off by up to a centimetre, and the way out points nowhere useful).
    const float d = atMiddle;
    if (inMap && std::fabs(d) <= a->map.cellSize() * 2.0f && d - radius <= reach) {
        const glm::vec3 out = ta.dir(a->map.wayOut(q));
        f.push_back({centre - out * d, centre - out * radius, out, radius - d});
    }
    emit(f, a->rules, collector, s1, s2, &motion);
}


// A map body against any other shape: as its hull.
void collideMapAsHull(const JPH::Shape* shape1, const JPH::Shape* shape2, JPH::Vec3Arg scale1, JPH::Vec3Arg scale2, JPH::Mat44Arg com1, JPH::Mat44Arg com2,
                      const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, const JPH::CollideShapeSettings& settings,
                      JPH::CollideShapeCollector& collector, const JPH::ShapeFilter& filter) {
    JPH_PROFILE("kontact map as hull"); // G361: Kontact's own contact generation, a zone with KHY_JOLT_PROFILE
    JPH::CollisionDispatch::sCollideShapeVsShape(static_cast<const MapShape*>(shape1)->hull, shape2, scale1, scale2, com1, com2, s1, s2, settings, collector, filter);
}
// A swept map body (the path check of a fast body, a character's sweep) against any other shape: as its hull.
void castMapAsHull(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings& settings, const JPH::Shape* shape, JPH::Vec3Arg scale, const JPH::ShapeFilter& filter,
                   JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const JPH::ShapeCast asHull(static_cast<const MapShape*>(cast.mShape)->hull, cast.mScale, cast.mCenterOfMassStart, cast.mDirection);
    JPH::CollisionDispatch::sCastShapeVsShapeLocalSpace(asHull, settings, shape, scale, filter, com2, s1, s2, collector);
}
// Any other swept shape against a map body: against its hull.
void castOntoMapAsHull(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings& settings, const JPH::Shape* shape, JPH::Vec3Arg scale,
                       const JPH::ShapeFilter& filter, JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2,
                       JPH::CastShapeCollector& collector) {
    JPH::CollisionDispatch::sCastShapeVsShapeLocalSpace(cast, settings, static_cast<const MapShape*>(shape)->hull, scale, filter, com2, s1, s2, collector);
}
// "Look at the next frame" (Kees, 2026-11-30): the path check of two map bodies. Every point of the moving body walks
// this step's path through the other body's map, in jumps of the distance it reads there (sphere tracing), and the
// first moment one would touch is reported; Jolt then lets the body go only that far. The other body's points walk
// the opposite way through the moving body's map. Points that start touching or inside are left to the contacts.
// Only the straight path is checked, not the turning.
bool walkPoint(const DistanceMap& map, const glm::vec3& from, const glm::vec3& path, float length, float before, float& when, float radius = 0.0f) {
    float t = 0.0f, distance = 0.0f;
    const auto read = [&](const glm::vec3& p) {
        if (!map.sample(p, distance)) return false;
        distance -= radius; // a ball: its middle walks, its skin touches
        return true;
    };
    if (!read(from)) { // starts outside the map's box: in by a cell at a time
        const float cell = map.cellSize() / length;
        for (int cells = 1;; ++cells) {
            t = cell * float(cells);
            if (!(t < before)) return false; // also when a broken path makes t not a number: this loop must end
            if (read(from + path * t)) break;
        }
    } else if (distance <= kTouch) {
        return false;
    }
    for (int step = 0; step < 48; ++step) {
        if (distance <= kTouch * 0.5f) {
            when = t;
            return true;
        }
        t += std::max(distance - kTouch * 0.25f, map.cellSize() * 0.02f) / length;
        if (t >= before || !read(from + path * t)) return false;
    }
    return false;
}
// True when nothing within `radius` of `from` can touch the map's body anywhere along `path` (all in the map's space):
// the whole swept ball stays outside the map's box, or the map reads farther at the start than the ball can travel.
bool pathTooFar(const DistanceMap& map, const glm::vec3& from, const glm::vec3& path, float length, float radius) {
    const glm::vec3 lo = map.boxMin() - glm::vec3(radius), hi = map.boxMax() + glm::vec3(radius), to = from + path;
    const glm::vec3 least = glm::min(from, to), most = glm::max(from, to);
    if (least.x > hi.x || least.y > hi.y || least.z > hi.z || most.x < lo.x || most.y < lo.y || most.z < lo.z) return true;
    float d = 0.0f;
    return map.sample(from, d) && d > radius + length + map.cellSize();
}
void castMapOntoMap(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings&, const JPH::Shape* shape, JPH::Vec3Arg, const JPH::ShapeFilter&, JPH::Mat44Arg com2,
                    const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const MapShape* a = static_cast<const MapShape*>(cast.mShape);
    const MapShape* b = static_cast<const MapShape*>(shape);
    const Place ta(cast.mCenterOfMassStart); // a in b's space
    const glm::vec3 path = toG(cast.mDirection);
    const float length = glm::length(path);
    if (length < 1e-6f) return;
    {   // the whole path against b's ball
        const float nearest = std::clamp(glm::dot(-ta.t, path) / (length * length), 0.0f, 1.0f);
        const glm::vec3 c = ta.t + path * nearest;
        const float r = a->radius + b->radius + 0.02f;
        if (glm::dot(c, c) > r * r) return;
    }
    float first = std::min(1.0f, collector.GetEarlyOutFraction());
    bool any = false;
    glm::vec3 at(0.0f), towards2(0.0f);
    a->pointsNear([&](const glm::vec3& middle, float radius) { return pathTooFar(b->map, ta.point(middle), path, length, radius); },
                  [&](const glm::vec3& p) {
                      const glm::vec3 from = ta.point(p);
                      float when = 0.0f;
                      if (!walkPoint(b->map, from, path, length, first, when)) return;
                      first = when;
                      any = true;
                      at = from + path * when;
                      towards2 = -b->map.wayOut(at);
                  });
    const glm::vec3 pathInA = -glm::vec3(glm::dot(ta.c0, path), glm::dot(ta.c1, path), glm::dot(ta.c2, path)); // in a's space b moves the other way
    b->pointsNear([&](const glm::vec3& middle, float radius) { return pathTooFar(a->map, ta.invPoint(middle), pathInA, length, radius); },
                  [&](const glm::vec3& p) {
                      const glm::vec3 from = ta.invPoint(p);
                      float when = 0.0f;
                      if (!walkPoint(a->map, from, pathInA, length, first, when)) return;
                      first = when;
                      any = true;
                      at = p;
                      towards2 = ta.dir(a->map.wayOut(from + pathInA * when));
                  });
    if (!any) return;
    const JPH::Vec3 world = com2 * toJ(at);
    collector.AddHit(JPH::ShapeCastResult(first, world, world, com2.Multiply3x3(toJ(towards2)), false, s1.GetID(), s2.GetID(),
                                          JPH::TransformedShape::sGetBodyID(collector.GetContext())));
}
// The path check of a map body and a convex hull, whichever of the two moves: the map body's points along the path
// against the hull's sides, and the hull's corners along the path through the map. `mapMoves`: the map body is the
// one being swept; all of it in the standing shape's space, `mapPlace` the map body there.
void castMapAndHull(const MapShape* map, const JPH::ConvexHullShape* hull, const Place& placeInOther, const glm::vec3& path, bool mapMoves, JPH::Mat44Arg com2,
                    const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const float length = glm::length(path);
    if (length < 1e-6f) return;
    float first = std::min(1.0f, collector.GetEarlyOutFraction());
    bool any = false;
    glm::vec3 at(0.0f), towards2(0.0f); // in the standing shape's space
    // In the hull's space the map body's points move along `hullPath`; in the map's space the hull's corners along `mapPath`.
    // mapMoves: the standing shape is the hull, placeInOther = the map in the hull's space, path is in the hull's space.
    // else: the standing shape is the map, placeInOther = the hull in the map's space, path is in the map's space.
    const glm::vec3 pathInMoving = -glm::vec3(glm::dot(placeInOther.c0, path), glm::dot(placeInOther.c1, path), glm::dot(placeInOther.c2, path));
    const glm::vec3 hullPath = mapMoves ? path : pathInMoving;
    const glm::vec3 mapPath = mapMoves ? pathInMoving : path;
    for (const glm::vec3& p : map->points) { // a point's straight path against the hull's sides
        const glm::vec3 q = mapMoves ? placeInOther.point(p) : placeInOther.invPoint(p);
        float t0 = 0.0f, t1 = first;
        glm::vec3 side(0.0f);
        bool startsOutside = false;
        for (const JPH::Plane& plane : hull->GetPlanes()) {
            const glm::vec3 n = toG(plane.GetNormal());
            const float d = plane.SignedDistance(toJ(q)), along = glm::dot(n, hullPath);
            if (d > kTouch) startsOutside = true;
            if (std::fabs(along) < 1e-9f) {
                if (d > 0.0f) t0 = 2.0f;
                continue;
            }
            const float t = -d / along;
            if (along < 0.0f) {
                if (t > t0) {
                    t0 = t;
                    side = n;
                }
            } else {
                t1 = std::min(t1, t);
            }
            if (t0 > t1) break;
        }
        if (!startsOutside || t0 > t1 || t0 >= first || t0 <= 0.0f) continue;
        first = t0;
        any = true;
        // side: out of the hull, in the hull's space
        if (mapMoves) {
            at = q + hullPath * t0;
            towards2 = -side; // body 2 is the hull: towards it is into the hull
        } else {
            at = p; // the map stands: the touch is at this point of the map
            towards2 = placeInOther.dir(side); // body 2 is the map body: out of the hull
        }
    }
    const JPH::uint corners = hull->GetNumPoints();
    for (JPH::uint i = 0; i < corners; ++i) { // a hull corner's path through the map
        const glm::vec3 c = toG(hull->GetPoint(i));
        const glm::vec3 from = mapMoves ? placeInOther.invPoint(c) : placeInOther.point(c);
        float when = 0.0f;
        if (!walkPoint(map->map, from, mapPath, length, first, when)) continue;
        first = when;
        any = true;
        const glm::vec3 out = map->map.wayOut(from + mapPath * when); // out of the map body, in the map's space
        if (mapMoves) {
            at = c;
            towards2 = placeInOther.dir(out); // body 2 is the hull: away from the map body
        } else {
            at = from + mapPath * when;
            towards2 = -out; // body 2 is the map body
        }
    }
    if (!any) return;
    const JPH::Vec3 world = com2 * toJ(at);
    collector.AddHit(JPH::ShapeCastResult(first, world, world, com2.Multiply3x3(toJ(towards2)), false, s1.GetID(), s2.GetID(),
                                          JPH::TransformedShape::sGetBodyID(collector.GetContext())));
}
void castMapOntoHull(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings& settings, const JPH::Shape* shape, JPH::Vec3Arg scale, const JPH::ShapeFilter& filter,
                     JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    if (!scale.IsClose(JPH::Vec3::sReplicate(1.0f))) {
        castMapAsHull(cast, settings, shape, scale, filter, com2, s1, s2, collector);
        return;
    }
    castMapAndHull(static_cast<const MapShape*>(cast.mShape), static_cast<const JPH::ConvexHullShape*>(shape), Place(cast.mCenterOfMassStart),
                   toG(cast.mDirection), true, com2, s1, s2, collector);
}
void castHullOntoMap(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings& settings, const JPH::Shape* shape, JPH::Vec3Arg scale, const JPH::ShapeFilter& filter,
                     JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    if (!cast.mScale.IsClose(JPH::Vec3::sReplicate(1.0f))) {
        castOntoMapAsHull(cast, settings, shape, scale, filter, com2, s1, s2, collector);
        return;
    }
    castMapAndHull(static_cast<const MapShape*>(shape), static_cast<const JPH::ConvexHullShape*>(cast.mShape), Place(cast.mCenterOfMassStart),
                   toG(cast.mDirection), false, com2, s1, s2, collector);
}

// The path check of a map body and a ball, whichever moves: the ball's middle walks through the map.
void castMapAndSphere(const MapShape* map, const glm::vec3& centreInMap, const glm::vec3& pathInMap, float radius, bool mapMoves, const Place& mapInWorld2,
                      JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const float length = glm::length(pathInMap);
    if (length < 1e-6f) return;
    float when = 0.0f;
    if (!walkPoint(map->map, centreInMap, pathInMap, length, std::min(1.0f, collector.GetEarlyOutFraction()), when, radius)) return;
    const glm::vec3 hit = centreInMap + pathInMap * when;   // the ball's middle at the touch, in the map's space
    const glm::vec3 out = map->map.wayOut(hit);              // out of the map body
    const glm::vec3 onMap = hit - out * radius;
    // To the standing shape's space (shape 2's), where the result is given.
    // mapMoves: shape 2 is the ball, standing at its space's origin; the touch is on its skin, towards the map body.
    const glm::vec3 at = mapMoves ? -mapInWorld2.dir(out) * radius : onMap;
    const glm::vec3 towards2 = mapMoves ? mapInWorld2.dir(out) : -out;
    const JPH::Vec3 world = com2 * toJ(at);
    collector.AddHit(JPH::ShapeCastResult(when, world, world, com2.Multiply3x3(toJ(towards2)), false, s1.GetID(), s2.GetID(),
                                          JPH::TransformedShape::sGetBodyID(collector.GetContext())));
}
void castSphereOntoMap(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings&, const JPH::Shape* shape, JPH::Vec3Arg, const JPH::ShapeFilter&,
                       JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const float radius = static_cast<const JPH::SphereShape*>(cast.mShape)->GetRadius() * std::fabs(cast.mScale.GetX());
    const Place same(JPH::Mat44::sIdentity());
    castMapAndSphere(static_cast<const MapShape*>(shape), toG(cast.mCenterOfMassStart.GetTranslation()), toG(cast.mDirection), radius, false, same, com2, s1, s2,
                     collector);
}
void castMapOntoSphere(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings&, const JPH::Shape* shape, JPH::Vec3Arg scale, const JPH::ShapeFilter&,
                       JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const float radius = static_cast<const JPH::SphereShape*>(shape)->GetRadius() * std::fabs(scale.GetX());
    const Place mapInBall(cast.mCenterOfMassStart); // the map body in the ball's space; the ball's middle is that space's origin
    const glm::vec3 path = toG(cast.mDirection);
    const glm::vec3 pathInMap = -glm::vec3(glm::dot(mapInBall.c0, path), glm::dot(mapInBall.c1, path), glm::dot(mapInBall.c2, path));
    castMapAndSphere(static_cast<const MapShape*>(cast.mShape), mapInBall.invPoint(glm::vec3(0.0f)), pathInMap, radius, true, mapInBall, com2, s1, s2, collector);
}

// The path check of a map body against a box: each point's straight path against the box's sides.
void castMapOntoBox(const JPH::ShapeCast& cast, const JPH::ShapeCastSettings&, const JPH::Shape* shape, JPH::Vec3Arg scale, const JPH::ShapeFilter&,
                    JPH::Mat44Arg com2, const JPH::SubShapeIDCreator& s1, const JPH::SubShapeIDCreator& s2, JPH::CastShapeCollector& collector) {
    const MapShape* a = static_cast<const MapShape*>(cast.mShape);
    const glm::vec3 h = toG(static_cast<const JPH::BoxShape*>(shape)->GetHalfExtent() * scale.Abs());
    const Place ta(cast.mCenterOfMassStart);
    const glm::vec3 path = toG(cast.mDirection);
    float first = std::min(1.0f, collector.GetEarlyOutFraction());
    bool any = false;
    glm::vec3 at(0.0f), towards2(0.0f);
    for (const glm::vec3& p : a->points) {
        const glm::vec3 q = ta.point(p);
        if (std::fabs(q.x) <= h.x + kTouch && std::fabs(q.y) <= h.y + kTouch && std::fabs(q.z) <= h.z + kTouch) continue; // touching or inside already
        float t0 = 0.0f, t1 = first;
        int side = -1;
        for (int k = 0; k < 3 && t0 <= t1; ++k) {
            if (std::fabs(path[k]) < 1e-9f) {
                if (std::fabs(q[k]) > h[k]) t0 = 2.0f;
                continue;
            }
            float x0 = (-h[k] - q[k]) / path[k], x1 = (h[k] - q[k]) / path[k];
            if (x0 > x1) std::swap(x0, x1);
            if (x0 > t0) {
                t0 = x0;
                side = k;
            }
            t1 = std::min(t1, x1);
        }
        if (side < 0 || t0 > t1 || t0 >= first) continue;
        first = t0;
        any = true;
        at = q + path * t0;
        towards2 = glm::vec3(0.0f);
        towards2[side] = path[side] > 0.0f ? 1.0f : -1.0f;
    }
    if (!any) return;
    const JPH::Vec3 world = com2 * toJ(at);
    collector.AddHit(JPH::ShapeCastResult(first, world, world, com2.Multiply3x3(toJ(towards2)), false, s1.GetID(), s2.GetID(),
                                          JPH::TransformedShape::sGetBodyID(collector.GetContext())));
}

} // namespace

void joltMapTouchView(const JPH::Shape* shapeA, JPH::Mat44Arg comA, const glm::vec3& vA, const glm::vec3& wA, const JPH::Shape* shapeB, JPH::Mat44Arg comB,
                      const glm::vec3& vB, const glm::vec3& wB, float seconds, float reach, std::vector<JoltTouchViewPoint>& io) {
    if (!isJoltDistanceMap(shapeA) || !isJoltDistanceMap(shapeB)) return;
    const MapShape* a = static_cast<const MapShape*>(shapeA);
    const MapShape* b = static_cast<const MapShape*>(shapeB);
    const Place ta(comA), tb(comB);
    if (io.size() != a->points.size()) {
        io.assign(a->points.size(), {});
        for (size_t i = 0; i < io.size(); ++i) io[i].at = ta.point(a->points[i]);
    }
    // As collideMapMap: the reach, widened to as far as anything on the pair can close in; the hit; how far to look at
    // one spot; which points count.
    const bool ahead = a->rules.gapRule;
    if (!a->rules.gapRule) reach = std::min(reach, kTouch);
    bool hit = false;
    if (ahead) {
        const float fastest = glm::length(vA - vB) + glm::length(wA) * a->radius + glm::length(wB) * b->radius;
        reach = std::max(reach, std::min(kTouch + kAhead * fastest * seconds, a->radius + b->radius));
        hit = reach > kHitTravel;
    }
    const glm::vec3 apart = tb.t - ta.t;
    const float most = a->radius + b->radius + reach;
    if (glm::dot(apart, apart) > most * most) return;
    const float spin = glm::length(wA) + glm::length(wB), step = kAhead * seconds;
    const auto passingAt = [&](const glm::vec3& w) { return vA + glm::cross(wA, w - ta.t) - vB - glm::cross(wB, w - tb.t); };
    const auto within = [&](const glm::vec3& w, float radius) {
        if (!ahead) return reach;
        const float counts = kTouch + (glm::length(passingAt(w)) + spin * radius) * step;
        return std::min(reach, hit ? std::max(counts, kHitNear) : counts);
    };
    bool counted = false;
    size_t nearest = io.size();
    float least = 1e30f;
    a->pointsNear(
        [&](const glm::vec3& middle, float radius) {
            const glm::vec3 w = ta.point(middle);
            return tooFar(b->map, tb.invPoint(w), radius, within(w, radius));
        },
        [&](const glm::vec3& p) {
            JoltTouchViewPoint& o = io[size_t(&p - a->points.data())];
            const glm::vec3 w = ta.point(p), q = tb.invPoint(w);
            float d = 0.0f;
            const bool inside = b->map.sample(q, d);
            if (o.state < 1) {
                o.state = 1;
                o.gap = inside ? d : reach;
            }
            if (!inside || d > within(w, 0.0f)) return;
            const glm::vec3 out = tb.dir(b->map.wayOut(q));
            bool counts = !ahead || d <= kTouch || (hit && d <= kHitNear);
            if (!counts) {
                const glm::vec3 passing = passingAt(w);
                counts = d <= kTouch + glm::length(passing) * step && d <= kTouch - glm::dot(passing, out) * step;
            }
            const uint8_t state = counts ? 3 : 2;
            if (state > o.state || (state == o.state && d < o.gap)) {
                o.state = state;
                o.gap = d;
                o.out = out;
            }
            counted = counted || counts;
            if (d < least) {
                least = d;
                nearest = size_t(&p - a->points.data());
            }
        });
    // Nothing counts: the nearest point alone does. The test takes the nearest of both bodies' points; here the nearest
    // of a's is shown when none of b's is nearer.
    if (!counted && nearest < io.size()) {
        bool other = false;
        b->pointsNear([&](const glm::vec3& middle, float radius) { return tooFar(a->map, ta.invPoint(tb.point(middle)), radius, reach); },
                      [&](const glm::vec3& p) {
                          float d = 0.0f;
                          other = other || (a->map.sample(ta.invPoint(tb.point(p)), d) && d < least);
                      });
        if (!other) io[nearest].state = 3;
    }
}

bool JoltMapLookAhead::ShouldCollide(const JPH::Body& body1, const JPH::Shape* shape1, const JPH::SubShapeID&, const JPH::Body& body2,
                                     const JPH::Shape* shape2, const JPH::SubShapeID&) const {
    // Two map bodies, and a map body with a wrap (a crate). A crate's edge landing across a cup's rim at 4 m/s went
    // 20 mm into the 30 mm wall before anything counted it, and past half the wall it stays wedged (3 mm with the
    // look-ahead; thirty drops of a pile of 300 then end no deeper than 9.5 mm, 11.6 without; report section 28).
    // Not against boxes and balls: nothing gained there.
    const bool map1 = shape1->GetSubType() == kMapType, map2 = shape2->GetSubType() == kMapType;
    const bool wrap1 = shape1->GetSubType() == JPH::EShapeSubType::ConvexHull, wrap2 = shape2->GetSubType() == JPH::EShapeSubType::ConvexHull;
    if ((map1 && (map2 || wrap2)) || (map2 && wrap1)) {
        t_motion.known = true;
        t_motion.first = shape1;
        t_motion.second = shape2;
        t_motion.v1 = toG(body1.GetLinearVelocity());
        t_motion.w1 = toG(body1.GetAngularVelocity());
        t_motion.v2 = toG(body2.GetLinearVelocity());
        t_motion.w2 = toG(body2.GetAngularVelocity());
        t_motion.seconds = stepSeconds;
    }
    return true;
}

void JoltMapLookAhead::beginStep(float seconds) {
    stepSeconds = seconds;
    g_stepping.fetch_add(1, std::memory_order_relaxed);
}
void JoltMapLookAhead::endStep() { g_stepping.fetch_sub(1, std::memory_order_relaxed); }

void registerJoltDistanceMap() {
    using JPH::CollisionDispatch;
    using JPH::EShapeSubType;
    // The simple shapes; compound, scaled and moved shapes hand their parts on to these by themselves.
    auto withOther = [](EShapeSubType other) {
        CollisionDispatch::sRegisterCollideShape(kMapType, other, collideMapAsHull);
        CollisionDispatch::sRegisterCollideShape(other, kMapType, CollisionDispatch::sReversedCollideShape);
        CollisionDispatch::sRegisterCastShape(kMapType, other, castMapAsHull);
        CollisionDispatch::sRegisterCastShape(other, kMapType, castOntoMapAsHull);
    };
    for (EShapeSubType other : JPH::sConvexSubShapeTypes) withOther(other);
    for (EShapeSubType other : {EShapeSubType::Mesh, EShapeSubType::HeightField, EShapeSubType::Plane}) {
        CollisionDispatch::sRegisterCollideShape(kMapType, other, collideMapAsHull);
        CollisionDispatch::sRegisterCollideShape(other, kMapType, CollisionDispatch::sReversedCollideShape);
        CollisionDispatch::sRegisterCastShape(kMapType, other, castMapAsHull); // nothing is ever swept the other way: these never move
    }
    CollisionDispatch::sRegisterCollideShape(kMapType, EShapeSubType::Box, collideMapBox);
    CollisionDispatch::sRegisterCollideShape(kMapType, EShapeSubType::ConvexHull, collideMapHull);
    CollisionDispatch::sRegisterCollideShape(kMapType, EShapeSubType::Sphere, collideMapSphere);
    CollisionDispatch::sRegisterCastShape(kMapType, EShapeSubType::Sphere, castMapOntoSphere);
    CollisionDispatch::sRegisterCastShape(EShapeSubType::Sphere, kMapType, castSphereOntoMap);
    CollisionDispatch::sRegisterCastShape(kMapType, EShapeSubType::ConvexHull, castMapOntoHull);
    CollisionDispatch::sRegisterCastShape(EShapeSubType::ConvexHull, kMapType, castHullOntoMap);
    CollisionDispatch::sRegisterCollideShape(kMapType, kMapType, collideMapMap);
    CollisionDispatch::sRegisterCastShape(kMapType, EShapeSubType::Box, castMapOntoBox);
    CollisionDispatch::sRegisterCastShape(kMapType, kMapType, castMapOntoMap);
}

JPH::ShapeRefC makeJoltDistanceMap(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const JPH::ShapeRefC& hull, int cells,
                                   float pointSpacing, float density, const JoltMapRules& rules) {
    if (!hull || points.empty() || indices.size() < 3) return nullptr;
    const glm::vec3 centre = toG(hull->GetCenterOfMass());
    std::vector<glm::vec3> local = points;
    for (glm::vec3& p : local) p -= centre;
    JPH::Ref<MapShape> shape = new MapShape();
    // The map answers 3 cm past the body: Jolt looks 2 cm ahead for contacts, and the way out is read half a cell to each side.
    shape->map = DistanceMap::bake(local, indices, cells, 0.03f);
    if (shape->map.empty()) return nullptr;
    shape->points = DistanceMap::shellPoints(local, indices, pointSpacing);
    shape->makeGroups();
    shape->hull = hull;
    shape->inner = std::min(hull->GetInnerRadius(), std::max(shape->map.deepest(), shape->map.cellSize()));
    shape->rules = rules;
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : local) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
        shape->radius = std::max(shape->radius, glm::length(p));
    }
    shape->bounds = JPH::AABox(toJ(lo), toJ(hi));
    // Mass from what the faces enclose (a ring weighs less than the disc its hull is); how that mass is spread is the hull's.
    const float hullVolume = hull->GetVolume();
    const float enclosed = std::fabs(DistanceMap::volume(local, indices));
    shape->volume = enclosed > 1e-9f && enclosed <= hullVolume ? enclosed : hullVolume;
    shape->mass = hull->GetMassProperties();
    shape->mass.ScaleToMass(std::max(1e-6f, density * shape->volume));
    return JPH::ShapeRefC(shape.GetPtr());
}

bool isJoltDistanceMap(const JPH::Shape* shape) { return shape && shape->GetSubType() == kMapType; }

bool joltMapDent(const JPH::Shape* shape, const glm::vec3& centre, float radius) {
    if (!isJoltDistanceMap(shape) || radius <= 0.0f) return false;
    MapShape& s = *const_cast<MapShape*>(static_cast<const MapShape*>(shape));
    // The surface points inside the ball go to the ball's far side, along the way into the body where they were
    // (read before the map changes): they are the dent's floor afterwards.
    std::vector<std::pair<size_t, glm::vec3>> moved;
    for (size_t i = 0; i < s.points.size(); ++i) {
        const glm::vec3 q = s.points[i] - centre;
        if (glm::dot(q, q) >= radius * radius) continue;
        const glm::vec3 out = s.map.wayOut(s.points[i]);
        const float along = glm::dot(q, out);
        moved.push_back({i, s.points[i] - out * (along + std::sqrt(std::max(0.0f, along * along - glm::dot(q, q) + radius * radius)))});
    }
    if (s.map.dent(centre, radius) == 0) return false;
    for (const auto& [i, to] : moved) s.points[i] = to;
    if (!moved.empty()) {
        std::vector<uint32_t> which;
        which.reserve(moved.size());
        for (const auto& entry : moved) which.push_back(uint32_t(entry.first)); // in rising order: the loop above walked the points in order
        s.refitGroups(which);
    }
    s.inner = std::min(s.inner, std::max(s.map.deepest(), s.map.cellSize()));
    return true;
}

} // namespace khy
