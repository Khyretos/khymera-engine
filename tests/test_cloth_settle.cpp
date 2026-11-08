// Cloth comes to rest: draped, it settles under its own weight instead of
// the clipping protection and the solver fighting every step (Kees's look
// check 2026-11-07: tablecloth corners spiking up with holes, a bed's
// layers at the start, a shirt's armpits that never settle).
#include "kke/Cloth.h"
#include "kke/Garment.h"
#include "kke/RigidWorld.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace {

bool segTri(const glm::vec3& p, const glm::vec3& q, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 d = q - p, e1 = b - a, e2 = c - a, h = glm::cross(d, e2);
    const float det = glm::dot(e1, h);
    if (std::fabs(det) < 1e-12f) return false;
    const glm::vec3 sa = p - a;
    const float u = glm::dot(sa, h) / det;
    if (u < 0.0f || u > 1.0f) return false;
    const glm::vec3 qv = glm::cross(sa, e1);
    const float v = glm::dot(d, qv) / det;
    if (v < 0.0f || u + v > 1.0f) return false;
    const float t = glm::dot(e2, qv) / det;
    return t > 0.0f && t < 1.0f;
}

// Edges of the mesh through its own triangles (not sharing a vertex).
// `creases`, if given, counts those of them through a triangle right next
// to the edge (a corner joined to it): a sharp fold at the mesh's
// resolution, which untangle() leaves alone, not a tangle.
int selfCrossings(const kke::ClothMesh& m, const std::vector<glm::vec3>& p, int* creases = nullptr) {
    std::set<std::pair<uint32_t, uint32_t>> edges;
    const auto& ix = m.indices;
    for (size_t t = 0; t + 2 < ix.size(); t += 3)
        for (int k = 0; k < 3; ++k) {
            const uint32_t a = ix[t + size_t(k)], b = ix[t + size_t((k + 1) % 3)];
            edges.insert({ std::min(a, b), std::max(a, b) });
        }
    int n = 0;
    for (const auto& [a, b] : edges) {
        const glm::vec3 lo = glm::min(p[a], p[b]), hi = glm::max(p[a], p[b]);
        for (size_t t = 0; t + 2 < ix.size(); t += 3) {
            const uint32_t i = ix[t], j = ix[t + 1], k = ix[t + 2];
            if (i == a || i == b || j == a || j == b || k == a || k == b) continue;
            const glm::vec3 tlo = glm::min(p[i], glm::min(p[j], p[k])), thi = glm::max(p[i], glm::max(p[j], p[k]));
            if (glm::any(glm::lessThan(hi, tlo)) || glm::any(glm::lessThan(thi, lo))) continue;
            if (segTri(p[a], p[b], p[i], p[j], p[k])) {
                ++n;
                // Near in the mesh: a triangle corner joined by an edge to a or b.
                bool near = false;
                for (uint32_t x : { i, j, k })
                    for (uint32_t y : { a, b }) near = near || edges.count({ std::min(x, y), std::max(x, y) });
                if (creases && near) ++*creases;
                if (std::getenv("KKE_SETTLE_WHERE")) {
                    std::printf("    through at %.2f %.2f %.2f %s\n", double(p[a].x), double(p[a].y), double(p[a].z), near ? "near" : "far");
                }
            }
        }
    }
    return n;
}

struct Settle {
    double contacts = 0, undone = 0, speed = 0, untangled = 0; // per step, over the last seconds
    float fastest = 0.0f;
    glm::vec3 where{ 0.0f };
    int crossed = 0;
};

