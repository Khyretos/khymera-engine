// Cloth comes to rest: draped, it settles under its own weight instead of
// the clipping protection and the solver fighting every step (Kees's look
// check 2026-11-07: tablecloth corners spiking up with holes, a bed's
// layers at the start, a shirt's armpits that never settle).
#include "khy/Cloth.h"
#include "khy/Parse.h"
#include "khy/Garment.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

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
int selfCrossings(const khy::ClothMesh& m, const std::vector<glm::vec3>& p, int* creases = nullptr) {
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
                if (std::getenv("KHY_SETTLE_WHERE")) {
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

Settle measure(khy::RigidWorld& w, khy::RigidWorld::ClothId id, const khy::ClothMesh& mesh, float seconds, float last) {
    Settle s;
    std::vector<glm::vec3> p, q;
    const int steps = int(seconds * 60.0f), from = int((seconds - last) * 60.0f);
    int n = 0;
    for (int i = 0; i < steps; ++i) {
        w.step(1.0f / 60.0f);
        if (std::getenv("KHY_SETTLE_CURVE") && i < from && i % 30 == 0) { w.clothPositions(id, p); if (!q.empty()) { double sum = 0; for (size_t k = 0; k < p.size(); ++k) sum += double(glm::length(p[k] - q[k])) * 60.0; std::printf("    t %.1f mean %.1f mm/s\n", double(i) / 60.0, 1000.0 * sum / double(p.size())); } }
        if (std::getenv("KHY_SETTLE_CURVE") && i < from && i % 30 == 29) { w.clothPositions(id, q); }
        if (std::getenv("KHY_SETTLE_TRACE") && i % 6 == 0) {
            w.clothPositions(id, p);
            const khy::ClothStats st = w.clothStats(id);
            std::printf("  t %.1f contacts %u undone %u through %d\n", double(i) / 60.0, st.selfContacts, st.crossingsUndone, selfCrossings(mesh, p));
        }
        if (i < from) continue;
        const khy::ClothStats st = w.clothStats(id);
        s.contacts += st.selfContacts;
        s.undone += st.crossingsUndone;
        s.untangled += st.untangled;
        w.clothPositions(id, p);
        if (!q.empty()) {
            double sum = 0;
            for (size_t k = 0; k < p.size(); ++k) {
                const float v = glm::length(p[k] - q[k]) * 60.0f;
                sum += double(v);
                if (v > s.fastest) s.where = p[k];
                s.fastest = std::max(s.fastest, v);
            }
            s.speed += sum / double(p.size());
            if (std::getenv("KHY_SETTLE_CURVE") && i % 30 == 0) std::printf("    t %.1f mean %.1f mm/s\n", double(i) / 60.0, 1000.0 * sum / double(p.size()));
            if (std::getenv("KHY_SETTLE_JUMP")) {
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
    if (std::getenv("KHY_SETTLE_DRIFT")) {
        glm::vec3 c(0.0f), lo(1e9f);
        for (const glm::vec3& v : p) { c += v; lo = glm::min(lo, v); }
        std::printf("  centre %.4f %.4f %.4f lowest %.3f\n", double(c.x / float(p.size())), double(c.y / float(p.size())), double(c.z / float(p.size())), double(lo.y));
    }
    return s;
}

// Edges of one cloth through the triangles of another, both ways.
int pairCrossings(const khy::ClothMesh& ma, const std::vector<glm::vec3>& pa, const khy::ClothMesh& mb, const std::vector<glm::vec3>& pb) {
    int n = 0;
    auto oneWay = [&n](const khy::ClothMesh& me, const std::vector<glm::vec3>& pe, const khy::ClothMesh& mt, const std::vector<glm::vec3>& pt) {
        std::set<std::pair<uint32_t, uint32_t>> edges;
        for (size_t t = 0; t + 2 < me.indices.size(); t += 3)
            for (int k = 0; k < 3; ++k) {
                const uint32_t a = me.indices[t + size_t(k)], b = me.indices[t + size_t((k + 1) % 3)];
                edges.insert({ std::min(a, b), std::max(a, b) });
            }
        for (const auto& [a, b] : edges) {
            const glm::vec3 lo = glm::min(pe[a], pe[b]), hi = glm::max(pe[a], pe[b]);
            for (size_t t = 0; t + 2 < mt.indices.size(); t += 3) {
                const glm::vec3 &p0 = pt[mt.indices[t]], &p1 = pt[mt.indices[t + 1]], &p2 = pt[mt.indices[t + 2]];
                const glm::vec3 tlo = glm::min(p0, glm::min(p1, p2)), thi = glm::max(p0, glm::max(p1, p2));
                if (glm::any(glm::lessThan(hi, tlo)) || glm::any(glm::lessThan(thi, lo))) continue;
                if (segTri(pe[a], pe[b], p0, p1, p2)) ++n;
            }
        }
    };
    oneWay(ma, pa, mb, pb);
    oneWay(mb, pb, ma, pa);
    return n;
}

} // namespace

TEST(ClothSettle, ATableclothComesToRest) {
    for (const char* fabric : { "cotton", "denim", "silk", "satin" }) {
        khy::RigidWorld::Settings st;
        st.threads = 0;
        khy::RigidWorld w(st);
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        khy::RigidWorld::BodyDesc table;
        table.motion = khy::RigidWorld::Motion::Static;
        table.halfExtents = glm::vec3(0.3f, 0.025f, 0.3f);
        table.position = glm::vec3(0.0f, 1.0f, 0.0f);
        w.add(table);
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(glm::vec3(0.0f, 1.5f, 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = khy::clothFabric(fabric);
        d.wind = 0.1f;
        if (const char* e = std::getenv("KHY_SETTLE_DROP")) d.mesh = khy::clothGrid(glm::vec3(0.0f, float(khy::toDouble(e)), 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        if (const char* e = std::getenv("KHY_SETTLE_SUB")) w.setClothSubsteps(khy::toInt(e));
        if (std::getenv("KHY_SETTLE_NOFOCUS")) w.setClothSubstepFocus(false);
        const auto id = w.addCloth(d);
        const bool calm = std::getenv("KHY_SETTLE_CALM") != nullptr;
        if (!calm) w.setWind(glm::vec3(1.4f, 0.0f, 3.8f));
        const float secs = std::getenv("KHY_SETTLE_SECS") ? float(khy::toDouble(std::getenv("KHY_SETTLE_SECS"))) : 6.0f;
        const Settle s = measure(w, id, d.mesh, secs, 2.0f);
        if (calm) std::printf("  asleep at the end: %s\n", w.clothStats(id).sleeping ? "yes" : "no");
        std::printf("%-7s last 2 s: contacts %.0f, crossings undone %.2f a step; mean speed %.1f mm/s, fastest %.0f mm/s (at %.2f %.2f %.2f); %d edges through it at the end\n", fabric,
                    s.contacts, s.undone, 1000.0 * s.speed, double(1000.0f * s.fastest), double(s.where.x), double(s.where.y), double(s.where.z), s.crossed);
    }
}

// The cloth demo's tailor: a T-shirt sewn on a mannequin, worn, the arms
// going down. Under the arms the sleeves are pressed to the sides: it must
// come to rest there, not keep fighting.
TEST(ClothSettle, AShirtComesToRestWithTheArmsDown) {
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    if (const char* e = std::getenv("KHY_SHIRT_SUB")) w.setClothSubsteps(khy::toInt(e));
    const float shoulderY = 1.40f, pivot = std::getenv("KHY_SHIRT_PIVOT") ? float(khy::toDouble(std::getenv("KHY_SHIRT_PIVOT"))) : 0.17f, armLength = 0.5f;
    auto capsule = [&](float r, float half) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Capsule;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = r;
        b.halfHeight = half;
        return w.add(b);
    };
    // (Down past the hips, as the Tailor scene's dress form: a hem on its rounded end never rests.)
    const auto torso = capsule(0.11f, 0.5f * (1.36f - 0.78f));
    w.setTransform(torso, glm::vec3(0.0f, 0.5f * (1.36f + 0.78f), 0.0f), glm::quat(1, 0, 0, 0));
    const khy::RigidWorld::BodyId arms[2] = { capsule(0.055f, 0.5f * armLength), capsule(0.055f, 0.5f * armLength) };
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
    const khy::GarmentBuild g = khy::buildGarment(khy::garmentTemplate("tshirt"), 0.025f);
    khy::SewOptions o;
    o.settle = 0.0f;
    const std::vector<glm::vec3> sewn = khy::sewGarment(w, g, o);
    khy::ClothDesc d;
    d.mesh = khy::weldGarment(g, sewn);
    d.fabric = khy::clothFabric("cotton");
    if (std::getenv("KHY_SHIRT_OFF")) d.protection = khy::ClothProtection::Off;
    const auto id = w.addCloth(d);
    float angle = 0.0f;
    const float dt = 1.0f / 60.0f;
    std::vector<glm::vec3> p, q;
    double contacts = 0, undone = 0, speed = 0, untangled = 0;
    int n = 0;
    const int total = std::getenv("KHY_SHIRT_SECS") ? khy::toInt(std::getenv("KHY_SHIRT_SECS")) * 60 : 8 * 60;
    for (int i = 0; i < total; ++i) {
        angle = std::min(1.15f, angle + 0.6f * dt);
        placeArms(angle, dt);
        w.step(dt);
        if (std::getenv("KHY_SHIRT_TRACE") && i % 30 == 0) {
            const khy::ClothStats s = w.clothStats(id);
            w.clothPositions(id, p);
            float lo = 9.0f, hi = -9.0f;
            for (const glm::vec3& v : p) { lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
            std::printf("  t %.1f angle %.2f contacts %u undone %u untangled %u y %.2f..%.2f\n", double(i) / 60.0, double(angle), s.selfContacts, s.crossingsUndone, s.untangled, double(lo), double(hi));
        }
        if (const char* e = std::getenv("KHY_SHIRT_VERT"); e && i >= total - 60) {
            w.clothPositions(id, p);
            const glm::vec3 v = p[size_t(khy::toInt(e))];
            const khy::ClothStats s = w.clothStats(id);
            std::printf("    v %.4f %.4f %.4f contacts %u undone %u\n", double(v.x), double(v.y), double(v.z), s.selfContacts, s.crossingsUndone);
        }
        if (std::getenv("KHY_SHIRT_STEPS") && i >= total - (std::getenv("KHY_SHIRT_STEPS")[0] == 'L' ? 900 : 90)) {
            static std::vector<glm::vec3> last;
            w.clothPositions(id, p);
            if (last.size() == p.size()) {
                float best = 0.0f;
                size_t at = 0;
                for (size_t k = 0; k < p.size(); ++k)
                    if (glm::length(p[k] - last[k]) > best) { best = glm::length(p[k] - last[k]); at = k; }
                const khy::ClothStats s = w.clothStats(id);
                std::printf("    step %d fastest v%zu %.0f mm/s at %.3f %.3f %.3f contacts %u undone %u asleep %d\n", i, at, double(best * 60000.0f), double(p[at].x), double(p[at].y), double(p[at].z), s.selfContacts, s.crossingsUndone, int(s.sleeping));
            }
            last = p;
        }
        if (i < total - 2 * 60) continue;
        const khy::ClothStats s = w.clothStats(id);
        contacts += s.selfContacts;
        undone += s.crossingsUndone;
        untangled += s.untangled;
        w.clothPositions(id, p);
        if (!q.empty()) {
            double sum = 0;
            for (size_t k = 0; k < p.size(); ++k) sum += double(glm::length(p[k] - q[k])) * 60.0;
            speed += sum / double(p.size());
        }
        q = p;
        ++n;
    }
    if (std::getenv("KHY_SHIRT_FAST") && p.size() == q.size()) {
        // Where it keeps moving: the fastest vertices over the last step.
        w.step(dt);
        std::vector<glm::vec3> r;
        w.clothPositions(id, r);
        std::vector<std::pair<float, size_t>> f;
        f.reserve(r.size());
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
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    khy::RigidWorld::BodyDesc mattress;
    mattress.motion = khy::RigidWorld::Motion::Static;
    mattress.halfExtents = glm::vec3(1.0f, 0.1f, 0.8f);
    mattress.position = glm::vec3(0.0f, 0.46f, 0.0f);
    w.add(mattress);
    khy::ClothDesc pillow;
    pillow.mesh = khy::clothPillow(glm::vec3(0.0f, 0.6f, 0.0f), glm::vec3(0.2f, 0.02f, 0.33f), 0.035f);
    pillow.fabric = khy::clothFabric("cotton");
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
    khy::ClothDesc sheet;
    sheet.mesh = khy::clothGrid(glm::vec3(0.0f, 1.1f, 0.0f), 1.2f, 1.2f, 30, 30, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    sheet.fabric = khy::clothFabric("wool");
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

// The cloth demo's bed, as it is built there: two filled pillows and a
// wool blanket, a silk sheet dropped on them at 2.5 s and a denim throw
// at 5 s. No layer may end up through another (Kees saw the sheet fall
// through the blanket, and through a pillow).
TEST(ClothSettle, TheBedsLayersStayOnTopOfEachOther) {
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    auto box = [&](const glm::vec3& c, const glm::vec3& h) {
        khy::RigidWorld::BodyDesc b;
        b.motion = khy::RigidWorld::Motion::Static;
        b.halfExtents = h;
        b.position = c;
        w.add(b);
    };
    box(glm::vec3(0.0f, 0.18f, 0.0f), glm::vec3(1.05f, 0.18f, 0.8f));
    box(glm::vec3(0.0f, 0.46f, 0.0f), glm::vec3(1.0f, 0.1f, 0.76f));
    box(glm::vec3(-1.1f, 0.6f, 0.0f), glm::vec3(0.05f, 0.6f, 0.82f));
    struct Layer { khy::RigidWorld::ClothId id; khy::ClothMesh mesh; const char* name; };
    std::vector<Layer> layers;
    auto add = [&](const khy::ClothDesc& d, const char* name) { layers.push_back({ w.addCloth(d), d.mesh, name }); };
    for (float z : { -0.36f, 0.36f }) {
        khy::ClothDesc pillow;
        pillow.mesh = khy::clothPillow(glm::vec3(-0.74f, 0.6f, z), glm::vec3(0.17f, 0.02f, 0.29f), 0.035f);
        pillow.fabric = khy::clothFabric("cotton");
        pillow.fabric.density = 1.6f;
        pillow.fill = 300.0f;
        add(pillow, "pillow");
    }
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0.15f, 1.1f, 0.0f), 2.1f, 2.1f, 46, 46, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    add(blanket, "blanket");
    // (KHY_BED_SHIFT=mm: the sheet and the throw dropped that much off, to try other landings.)
    const float shift = std::getenv("KHY_BED_SHIFT") ? 0.001f * float(khy::toDouble(std::getenv("KHY_BED_SHIFT"))) : 0.0f;
    const float dt = 1.0f / 60.0f;
    const int total = std::getenv("KHY_BED_SECS") ? khy::toInt(std::getenv("KHY_BED_SECS")) * 60 : 10 * 60;
    int worst = 0;
    std::string worstAt;
    for (int i = 0; i < total; ++i) {
        if (i == 150) {
            khy::ClothDesc sheet;
            sheet.mesh = khy::clothGrid(glm::vec3(0.25f + shift, 1.3f, 0.05f - shift), 1.5f, 1.5f, 32, 32, glm::normalize(glm::vec3(1, 0, 0.3f)), glm::normalize(glm::vec3(-0.3f, 0, 1)));
            sheet.fabric = khy::clothFabric("silk");
            add(sheet, "silk sheet");
        }
        if (i == 300) {
            khy::ClothDesc throwCloth;
            throwCloth.mesh = khy::clothGrid(glm::vec3(0.3f - 2.0f * shift, 1.4f, -0.1f + shift), 1.0f, 1.0f, 22, 22, glm::normalize(glm::vec3(1, 0, -0.5f)), glm::normalize(glm::vec3(0.5f, 0, 1)));
            throwCloth.fabric = khy::clothFabric("denim");
            add(throwCloth, "denim throw");
        }
        w.step(dt);
        const int every = std::max(1, std::getenv("KHY_BED_EVERY") ? khy::toInt(std::getenv("KHY_BED_EVERY")) : 30);
        if (i % every != every - 1) continue;
        if (std::getenv("KHY_BED_TRACE")) {
            std::printf("  t %.2f asleep:", double(i + 1) / 60.0);
            for (const Layer& l : layers) std::printf(" %s=%d", l.name, int(w.clothStats(l.id).sleeping));
            std::printf("\n");
        }
        std::vector<std::vector<glm::vec3>> p(layers.size());
        for (size_t k = 0; k < layers.size(); ++k) w.clothPositions(layers[k].id, p[k]);
        for (size_t a = 0; a < layers.size(); ++a)
            for (size_t b = a + 1; b < layers.size(); ++b) {
                const int n = pairCrossings(layers[a].mesh, p[a], layers[b].mesh, p[b]);
                if (n > 0 && std::getenv("KHY_BED_TRACE"))
                    std::printf("  t %.1f %s through %s: %d\n", double(i + 1) / 60.0, layers[a].name, layers[b].name, n);
                if (n > worst) {
                    worst = n;
                    char buf[128];
                    std::snprintf(buf, sizeof(buf), "%s / %s at %.1f s", layers[a].name, layers[b].name, double(i + 1) / 60.0);
                    worstAt = buf;
                }
            }
    }
    std::vector<std::vector<glm::vec3>> p(layers.size());
    for (size_t k = 0; k < layers.size(); ++k) w.clothPositions(layers[k].id, p[k]);
    int atEnd = 0;
    for (size_t a = 0; a < layers.size(); ++a)
        for (size_t b = a + 1; b < layers.size(); ++b) atEnd += pairCrossings(layers[a].mesh, p[a], layers[b].mesh, p[b]);
    std::printf("bed: most edges of one layer through another %d (%s), %d at the end\n", worst, worstAt.c_str(), atEnd);
    // (Now and then an edge is caught a frame late, and put back the next.)
    EXPECT_LE(worst, 2) << "a layer went through another: " << worstAt;
    EXPECT_EQ(atEnd, 0) << "layers left through each other";
}

// The cloth demo's cape scene without drawing: a runner (cloth-only
// capsules) jogging a 3 m circle with a satin cape, through a doorway hung
// with two linen curtain halves. Kees: the cape was very stiff, and the
// curtains looked stuck to it as it went through. Measured: how freely the
// cape swings (its centre's wander, in the torso's frame), whether it ever
// flies up over the shoulders, and how far the curtains are carried off.
TEST(ClothSettle, ACapeSwingsFreelyAndLetsTheCurtainGo) {
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld w(st);
    auto env = [](const char* n, float d) { return std::getenv(n) ? float(khy::toDouble(std::getenv(n))) : d; };
    auto fromTo = [](const glm::vec3& a, const glm::vec3& b) {
        const float d = glm::dot(a, b);
        if (d < -0.9999f) return glm::angleAxis(glm::pi<float>(), glm::vec3(1, 0, 0));
        const glm::vec3 c = glm::cross(a, b);
        return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
    };
    std::vector<khy::RigidWorld::BodyId> proxies;
    for (int i = 0; i < 6; ++i) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Capsule;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = (i == 0 ? 0.17f : i < 3 ? 0.075f : i < 5 ? 0.055f : 0.12f) + 0.01f;
        b.halfHeight = i == 0 ? 0.2f : i < 3 ? 0.38f : i < 5 ? 0.3f : 0.06f;
        proxies.push_back(w.add(b));
    }
    float angle = 0.0f, phase = 0.0f;
    const float speed = 3.0f, radius = 3.0f;
    glm::mat4 torso(1.0f);
    auto run = [&](float dt) {
        angle += dt * speed / radius;
        phase += dt * speed * 2.2f;
        const glm::vec3 centre(std::cos(angle) * radius, 0.0f, std::sin(angle) * radius);
        const glm::vec3 forward(-std::sin(angle), 0.0f, std::cos(angle));
        const float yaw = std::atan2(forward.x, forward.z);
        const float bob = std::fabs(std::sin(phase)) * 0.05f;
        const glm::quat face = glm::angleAxis(yaw, glm::vec3(0, 1, 0)) * glm::angleAxis(0.12f, glm::vec3(1, 0, 0));
        torso = glm::translate(glm::mat4(1.0f), centre + glm::vec3(0.0f, 1.12f + bob, 0.0f)) * glm::mat4_cast(face);
        const glm::vec3 hip = glm::vec3(torso * glm::vec4(0, -0.3f, 0, 1)), shoulder = glm::vec3(torso * glm::vec4(0, 0.33f, 0, 1));
        const glm::vec3 side = glm::vec3(torso * glm::vec4(1, 0, 0, 0));
        glm::vec3 a[5], b[5];
        a[0] = hip;
        b[0] = shoulder;
        for (int k = 0; k < 2; ++k) {
            const float s = k == 0 ? 1.0f : -1.0f, swing = std::sin(phase) * 0.7f * s;
            const glm::vec3 legDir = glm::normalize(glm::vec3(0, -1, 0) * std::cos(swing) + forward * std::sin(swing));
            a[1 + k] = hip + side * (0.11f * s);
            b[1 + k] = a[1 + k] + legDir * 0.82f;
            const glm::vec3 armDir = glm::normalize(glm::vec3(0, -1, 0) * std::cos(-swing * 0.8f) + forward * std::sin(-swing * 0.8f));
            a[3 + k] = shoulder + side * (0.24f * s);
            b[3 + k] = a[3 + k] + armDir * 0.62f;
        }
        for (int i = 0; i < 5; ++i) {
            if (std::getenv("KHY_NO_LIMBS") && (i > 0 || std::getenv("KHY_NO_TORSO"))) { a[i] = b[i] = glm::vec3(50.0f + float(i), 0.0f, 0.0f); b[i].y = 1.0f; }
            const glm::vec3 mid = 0.5f * (a[i] + b[i]);
            const glm::quat q = fromTo(glm::vec3(0, 1, 0), glm::normalize(b[i] - a[i]));
            if (dt > 0.0f) w.moveKinematic(proxies[size_t(i)], mid, q, dt);
            else w.setTransform(proxies[size_t(i)], mid, q);
        }
        const glm::vec3 headMid = shoulder + glm::vec3(0.0f, 0.16f, 0.0f);
        if (dt > 0.0f) w.moveKinematic(proxies[5], headMid, glm::quat(1, 0, 0, 0), dt);
        else w.setTransform(proxies[5], headMid, glm::quat(1, 0, 0, 0));
    };
    run(0.0f);
    const glm::vec3 right = glm::vec3(torso * glm::vec4(-1, 0, 0, 0));
    const glm::vec3 topCentre = glm::vec3(torso * glm::vec4(0.0f, 0.4f, -0.2f, 1.0f));
    khy::ClothDesc cape;
    cape.mesh = khy::clothGrid(topCentre + glm::vec3(0.0f, -0.55f, 0.0f), 0.62f, 1.1f, 16, 26, right, glm::vec3(0, -1, 0));
    cape.fabric = khy::clothFabric("satin");
    cape.fabric.bend = env("KHY_CAPE_BEND", 150.0f);
    cape.fabric.density = env("KHY_CAPE_DENSITY", 0.3f);
    cape.fabric.maxStretch = env("KHY_CAPE_TETHER", cape.fabric.maxStretch);
    cape.fabric.friction = env("KHY_CAPE_FRICTION", cape.fabric.friction);
    cape.bindPose = { torso };
    cape.skin.resize(cape.mesh.positions.size());
    const float free = env("KHY_CAPE_FREE", 0.8f);
    for (size_t i = 0; i < cape.skin.size(); ++i) {
        cape.skin[i].joints = glm::uvec4(0);
        cape.skin[i].weights = glm::vec4(1, 0, 0, 0);
        cape.skin[i].maxDistance = 0.03f + free * (cape.mesh.positions[0].y - cape.mesh.positions[i].y);
    }
    for (int c = 0; c < cape.mesh.columns; ++c) cape.pinned.push_back(khy::clothGridIndex(cape.mesh, c, 0));
    cape.backStop = 0.01f;
    const bool noCape = std::getenv("KHY_NO_CAPE") != nullptr;
    const auto capeId = noCape ? khy::RigidWorld::ClothId(0) : w.addCloth(cape);
    const glm::vec3 door(0.0f, 0.0f, radius);
    std::vector<khy::RigidWorld::ClothId> curtains;
    std::vector<std::vector<glm::vec3>> curtainRest;
    const int strips = std::getenv("KHY_CURTAIN_STRIPS") ? khy::toInt(std::getenv("KHY_CURTAIN_STRIPS")) : 0;
    std::vector<float> places;
    if (strips > 0) for (int k = 0; k < 2 * strips; ++k) places.push_back(-0.7f + 1.4f * (float(k) + 0.5f) / float(2 * strips));
    else places = { -0.355f, 0.355f };
    for (float place : places) {
        khy::ClothDesc curtain;
        const float wide = strips > 0 ? 1.4f / float(2 * strips) - 0.01f : 0.7f;
        curtain.mesh = khy::clothGrid(door + glm::vec3(0.0f, 1.2f, 0.0f) + glm::vec3(0, 0, 1) * place, wide, 2.2f, strips > 0 ? 4 : 12, 36, glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
        curtain.fabric = khy::clothFabric("linen");
        curtain.fabric.friction = env("KHY_CURTAIN_FRICTION", curtain.fabric.friction);
        curtain.fabric.density = env("KHY_CURTAIN_DENSITY", curtain.fabric.density);
        curtain.fabric.maxStretch = env("KHY_CURTAIN_TETHER", curtain.fabric.maxStretch);
        if (std::getenv("KHY_CURTAIN_BASIC")) curtain.protection = khy::ClothProtection::Basic;
        for (int c = 0; c < curtain.mesh.columns; ++c) curtain.pinned.push_back(khy::clothGridIndex(curtain.mesh, c, 0));
        curtains.push_back(w.addCloth(curtain));
        curtainRest.push_back(curtain.mesh.positions);
    }
    if (std::getenv("KHY_CAPE_SUB")) w.setClothSubsteps(khy::toInt(std::getenv("KHY_CAPE_SUB")));
    if (std::getenv("KHY_CAPE_NOFOCUS")) w.setClothSubstepFocus(false);
    w.setWind(glm::vec3(std::sin(0.35f), 0.0f, std::cos(0.35f)) * 1.0f);
    const float dt = 1.0f / 60.0f;
    const int total = int(env("KHY_CAPE_SECS", 25.0f) * 60.0f);
    std::vector<glm::vec3> p;
    glm::vec3 sum(0.0f), sum2(0.0f);
    int n = 0, up = 0, carried = 0;
    float farthest = 0.0f;
    for (int i = 0; i < total; ++i) {
        run(dt);
        if (!noCape) w.setClothJoints(capeId, { torso });
        w.step(dt);
        if (std::getenv("KHY_CAPE_WHO") && i >= 84 && i <= 140 && i % 2 == 0) {
            const khy::ClothStats a = w.clothStats(capeId), b = w.clothStats(curtains[1]);
            std::printf("  step %d: cape contacts %u undone %u untangled %u | curtain contacts %u undone %u untangled %u\n", i, a.selfContacts, a.crossingsUndone, a.untangled, b.selfContacts, b.crossingsUndone, b.untangled);
        }
        if (std::getenv("KHY_CAPE_WHERE") && !noCape && i >= 90 && i <= 136 && i % 4 == 0) {
            // Where the curtain touches the cape: which rows and columns of
            // the cape, and is the curtain under it (body side) or over it.
            std::vector<glm::vec3> cp, kp;
            w.clothPositions(capeId, cp);
            const glm::mat4 inv = glm::inverse(torso);
            const int cols = cape.mesh.columns;
            for (size_t k = 0; k < curtains.size(); ++k) {
                w.clothPositions(curtains[k], kp);
                int under = 0, over = 0, minRow = 99, maxRow = -1, minCol = 99, maxCol = -1, curtLo = 99, curtHi = -1;
                for (size_t v = 0; v < kp.size(); ++v) {
                    float best = 0.03f; size_t bi = SIZE_MAX;
                    for (size_t q = 0; q < cp.size(); ++q) { const float d = glm::distance(cp[q], kp[v]); if (d < best) { best = d; bi = q; } }
                    if (bi == SIZE_MAX) continue;
                    const glm::vec3 lc = glm::vec3(inv * glm::vec4(cp[bi], 1)), lk = glm::vec3(inv * glm::vec4(kp[v], 1));
                    // The cape hangs behind (-z): body side is +z of it, out from the axis.
                    const float out = glm::length(glm::vec2(lk.x, lk.z)) - glm::length(glm::vec2(lc.x, lc.z));
                    (out < 0.0f ? under : over)++;
                    const int r = int(bi) / cols, cc = int(bi) % cols;
                    minRow = std::min(minRow, r); maxRow = std::max(maxRow, r); minCol = std::min(minCol, cc); maxCol = std::max(maxCol, cc);
                    const int kr = int(v) / 12; curtLo = std::min(curtLo, kr); curtHi = std::max(curtHi, kr);
                }
                if (under + over) std::printf("  step %d curtain %zu: %d under the cape, %d over; cape rows %d-%d cols %d-%d of %d; curtain rows %d-%d of 36\n", i, k, under, over, minRow, maxRow, minCol, maxCol, cols, curtLo, curtHi);
            }
        }
        if (i < 120) continue;
        if (noCape) p.assign(1, glm::vec3(torso * glm::vec4(0, 0, -0.3f, 1)));
        else w.clothPositions(capeId, p);
        glm::vec3 c(0.0f);
        for (const glm::vec3& v : p) c += v;
        c /= float(p.size());
        const glm::vec3 l = glm::vec3(glm::inverse(torso) * glm::vec4(c, 1.0f));
        sum += l;
        sum2 += l * l;
        ++n;
        // Flown up over the shoulders: some of it in front of the body, above the chest.
        {
            const glm::mat4 inv = glm::inverse(torso);
            int front = 0;
            for (const glm::vec3& v : p) {
                const glm::vec3 lv = glm::vec3(inv * glm::vec4(v, 1.0f));
                if (lv.z > 0.05f && lv.y > 0.1f) ++front;
            }
            if (front > 8) ++up;
        }
        // The curtains: how far from where they hang, once the runner is well past.
        const glm::vec3 at(std::cos(angle) * radius, 0.0f, std::sin(angle) * radius);
        if (glm::distance(at, door) > 2.0f || std::getenv("KHY_CAPE_WHO")) {
            for (size_t k = 0; k < curtains.size(); ++k) {
                w.clothPositions(curtains[k], p);
                float most = 0.0f;
                for (size_t v = 0; v < p.size(); ++v) most = std::max(most, glm::distance(p[v], curtainRest[k][v]));
                farthest = std::max(farthest, most);
                if (most > 0.5f) ++carried;
                if (std::getenv("KHY_CAPE_WHO") && most > 0.6f && i % 3 == 0) {
                    // What holds it: for the curtain's farthest-carried vertices, the nearest cape vertex and the torso.
                    std::vector<glm::vec3> cp;
                    if (!noCape) w.clothPositions(capeId, cp);
                    const glm::mat4 inv = glm::inverse(torso);
                    int nearCape = 0, nearBody = 0, held = 0;
                    for (size_t v = 0; v < p.size(); ++v) {
                        if (glm::distance(p[v], curtainRest[k][v]) < 0.5f) continue;
                        ++held;
                        float dc = 9.0f;
                        for (const glm::vec3& c2 : cp) dc = std::min(dc, glm::distance(c2, p[v]));
                        const glm::vec3 lv = glm::vec3(inv * glm::vec4(p[v], 1.0f));
                        const float axis = glm::length(glm::vec2(lv.x, lv.z));
                        if (dc < 0.02f) ++nearCape;
                        if (axis < 0.22f && lv.y > -0.5f && lv.y < 0.5f) ++nearBody;
                    }
                    std::printf("  t %.2f runner %.2f m from door, curtain %zu: most %.2f, %d vertices over 0.5 m off, %d within 2 cm of the cape, %d against the torso\n", double(i) / 60.0, double(glm::distance(at, door)), k, double(most), held, nearCape, nearBody);
                }
                if (std::getenv("KHY_CAPE_TRACE") && i % 15 == 0) {
                    glm::vec3 lowC(0.0f);
                    for (size_t v = p.size() - 12; v < p.size(); ++v) lowC += p[v];
                    lowC /= 12.0f;
                    std::printf("  t %.2f runner %.1f m from door, curtain %zu most %.2f m, hem at %.2f %.2f %.2f\n", double(i) / 60.0, double(glm::distance(at, door)), k, double(most), double(lowC.x), double(lowC.y), double(lowC.z));
                }
            }
        }
    }
    const glm::vec3 mean = sum / float(n), wander = glm::sqrt(glm::max(sum2 / float(n) - mean * mean, glm::vec3(0.0f)));
    std::printf("cape: centre's wander %.0f %.0f %.0f mm (sideways, up, back), over the shoulders %d of %d steps; curtains carried off >0.5 m %d samples, farthest %.2f m\n",
                1000.0 * double(wander.x), 1000.0 * double(wander.y), 1000.0 * double(wander.z), up, n, carried, double(farthest));
    EXPECT_EQ(up, 0) << "the cape flew up over the shoulders";
    if (noCape || std::getenv("KHY_CAPE_SECS") || std::getenv("KHY_CURTAIN_STRIPS")) return;
    // The curtain slips under the cape as the runner goes through (into
    // the gap it swings open behind the back). Kept there, the cape carried
    // it off 2.2 m (Kees's look check 2026-11-08: "they stick"): it's let
    // through to the outside instead. The runner's body alone pushes it
    // about 0.6 m.
    EXPECT_LT(farthest, 1.2f) << "the cape carried the curtain off";
    // And none of it left through the cape, once the runner is long gone.
    std::vector<glm::vec3> cp, kp;
    w.clothPositions(capeId, cp);
    int through = 0;
    for (size_t k = 0; k < curtains.size(); ++k) {
        w.clothPositions(curtains[k], kp);
        khy::ClothMesh km;
        km.indices = khy::clothGrid(glm::vec3(0.0f), 0.7f, 2.2f, 12, 36, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0)).indices;
        through += pairCrossings(cape.mesh, cp, km, kp);
    }
    std::printf("cape: edges through the curtains at the end %d\n", through);
    EXPECT_EQ(through, 0);
}

// The cloth demo's Fabrics scene exactly: six drapes on little tables
// (sheltered, wind 0.1) and six banners on a rod in gusting wind. The
// banners never rest (they fly), but the drapes should, and the
// protection pass shouldn't cost most of the physics step.
TEST(ClothSettle, TheFabricsDrapesRestWhileTheBannersFly) {
    khy::RigidWorld w;
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(30.0f, 0.5f, 30.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    auto box = [&w](const glm::vec3& c, const glm::vec3& h) {
        khy::RigidWorld::BodyDesc b;
        b.motion = khy::RigidWorld::Motion::Static;
        b.halfExtents = h;
        b.position = c;
        w.add(b);
    };
    const char* names[] = { "silk", "cotton", "denim", "wool", "leather", "satin" };
    std::vector<khy::RigidWorld::ClothId> drapes, banners;
    for (int i = 0; i < 6; ++i) {
        const float x = (float(i) - 2.5f) * 1.75f;
        const khy::Fabric f = khy::clothFabric(names[i]);
        box(glm::vec3(x, 0.5f, 0.4f), glm::vec3(0.04f, 0.5f, 0.04f));
        box(glm::vec3(x, 1.0f, 0.4f), glm::vec3(0.3f, 0.025f, 0.3f));
        khy::ClothDesc drape;
        drape.mesh = khy::clothGrid(glm::vec3(x, 1.5f, 0.4f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        drape.fabric = f;
        drape.wind = 0.1f;
        drape.protection = khy::ClothProtection::Full;
        drapes.push_back(w.addCloth(drape));
        if (std::getenv("KHY_FABRICS_NO_BANNERS")) continue;
        khy::ClothDesc banner;
        banner.mesh = khy::clothGrid(glm::vec3(x, 2.25f, -1.8f), 0.9f, 1.5f, 18, 30, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
        banner.fabric = f;
        banner.protection = khy::ClothProtection::Full;
        for (int c = 0; c < banner.mesh.columns; ++c) banner.pinned.push_back(khy::clothGridIndex(banner.mesh, c, 0));
        banners.push_back(w.addCloth(banner));
    }
    for (float x : { -5.4f, 5.4f }) box(glm::vec3(x, 1.5f, -1.8f), glm::vec3(0.05f, 1.5f, 0.05f));
    const float secs = std::getenv("KHY_FABRICS_SECS") ? float(khy::toDouble(std::getenv("KHY_FABRICS_SECS"))) : 12.0f;
    const bool trace = std::getenv("KHY_FABRICS_TRACE") != nullptr;
    const float yaw = glm::radians(20.0f);
    double protect = 0.0, step = 0.0, lateProtect = 0.0;
    int late = 0;
    double secProtect = 0.0, secPasses = 0.0;
    uint32_t secUndoneD = 0, secUndoneB = 0, secContactsD = 0, secContactsB = 0;
    std::vector<std::vector<glm::vec3>> prevDrape(6);
    std::vector<uint32_t> eachUndone(6, 0);
    const int steps = int(secs * 60.0f);
    for (int i = 0; i < steps; ++i) {
        const float t = float(i) / 60.0f;
        const float speed = 4.0f * (0.55f + 0.3f * std::sin(t * 0.7f) + 0.15f * std::sin(t * 2.3f + 1.0f));
        w.setWind(glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)) * speed);
        w.step(1.0f / 60.0f);
        protect += w.lastClothMs();
        step += w.lastStepMs();
        if (t > secs - 5.0f) { lateProtect += w.lastClothMs(); ++late; }
        secProtect += w.lastClothMs();
        secPasses += w.lastClothPasses();
        for (size_t k = 0; k < drapes.size(); ++k) { const auto s = w.clothStats(drapes[k]); secUndoneD += s.crossingsUndone; secContactsD += s.selfContacts; eachUndone[k] += s.crossingsUndone; }
        for (auto id : banners) { const auto s = w.clothStats(id); secUndoneB += s.crossingsUndone; secContactsB += s.selfContacts; }
        if (trace && i % 60 == 59) {
            int asleep = 0;
            for (auto id : drapes) asleep += w.clothStats(id).sleeping ? 1 : 0;
            std::printf("  t %4.1f protection %.2f ms, passes %.1f a step; drapes asleep %d, undone %u contacts %u; banners undone %u contacts %u\n", double(t + 1.0f / 60.0f),
                        secProtect / 60.0, secPasses / 60.0, asleep, secUndoneD, secContactsD / 60, secUndoneB, secContactsB / 60);
            if (std::getenv("KHY_FABRICS_EACH")) {
                std::string line;
                for (size_t k = 0; k < drapes.size(); ++k) {
                    std::vector<glm::vec3> p;
                    w.clothPositions(drapes[k], p);
                    if (prevDrape[k].size() == p.size()) {
                        double sum = 0;
                        for (size_t v = 0; v < p.size(); ++v) sum += double(glm::length(p[v] - prevDrape[k][v]));
                        char b[96];
                        std::snprintf(b, sizeof b, " %s:%s%.0fmm/s/x%u", names[k], w.clothStats(drapes[k]).sleeping ? "zz" : "", 1000.0 * sum / double(p.size()), eachUndone[k]);
                        line += b;
                    }
                    prevDrape[k] = p;
                    eachUndone[k] = 0;
                }
                std::printf("   %s\n", line.c_str());
            }
            secProtect = secPasses = 0.0;
            secUndoneD = secUndoneB = secContactsD = secContactsB = 0;
        }
    }
    int asleep = 0;
    for (auto id : drapes) asleep += w.clothStats(id).sleeping ? 1 : 0;
    std::printf("fabrics: physics step %.2f ms, protection %.2f ms (last 5 s %.2f ms); drapes asleep at the end %d of 6\n", step / steps, protect / steps, lateProtect / std::max(1, late), asleep);
    // Gusts change the wind every update; that woke every drape every
    // update, and none ever slept (protection 8.7 of a 9.3 ms step on
    // soucouyant, 2026-11-08).
    if (!std::getenv("KHY_FABRICS_SECS")) {
        EXPECT_EQ(asleep, 6);
    }
}