Settle measure(kke::RigidWorld& w, kke::RigidWorld::ClothId id, const kke::ClothMesh& mesh, float seconds, float last) {
    Settle s;
    std::vector<glm::vec3> p, q;
    const int steps = int(seconds * 60.0f), from = int((seconds - last) * 60.0f);
    int n = 0;
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        if (std::getenv("KKE_SETTLE_CURVE") && i < from && i % 30 == 0) { w.clothPositions(id, p); if (!q.empty()) { double sum = 0; for (size_t k = 0; k < p.size(); ++k) sum += glm::length(p[k] - q[k]) * 60.0; std::printf("    t %.1f mean %.1f mm/s\n", double(i) / 60.0, 1000.0 * sum / double(p.size())); } }
        if (std::getenv("KKE_SETTLE_CURVE") && i < from && i % 30 == 29) { w.clothPositions(id, q); }
        if (std::getenv("KKE_SETTLE_TRACE") && i % 6 == 0) {
            w.clothPositions(id, p);
            const kke::ClothStats st = w.clothStats(id);
            std::printf("  t %.1f contacts %u undone %u through %d\n", double(i) / 60.0, st.selfContacts, st.crossingsUndone, selfCrossings(mesh, p));
        }
        if (i < from) continue;
        const kke::ClothStats st = w.clothStats(id);
        s.contacts += st.selfContacts;
        s.undone += st.crossingsUndone;
        s.untangled += st.untangled;
        w.clothPositions(id, p);
        if (!q.empty()) {
            double sum = 0;
            for (size_t k = 0; k < p.size(); ++k) {
                const float v = glm::length(p[k] - q[k]) * 60.0f;
                sum += v;
                if (v > s.fastest) s.where = p[k];
                s.fastest = std::max(s.fastest, v);
            }
            s.speed += sum / double(p.size());
            if (std::getenv("KKE_SETTLE_CURVE") && i % 30 == 0) std::printf("    t %.1f mean %.1f mm/s\n", double(i) / 60.0, 1000.0 * sum / double(p.size()));
            if (std::getenv("KKE_SETTLE_JUMP")) {
                size_t best = 0;
                float bv = 0.0f;
                for (size_t k = 0; k < p.size(); ++k)
                    if (glm::length(p[k] - q[k]) > bv) { bv = glm::length(p[k] - q[k]); best = k; }
                const glm::vec3 dd = p[best] - q[best];
                if (bv > 0.005f) std::printf("    step %d v%zu at %.3f %.3f %.3f moved %.1f %.1f %.1f mm\n", i, best, double(p[best].x), double(p[best].y), double(p[best].z), 1000.0 * double(dd.x), 1000.0 * double(dd.y), 1000.0 * double(dd.z));
            }
        }
        q = p;
        ++n;
    }
    s.contacts /= n;
    s.undone /= n;
    s.untangled /= n;
    s.speed /= std::max(1, n - 1);
    s.crossed = selfCrossings(mesh, p);
    if (std::getenv("KKE_SETTLE_DRIFT")) {
        glm::vec3 c(0.0f), lo(1e9f);
        for (const glm::vec3& v : p) { c += v; lo = glm::min(lo, v); }
        std::printf("  centre %.4f %.4f %.4f lowest %.3f\n", double(c.x / float(p.size())), double(c.y / float(p.size())), double(c.z / float(p.size())), double(lo.y));
    }
    return s;
}

} // namespace

TEST(ClothSettle, ATableclothComesToRest) {
    for (const char* fabric : { "cotton", "denim", "silk", "satin" }) {
        kke::RigidWorld::Settings st;
        st.threads = 0;
        kke::RigidWorld w(st);
        kke::RigidWorld::BodyDesc g;
        g.motion = kke::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        kke::RigidWorld::BodyDesc table;
        table.motion = kke::RigidWorld::Motion::Static;
        table.halfExtents = glm::vec3(0.3f, 0.025f, 0.3f);
        table.position = glm::vec3(0.0f, 1.0f, 0.0f);
        w.add(table);
        kke::ClothDesc d;
        d.mesh = kke::clothGrid(glm::vec3(0.0f, 1.5f, 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = kke::clothFabric(fabric);
        d.wind = 0.1f;
        if (const char* e = std::getenv("KKE_SETTLE_DROP")) d.mesh = kke::clothGrid(glm::vec3(0.0f, float(std::atof(e)), 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        if (const char* e = std::getenv("KKE_SETTLE_SUB")) w.setClothSubsteps(std::atoi(e));
        if (std::getenv("KKE_SETTLE_NOFOCUS")) w.setClothSubstepFocus(false);
        const auto id = w.addCloth(d);
        const bool calm = std::getenv("KKE_SETTLE_CALM") != nullptr;
        if (!calm) w.setWind(glm::vec3(1.4f, 0.0f, 3.8f));
        const float secs = std::getenv("KKE_SETTLE_SECS") ? float(std::atof(std::getenv("KKE_SETTLE_SECS"))) : 6.0f;
        const Settle s = measure(w, id, d.mesh, secs, 2.0f);
        if (calm) std::printf("  asleep at the end: %s\n", w.clothStats(id).sleeping ? "yes" : "no");
        std::printf("%-7s last 2 s: contacts %.0f, crossings undone %.2f a step; mean speed %.1f mm/s, fastest %.0f mm/s (at %.2f %.2f %.2f); %d edges through it at the end\n", fabric,
                    s.contacts, s.undone, 1000.0 * s.speed, 1000.0f * s.fastest, double(s.where.x), double(s.where.y), double(s.where.z), s.crossed);
    }
}

// The cloth demo's tailor: a T-shirt sewn on a mannequin, worn, the arms
// going down. Under the arms the sleeves are pressed to the sides: it must
// come to rest there, not keep fighting.
TEST(ClothSettle, AShirtComesToRestWithTheArmsDown) {
    kke::RigidWorld::Settings st;
    st.threads = 0;
    kke::RigidWorld w(st);
    if (const char* e = std::getenv("KKE_SHIRT_SUB")) w.setClothSubsteps(std::atoi(e));
    const float shoulderY = 1.40f, pivot = std::getenv("KKE_SHIRT_PIVOT") ? float(std::atof(std::getenv("KKE_SHIRT_PIVOT"))) : 0.17f, armLength = 0.5f;
    auto capsule = [&](float r, float half) {
        kke::RigidWorld::BodyDesc b;
        b.shape = kke::RigidWorld::Shape::Capsule;
        b.motion = kke::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = r;
        b.halfHeight = half;
        return w.add(b);
    };
    // (Down past the hips, as the Tailor scene's dress form: a hem on its rounded end never rests.)
    const auto torso = capsule(0.11f, 0.5f * (1.36f - 0.78f));
    w.setTransform(torso, glm::vec3(0.0f, 0.5f * (1.36f + 0.78f), 0.0f), glm::quat(1, 0, 0, 0));
    const kke::RigidWorld::BodyId arms[2] = { capsule(0.055f, 0.5f * armLength), capsule(0.055f, 0.5f * armLength) };
    auto placeArms = [&](float angle, float dt) {
        for (int k = 0; k < 2; ++k) {
            const float s = k == 0 ? 1.0f : -1.0f;
            const glm::vec3 dir(s * std::cos(angle), -std::sin(angle), 0.0f);
            const glm::vec3 mid = glm::vec3(s * pivot, shoulderY, 0.0f) + dir * (0.5f * armLength);
            const glm::quat q = glm::angleAxis(std::acos(std::clamp(dir.y, -1.0f, 1.0f)), glm::normalize(glm::cross(glm::vec3(0, 1, 0), dir)));
            if (dt > 0.0f) w.moveKinematic(arms[k], mid, q, dt);
            else w.setTransform(arms[k], mid, q);
        }
    };
    placeArms(0.0f, 0.0f);
    const kke::GarmentBuild g = kke::buildGarment(kke::garmentTemplate("tshirt"), 0.025f);
    kke::SewOptions o;
    o.settle = 0.0f;
    const std::vector<glm::vec3> sewn = kke::sewGarment(w, g, o);
    kke::ClothDesc d;
    d.mesh = kke::weldGarment(g, sewn);
    d.fabric = kke::clothFabric("cotton");
    if (std::getenv("KKE_SHIRT_OFF")) d.protection = kke::ClothProtection::Off;
    const auto id = w.addCloth(d);
    float angle = 0.0f;
    const float dt = 1.0f / 60.0f;
    std::vector<glm::vec3> p, q;
    double contacts = 0, undone = 0, speed = 0, untangled = 0;
    int n = 0;
    const int total = std::getenv("KKE_SHIRT_SECS") ? std::atoi(std::getenv("KKE_SHIRT_SECS")) * 60 : 8 * 60;
    for (int i = 0; i < total; ++i) {
        angle = std::min(1.15f, angle + 0.6f * dt);
        placeArms(angle, dt);
        w.step(dt);
        if (std::getenv("KKE_SHIRT_TRACE") && i % 30 == 0) {
            const kke::ClothStats s = w.clothStats(id);
            w.clothPositions(id, p);
            float lo = 9.0f, hi = -9.0f;
            for (const glm::vec3& v : p) { lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
            std::printf("  t %.1f angle %.2f contacts %u undone %u untangled %u y %.2f..%.2f\n", double(i) / 60.0, double(angle), s.selfContacts, s.crossingsUndone, s.untangled, double(lo), double(hi));
        }
        if (const char* e = std::getenv("KKE_SHIRT_VERT"); e && i >= total - 60) {
            w.clothPositions(id, p);
            const glm::vec3 v = p[size_t(std::atoi(e))];
            const kke::ClothStats s = w.clothStats(id);
            std::printf("    v %.4f %.4f %.4f contacts %u undone %u\n", double(v.x), double(v.y), double(v.z), s.selfContacts, s.crossingsUndone);
        }
        if (std::getenv("KKE_SHIRT_STEPS") && i >= total - (std::getenv("KKE_SHIRT_STEPS")[0] == 'L' ? 900 : 90)) {
            static std::vector<glm::vec3> last;
            w.clothPositions(id, p);
            if (last.size() == p.size()) {
                float best = 0.0f;
                size_t at = 0;
                for (size_t k = 0; k < p.size(); ++k)
                    if (glm::length(p[k] - last[k]) > best) { best = glm::length(p[k] - last[k]); at = k; }
                const kke::ClothStats s = w.clothStats(id);
                std::printf("    step %d fastest v%zu %.0f mm/s at %.3f %.3f %.3f contacts %u undone %u asleep %d\n", i, at, double(best * 60000.0f), double(p[at].x), double(p[at].y), double(p[at].z), s.selfContacts, s.crossingsUndone, int(s.sleeping));
            }
            last = p;
        }
        if (i < total - 2 * 60) continue;
        const kke::ClothStats s = w.clothStats(id);
        contacts += s.selfContacts;
        undone += s.crossingsUndone;
        untangled += s.untangled;
        w.clothPositions(id, p);
        if (!q.empty()) {
            double sum = 0;
            for (size_t k = 0; k < p.size(); ++k) sum += glm::length(p[k] - q[k]) * 60.0;
            speed += sum / double(p.size());
        }
        q = p;
        ++n;
    }
    if (std::getenv("KKE_SHIRT_FAST") && p.size() == q.size()) {
        // Where it keeps moving: the fastest vertices over the last step.
        w.step(dt);
        std::vector<glm::vec3> r;
        w.clothPositions(id, r);
        std::vector<std::pair<float, size_t>> f;
        for (size_t k = 0; k < r.size(); ++k) f.push_back({ glm::length(r[k] - p[k]) * 60.0f, k });
        std::sort(f.rbegin(), f.rend());
        for (size_t k = 0; k < 12 && k < f.size(); ++k)
            std::printf("    fast %.0f mm/s at %.3f %.3f %.3f\n", double(1000.0f * f[k].first), double(r[f[k].second].x), double(r[f[k].second].y), double(r[f[k].second].z));
    }
    int creases = 0;
    const int through = selfCrossings(d.mesh, p, &creases);
    // Tangles (not creases) are what shows: none expected.
    EXPECT_LE(through - creases, 2) << "the shirt is tangled";
    // The arms keep being "moved" to where they are every step, as a game
    // does: that must not keep waking it (RigidWorld::moveKinematic).
    EXPECT_TRUE(w.clothStats(id).sleeping) << "the shirt should come to rest";
    std::printf("shirt, arms down, last 2 s: untangled %.2f a step, contacts %.0f, crossings undone %.2f a step, mean speed %.1f mm/s, %d edges through itself (%d of them creases), asleep %s\n", untangled / n, contacts / n,
                undone / n, 1000.0 * speed / (n - 1), through, creases, w.clothStats(id).sleeping ? "yes" : "no");
}

// The bed's pillow: a cotton-filled bag (clothPillow + ClothDesc::fill) on
// a mattress. It keeps its shape, gives a little when a sheet lands on it,
// and comes back.
TEST(ClothSettle, APillowGivesALittleUnderASheet) {
    const float fill = 300.0f;
    kke::RigidWorld::Settings st;
    st.threads = 0;
    kke::RigidWorld w(st);
    kke::RigidWorld::BodyDesc mattress;
    mattress.motion = kke::RigidWorld::Motion::Static;
    mattress.halfExtents = glm::vec3(1.0f, 0.1f, 0.8f);
    mattress.position = glm::vec3(0.0f, 0.46f, 0.0f);
    w.add(mattress);
    kke::ClothDesc pillow;
    pillow.mesh = kke::clothPillow(glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(0.2f, 0.02f, 0.33f), 0.035f);
    pillow.fabric = kke::clothFabric("cotton");
    pillow.fabric.density = 1.6f; // the case and what's in it: a pillow of about a kilogram
    pillow.fill = fill;
    const auto id = w.addCloth(pillow);
    auto height = [&] {
        std::vector<glm::vec3> p;
        w.clothPositions(id, p);
        float lo = 9.0f, hi = -9.0f;
        for (const glm::vec3& v : p) { lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
        return std::make_pair(lo, hi);
    };
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    const auto [lo0, hi0] = height();
    kke::ClothDesc sheet;
    sheet.mesh = kke::clothGrid(glm::vec3(0.0f, 1.1f, 0.0f), 1.2f, 1.2f, 30, 30, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    sheet.fabric = kke::clothFabric("wool");
    const auto sid = w.addCloth(sheet);
    float lowest = hi0;
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        lowest = std::min(lowest, height().second);
    }
    const auto [lo1, hi1] = height();
    std::vector<glm::vec3> ps, pp;
    w.clothPositions(sid, ps);
    w.clothPositions(id, pp);
    std::printf("pillow fill %.0f Pa: alone %.0f mm high; as the sheet lands its top goes down to %.0f mm, then rests at %.0f mm (asleep %s)\n", double(fill),
                1000.0 * double(hi0 - lo0), 1000.0 * double(lowest - lo0), 1000.0 * double(hi1 - lo1),
                w.clothStats(id).sleeping ? "yes" : "no");
    EXPECT_GT(hi0 - lo0, 0.10f) << "filled, not flat";
    EXPECT_LT(lowest, hi0 - 0.003f) << "it gives under the sheet";
    EXPECT_GT(hi1 - lo1, 0.08f) << "and isn't crushed";
}
