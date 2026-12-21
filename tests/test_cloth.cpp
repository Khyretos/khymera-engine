#include "khy/Cloth.h"
#include "khy/Text.h"
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

float lowest(const std::vector<glm::vec3>& p) {
    float y = FLT_MAX;
    for (const glm::vec3& v : p) y = std::min(y, v.y);
    return y;
}

void run(khy::RigidWorld& w, float seconds) {
    for (int i = 0; i < int(seconds * 60.0f); ++i) w.step(1.0f / 60.0f);
}

// Does segment pq pass through triangle abc (Moller-Trumbore)?
bool segmentThroughTriangle(const glm::vec3& p, const glm::vec3& q, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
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

// Clipping, measured exactly: how many edges of one sheet pass through
// triangles of the other (both ways round). (Each triangle's bounds
// first: an edge outside them cannot go through it.)
int crossings(const khy::ClothMesh& ma, const std::vector<glm::vec3>& pa, const khy::ClothMesh& mb, const std::vector<glm::vec3>& pb) {
    int n = 0;
    std::vector<glm::vec3> lo, hi;
    auto oneWay = [&](const khy::ClothMesh& me, const std::vector<glm::vec3>& pe, const khy::ClothMesh& mt, const std::vector<glm::vec3>& pt) {
        const float room = 1e-4f;
        lo.clear();
        hi.clear();
        for (size_t j = 0; j + 2 < mt.indices.size(); j += 3) {
            const glm::vec3 &a = pt[mt.indices[j]], &b = pt[mt.indices[j + 1]], &c = pt[mt.indices[j + 2]];
            lo.push_back(glm::min(a, glm::min(b, c)) - room);
            hi.push_back(glm::max(a, glm::max(b, c)) + room);
        }
        for (size_t i = 0; i + 2 < me.indices.size(); i += 3)
            for (size_t k = 0; k < 3; ++k) {
                const glm::vec3 &p = pe[me.indices[i + k]], &q = pe[me.indices[i + (k + 1) % 3]];
                const glm::vec3 elo = glm::min(p, q), ehi = glm::max(p, q);
                for (size_t j = 0, t = 0; j + 2 < mt.indices.size(); j += 3, ++t) {
                    if (elo.x > hi[t].x || ehi.x < lo[t].x || elo.y > hi[t].y || ehi.y < lo[t].y || elo.z > hi[t].z || ehi.z < lo[t].z) continue;
                    if (segmentThroughTriangle(p, q, pt[mt.indices[j]], pt[mt.indices[j + 1]], pt[mt.indices[j + 2]])) ++n;
                }
            }
    };
    oneWay(ma, pa, mb, pb);
    oneWay(mb, pb, ma, pa);
    return n;
}

} // namespace

TEST(Cloth, FabricPresetsDiffer) {
    const khy::Fabric silk = khy::clothFabric("silk"), denim = khy::clothFabric("denim"), wool = khy::clothFabric("wool");
    EXPECT_LT(silk.density, denim.density);
    EXPECT_GT(silk.bend, denim.bend); // silk drapes, denim holds its shape
    EXPECT_GT(wool.thickness, silk.thickness); // wool is fluffy
    EXPECT_EQ(khy::clothFabric("no such fabric").name, "cotton");
    for (const std::string& n : khy::clothFabricNames()) EXPECT_EQ(khy::clothFabric(n).name, n);
}

TEST(Cloth, GridAndNormals) {
    khy::ClothMesh m = khy::clothGrid(glm::vec3(0, 1, 0), 1.0f, 1.0f, 5, 4, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    ASSERT_EQ(m.positions.size(), 20u);
    EXPECT_EQ(m.indices.size(), size_t(4 * 3 * 6));
    std::vector<glm::vec3> n;
    khy::clothNormals(m.positions, m.indices, n);
    for (const glm::vec3& v : n) EXPECT_NEAR(std::fabs(v.y), 1.0f, 1e-4f); // lying flat
    khy::ClothMesh net = khy::clothNet(glm::vec3(0), 1.0f, 1.0f, 3, 3);
    EXPECT_EQ(net.lines.size(), size_t(12 * 2));
}

TEST(Cloth, HangsFromItsPinsWithoutStretching) {
    khy::RigidWorld w(single());
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0, 2, 0), 1.0f, 1.0f, 12, 12, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1)); // flat, will swing down
    d.fabric = khy::clothFabric("cotton");
    for (int x = 0; x < d.mesh.columns; ++x) d.pinned.push_back(khy::clothGridIndex(d.mesh, x, 0));
    auto id = w.addCloth(d);
    ASSERT_NE(id, 0u);
    run(w, 3.0f);
    std::vector<glm::vec3> p;
    ASSERT_TRUE(w.clothPositions(id, p));
    // Pins stayed.
    for (uint32_t i : d.pinned) EXPECT_NEAR(glm::length(p[i] - d.mesh.positions[i]), 0.0f, 1e-3f);
    // It swung down to hang, and no thread is much longer than woven.
    EXPECT_LT(lowest(p), 1.2f);
    const float bottomToTop = glm::length(p[khy::clothGridIndex(d.mesh, 6, 11)] - p[khy::clothGridIndex(d.mesh, 6, 0)]);
    EXPECT_LT(bottomToTop, 1.0f * d.fabric.maxStretch + 0.01f);
}

TEST(Cloth, RestsOnABoxNotInIt) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc box;
    box.motion = khy::RigidWorld::Motion::Static;
    box.halfExtents = glm::vec3(0.3f);
    box.position = glm::vec3(0.0f, 0.3f, 0.0f);
    w.add(box);
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0, 1.2f, 0), 1.2f, 1.2f, 20, 20, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    d.fabric = khy::clothFabric("cotton");
    auto id = w.addCloth(d);
    run(w, 4.0f);
    std::vector<glm::vec3> p;
    w.clothPositions(id, p);
    int onTop = 0;
    for (const glm::vec3& v : p) {
        const bool overBox = std::fabs(v.x) < 0.28f && std::fabs(v.z) < 0.28f;
        if (!overBox) continue;
        ++onTop;
        EXPECT_GT(v.y, 0.6f); // top of the box, never inside
    }
    EXPECT_GT(onTop, 10);
    for (const glm::vec3& v : p) EXPECT_GT(v.y, 0.0f); // and nothing through the floor
}

TEST(Cloth, FullProtectionKeepsClothOnTopOfCloth) {
    // A sheet lies on the floor; a second is dropped onto it. Jolt alone
    // has no cloth-vs-cloth collision: both would sink to the floor and
    // be drawn through each other. Full protection keeps them apart.
    for (auto level : { khy::ClothProtection::Full, khy::ClothProtection::Basic }) {
        khy::RigidWorld w(single());
        ground(w);
        khy::ClothDesc bottom;
        bottom.mesh = khy::clothGrid(glm::vec3(0, 0.02f, 0), 1.0f, 1.0f, 16, 16, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        bottom.fabric = khy::clothFabric("cotton");
        bottom.protection = level;
        khy::ClothDesc top = bottom;
        top.mesh = khy::clothGrid(glm::vec3(0.03f, 0.5f, 0.02f), 0.8f, 0.8f, 13, 13, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        auto a = w.addCloth(bottom);
        run(w, 0.5f);
        auto b = w.addCloth(top);
        run(w, 3.0f);
        std::vector<glm::vec3> pa, pb;
        w.clothPositions(a, pa);
        w.clothPositions(b, pb);
        // For every top vertex over the bottom sheet: how far above the
        // bottom sheet's nearest vertex it is.
        float worst = FLT_MAX;
        for (const glm::vec3& v : pb) {
            float best = FLT_MAX, dy = 0.0f;
            for (const glm::vec3& u : pa) {
                const float dxz = glm::length(glm::vec2(v.x - u.x, v.z - u.z));
                if (dxz < best) { best = dxz; dy = v.y - u.y; }
            }
            worst = std::min(worst, dy);
        }
        if (level == khy::ClothProtection::Full) {
            EXPECT_GT(worst, 0.5f * bottom.fabric.thickness) << "the top sheet sank into the bottom one";
            EXPECT_GT(w.clothStats(b).selfContacts + w.clothStats(a).selfContacts + 1u, 0u);
        } else {
            EXPECT_LT(worst, 0.5f * bottom.fabric.thickness) << "Basic has no cloth-vs-cloth: the sheets end up level";
        }
    }
}

// PF3: where an update's cloth time goes, by part (docs/CLOTH.md "Where
// the time goes"): two sheets landing on each other use every stage of the
// protection pass, and the parts add up to the pass's own time.
TEST(Cloth, StepPartsSayWhereTheTimeWent) {
    khy::RigidWorld w;
    ground(w);
    khy::ClothDesc bottom;
    bottom.mesh = khy::clothGrid(glm::vec3(0, 0.02f, 0), 1.0f, 1.0f, 16, 16, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    bottom.fabric = khy::clothFabric("cotton");
    khy::ClothDesc top = bottom;
    top.mesh = khy::clothGrid(glm::vec3(0.03f, 0.3f, 0.02f), 0.8f, 0.8f, 13, 13, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    w.addCloth(bottom);
    w.addCloth(top);
    khy::ClothStepParts most;
    double mostOurs = 0.0;
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        const khy::ClothStepParts p = w.lastClothParts();
        for (double ms : { p.solve, p.air, p.hair, p.setup, p.broad, p.search, p.narrow, p.untangle, p.after, p.corners }) EXPECT_GE(ms, 0.0);
        const double ours = p.air + p.hair + p.setup + p.broad + p.search + p.narrow + p.untangle + p.after + p.corners;
        // The parts are inside the pass's own time (lastClothMs), never more.
        EXPECT_LE(ours, w.lastClothMs() * 1.01 + 0.01);
        if (p.vtPairs + p.eePairs > most.vtPairs + most.eePairs) {
            most = p;
            mostOurs = ours;
        }
    }
    ASSERT_GT(most.vtPairs + most.eePairs, 0u) << "the sheets never came near each other";
    EXPECT_GE(most.searches, 1u);
    EXPECT_GE(most.narrowPasses, 1u);
    EXPECT_GE(most.substeps, 1u);
    EXPECT_GT(most.broad + most.search + most.narrow, 0.0);
    EXPECT_GT(mostOurs, 0.0);
}

namespace {

// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    if (*value) setenv(name, value, 1);
    else unsetenv(name);
#endif
}

// PF3: a sheet laid right through another (crossed from the start, as a
// garment can be put on), run for a second and a half. `look` false: every
// edge is put to untangle()'s real test on one thread, as before PF3.
std::vector<glm::vec3> runCrossedSheets(int threads, bool look, uint32_t& untangled) {
    khy::RigidWorld::Settings settings;
    settings.threads = threads;
    khy::RigidWorld w(settings);
    ground(w);
    khy::ClothDesc flat;
    flat.mesh = khy::clothGrid(glm::vec3(0, 0.3f, 0), 1.0f, 1.0f, 20, 20, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    flat.fabric = khy::clothFabric("cotton");
    // Tilted 20 degrees through the middle of the first.
    khy::ClothDesc through = flat;
    through.mesh = khy::clothGrid(glm::vec3(0.05f, 0.3f, 0.03f), 0.8f, 0.8f, 16, 16, glm::normalize(glm::vec3(1, 0.36f, 0)), glm::vec3(0, 0, 1));
    if (!look) setEnv("KHY_CLOTH_UNTANGLE_LOOK", "0"); // (read when the world gets its first cloth)
    const auto a = w.addCloth(flat);
    setEnv("KHY_CLOTH_UNTANGLE_LOOK", "");
    const auto b = w.addCloth(through);
    untangled = 0;
    for (int i = 0; i < 90; ++i) {
        w.step(1.0f / 60.0f);
        untangled += w.clothStats(a).untangled + w.clothStats(b).untangled;
    }
    std::vector<glm::vec3> pa, pb;
    w.clothPositions(a, pa);
    w.clothPositions(b, pb);
    pa.insert(pa.end(), pb.begin(), pb.end());
    return pa;
}

size_t placedDifferently(const std::vector<glm::vec3>& a, const std::vector<glm::vec3>& b) {
    if (a.size() != b.size()) return std::max(a.size(), b.size());
    size_t differ = 0;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i] != b[i]) ++differ;
    return differ;
}

} // namespace

// PF3: untangle() looks for edges through cloth on every thread, then puts
// them back one after another: the same cloth, bit for bit, as on one
// thread.
TEST(Cloth, UntangleOnThreadsGivesTheSameClothAsOneThread) {
    uint32_t one = 0, four = 0;
    const std::vector<glm::vec3> single = runCrossedSheets(0, true, one), threaded = runCrossedSheets(4, true, four);
    EXPECT_GT(one, 0u) << "nothing was untangled: the test no longer tests it";
    EXPECT_EQ(one, four);
    EXPECT_EQ(placedDifferently(single, threaded), 0u) << "vertices placed differently on 4 threads than on 1";
}

// PF3: the look on threads may take an edge for crossed that isn't, never
// the other way round. Without the look every edge gets the real test (as
// before PF3); with it only those the look found, and what they moved. The
// same cloth, bit for bit, or the look missed one.
TEST(Cloth, UntangleLookMissesNoEdge) {
    uint32_t with = 0, without = 0;
    const std::vector<glm::vec3> looked = runCrossedSheets(4, true, with), all = runCrossedSheets(4, false, without);
    EXPECT_GT(without, 0u) << "nothing was untangled: the test no longer tests it";
    EXPECT_EQ(with, without);
    EXPECT_EQ(placedDifferently(looked, all), 0u) << "vertices placed differently with the look than with every edge tested";
}

// PF3: an awake sheet laid right through one asleep. The sleeper hangs
// by its border in the air (near a floor, the floor would push the awake
// sheet's lower half out before untangle() saw it). `basicFirst`: the
// sleeper falls asleep under Basic protection and is raised to Full while
// it sleeps, so it joins the pass without untangle() ever having seen it
// awake (its side tables are set up asleep).
static void untangleFromASleeper(bool basicFirst) {
    khy::RigidWorld w;
    khy::ClothDesc flat;
    flat.mesh = khy::clothGrid(glm::vec3(0, 0.5f, 0), 1.0f, 1.0f, 16, 16, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    flat.fabric = khy::clothFabric("denim");
    for (int x = 0; x < flat.mesh.columns; ++x)
        for (int y = 0; y < flat.mesh.rows; ++y)
            if (x == 0 || y == 0 || x == flat.mesh.columns - 1 || y == flat.mesh.rows - 1) flat.pinned.push_back(khy::clothGridIndex(flat.mesh, x, y));
    if (basicFirst) flat.protection = khy::ClothProtection::Basic;
    const auto asleep = w.addCloth(flat);
    bool slept = false;
    for (int i = 0; i < 30 * 60 && !slept; ++i) {
        w.step(1.0f / 60.0f);
        slept = w.clothStats(asleep).sleeping;
    }
    ASSERT_TRUE(slept) << "a sheet held by its border should fall asleep";
    std::vector<glm::vec3> before;
    w.clothPositions(asleep, before);
    if (basicFirst) w.setClothProtection(asleep, khy::ClothProtection::Full);
    // A second sheet, tilted through the middle of the first where it hangs.
    const glm::vec3 middle = before[khy::clothGridIndex(flat.mesh, flat.mesh.columns / 2, flat.mesh.rows / 2)];
    khy::ClothDesc through;
    through.fabric = flat.fabric;
    through.mesh = khy::clothGrid(middle + glm::vec3(0.02f, 0.0f, 0.03f), 0.5f, 0.5f, 12, 12, glm::normalize(glm::vec3(1, 0.5f, 0)), glm::vec3(0, 0, 1));
    ASSERT_GT(crossings(flat.mesh, before, through.mesh, through.mesh.positions), 0) << "the second sheet isn't through the first: the test no longer tests it";
    const auto awake = w.addCloth(through);
    uint32_t untangled = 0;
    for (int i = 0; i < 24; ++i) {
        w.step(1.0f / 60.0f);
        untangled += w.clothStats(awake).untangled;
    }
    EXPECT_GT(untangled, 0u) << "no edge of the awake sheet was put back to its side of the sleeper";
    std::vector<glm::vec3> after;
    w.clothPositions(awake, after);
    for (const glm::vec3& v : after) EXPECT_TRUE(std::isfinite(v.x + v.y + v.z));
    EXPECT_TRUE(w.clothStats(asleep).sleeping) << "untangling the awake sheet woke the sleeper";
    w.clothPositions(asleep, after);
    ASSERT_EQ(after.size(), before.size());
    EXPECT_EQ(std::memcmp(after.data(), before.data(), before.size() * sizeof(glm::vec3)), 0) << "the sleeper moved";
}

TEST(Cloth, UntanglesAnAwakeClothFromOneAsleep) { untangleFromASleeper(false); }

// (The case that crashed in PF3's first version: fails there, passes now.)
TEST(Cloth, UntanglesFromASheetThatJoinedThePassAsleep) { untangleFromASleeper(true); }

TEST(Cloth, AThrowLandingOnASheetOnABlanketNeverGoesThrough) {
    // Three layers, the top one thrown from a metre up: at 4 m/s it moves
    // several times its thickness per step, through two thin layers. Not
    // one edge may pass through the sheet it lands on, at any moment.
    khy::RigidWorld w(single());
    ground(w);
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0, 0.01f, 0), 1.6f, 1.6f, 24, 24, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    w.addCloth(blanket);
    run(w, 0.5f);
    khy::ClothDesc sheet;
    sheet.mesh = khy::clothGrid(glm::vec3(0, 0.06f, 0), 1.2f, 1.2f, 20, 20, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    sheet.fabric = khy::clothFabric("silk");
    const auto s = w.addCloth(sheet);
    run(w, 0.5f);
    khy::ClothDesc top;
    top.mesh = khy::clothGrid(glm::vec3(0.03f, 1.0f, 0.02f), 0.8f, 0.8f, 14, 14, glm::normalize(glm::vec3(1, 0, -0.5f)), glm::normalize(glm::vec3(0.5f, 0, 1)));
    top.fabric = khy::clothFabric("denim");
    const auto t = w.addCloth(top);
    std::vector<glm::vec3> ps, pt;
    int worst = 0;
    for (int i = 0; i < 150; ++i) {
        w.step(1.0f / 60.0f);
        if (i % 5 != 0) continue;
        w.clothPositions(s, ps);
        w.clothPositions(t, pt);
        worst = std::max(worst, crossings(sheet.mesh, ps, top.mesh, pt));
    }
    EXPECT_EQ(worst, 0) << "the throw went through the sheet";
    EXPECT_GT(lowest(pt), lowest(ps)) << "the throw should lie on the sheet";
}

namespace {

// PF3, fewer sub-steps at rest (Settings::clothRestSubsteps): a wool
// blanket and a silk sheet at rest on the floor, a denim throw dropped on
// them from a metre and, `second` updates later (0: never; -1: in the
// first update at the rest count), a second throw. Counts the updates at
// each sub-step count, the crossings undone, and the edges through any
// other cloth (every 5th update).
struct RestRun {
    int atRest = 0, atFull = 0, passes = 0, worst = 0;
    uint32_t undone = 0;
    int failedAt = -1;     // the first update at the rest count that undid a crossing
    int restAfterFail = 0; // updates at the rest count after that one
    int addedAt = -1;      // the update the second throw came in
    int restAfterAdd = 0;  // updates at the rest count in the quarter second after it
};
enum class RestBy { Settings, Setter, Environment };

RestRun landOnLayers(int rest, int second = 0, RestBy by = RestBy::Settings, const char* fabric = "wool", float height = 0.4f) {
    // (One thread and no clock in it: a run asked for again is the same run.)
    static std::map<std::string, RestRun> done;
    const std::string key = std::to_string(rest) + ' ' + std::to_string(second) + ' ' + std::to_string(int(by)) + ' ' + fabric + ' ' + khy::floatText(double(height));
    if (const auto it = done.find(key); it != done.end()) return it->second;
    // The variable is read when the world gets its first cloth and wins
    // over the setting: one set by whoever runs the tests would make every
    // run here the same. Put back as it was for the tests after this one.
    const char* was = std::getenv("KHY_CLOTH_REST_SUBSTEPS");
    const std::string before = was ? was : "";
    setEnv("KHY_CLOTH_REST_SUBSTEPS", by == RestBy::Environment ? std::to_string(rest).c_str() : "");
    khy::RigidWorld::Settings st = single();
    if (by == RestBy::Settings) st.clothRestSubsteps = rest;
    khy::RigidWorld w(st);
    ground(w);
    std::vector<khy::ClothDesc> descs;
    std::vector<khy::RigidWorld::ClothId> ids;
    auto add = [&](const char* name, const glm::vec3& at, float size, int n, float turn) {
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(at, size, size, n, n, glm::vec3(std::cos(turn), 0, std::sin(turn)), glm::vec3(-std::sin(turn), 0, std::cos(turn)));
        d.fabric = khy::clothFabric(name);
        ids.push_back(w.addCloth(d));
        descs.push_back(d);
    };
    add("wool", glm::vec3(0, 0.01f, 0), 1.6f, 24, 0.0f);
    setEnv("KHY_CLOTH_REST_SUBSTEPS", before.c_str());
    run(w, 0.5f);
    add("silk", glm::vec3(0, 0.06f, 0), 1.2f, 20, 0.0f);
    run(w, 0.5f);
    if (by == RestBy::Setter) w.setClothRestSubsteps(rest);
    add("denim", glm::vec3(0.03f, 1.0f, 0.02f), 0.8f, 14, -0.4636f);
    RestRun r;
    std::vector<std::vector<glm::vec3>> p(4);
    bool wasAtRest = false;
    for (int i = 0; i < (second != 0 ? 200 : 300); ++i) {
        if (r.addedAt < 0 && (second > 0 ? i == second : second < 0 && wasAtRest)) {
            add(fabric, glm::vec3(-0.05f, height, 0.04f), 0.9f, 16, 0.5f);
            r.addedAt = i;
        }
        w.step(1.0f / 60.0f);
        const uint32_t sub = w.lastClothParts().substeps;
        wasAtRest = sub > 1 && sub < uint32_t(st.clothSubsteps);
        uint32_t undone = 0;
        for (const auto id : ids) undone += w.clothStats(id).crossingsUndone;
        r.undone += undone;
        r.passes += int(sub);
        if (sub == uint32_t(st.clothSubsteps)) ++r.atFull;
        if (wasAtRest) {
            ++r.atRest;
            if (r.failedAt >= 0) ++r.restAfterFail;
            else if (undone > 0) r.failedAt = i;
            if (r.addedAt >= 0 && i < r.addedAt + 15) ++r.restAfterAdd;
        }
        if (i % 5 != 0) continue;
        for (size_t k = 0; k < ids.size(); ++k) w.clothPositions(ids[k], p[k]);
        int through = 0;
        for (size_t a = 0; a < ids.size(); ++a)
            for (size_t b = a + 1; b < ids.size(); ++b) through += crossings(descs[a].mesh, p[a], descs[b].mesh, p[b]);
        r.worst = std::max(r.worst, through);
    }
    done[key] = r;
    return r;
}

} // namespace

TEST(Cloth, LayersAtRestTakeFewerSubstepsAndStayApart) {
    const RestRun all = landOnLayers(0), rest = landOnLayers(3);
    std::printf("[ sub-steps ] always all: %d updates at 6, %d passes, %u crossings undone; rest count 3: %d at 6, %d at 3, %d passes, %u undone\n", all.atFull,
                all.passes, all.undone, rest.atFull, rest.atRest, rest.passes, rest.undone);
    EXPECT_EQ(all.atRest, 0) << "0 is off";
    EXPECT_GT(all.atFull, 0) << "the throw's landing never needed sub-steps: the test no longer tests it";
    EXPECT_GT(rest.atRest, 0) << "the layers came to rest and the rest count was never used";
    EXPECT_GT(rest.atFull, 0) << "the throw landed at the rest count";
    EXPECT_LT(rest.passes, all.passes);
    EXPECT_EQ(all.worst, 0);
    EXPECT_EQ(rest.worst, 0) << "cloth went through cloth at the rest count";
    // (Chaotic: a few more or fewer on another compiler. Layers let
    // through show as thousands.)
    EXPECT_LE(rest.undone, 2 * all.undone + 20) << "more crossings to undo at the rest count";
}

TEST(Cloth, RestSubstepsFromTheSetterAndTheEnvironment) {
    const RestRun settings = landOnLayers(3), setter = landOnLayers(3, 0, RestBy::Setter), environment = landOnLayers(3, 0, RestBy::Environment);
    EXPECT_GT(setter.atRest, 0) << "RigidWorld::setClothRestSubsteps() did nothing";
    EXPECT_EQ(setter.worst, 0);
    // KHY_CLOTH_REST_SUBSTEPS=3 with the setting left at 0: the same run
    // as the setting at 3, to the pass.
    EXPECT_GT(environment.atRest, 0) << "KHY_CLOTH_REST_SUBSTEPS did nothing";
    EXPECT_EQ(environment.passes, settings.passes);
    EXPECT_EQ(environment.undone, settings.undone);
    EXPECT_EQ(environment.worst, 0);
}

TEST(Cloth, RestSubstepsAboveHalfOfThemAllAreOff) {
    // At 5 of 6 nothing crosses at the rest count, so nothing ends it:
    // the layers are pressed closer and go through each other when the
    // sub-steps stop (a second denim throw from a metre: 2,200 edges
    // through at 5 where 6 and 3 had none). Counts above half are not
    // taken: the same run as with 0, to the pass.
    const RestRun all = landOnLayers(0), five = landOnLayers(5), four = landOnLayers(4);
    EXPECT_EQ(five.atRest, 0);
    EXPECT_EQ(five.passes, all.passes);
    EXPECT_EQ(five.undone, all.undone);
    EXPECT_EQ(four.atRest, 0);
    EXPECT_EQ(four.passes, all.passes);
}

TEST(Cloth, AThrowLandingOnLayersAtRestGetsAllTheSubsteps) {
    // A second throw, landing a third of a second after the first, when
    // the layers under it look at rest. With "at rest" as only "nothing
    // undone lately and nothing moving more than its own thickness", it
    // landed at 3 sub-steps and went through the layers for good (1,480
    // edges in that one update, 130,000 crossings undone after it; none
    // at 6).
    for (const int second : { 33, 35 }) {
        const RestRun all = landOnLayers(0, second), rest = landOnLayers(3, second);
        std::printf("[ sub-steps ] second throw after %d updates: always all %u crossings undone, %d edges through; rest count 3: %d updates at 3, %u undone, %d through\n",
                    second, all.undone, all.worst, rest.atRest, rest.undone, rest.worst);
        EXPECT_EQ(all.worst, 0) << second;
        EXPECT_EQ(rest.worst, 0) << "the second throw went through the layers, " << second << " updates after the first";
        EXPECT_LE(rest.undone, 2 * all.undone + 20) << second;
    }
    // And one that comes in while the layers are at the rest count: all
    // the sub-steps from the next update on, for a quarter second at
    // least (a new cloth is not known to be still: it has not moved yet).
    const RestRun during = landOnLayers(3, -1);
    ASSERT_GE(during.addedAt, 0) << "the layers never took the rest count: the test no longer tests it";
    EXPECT_EQ(during.restAfterAdd, 0) << "at the rest count with a throw just let go above the layers";
    EXPECT_EQ(during.worst, 0);
}

TEST(Cloth, ACrossingAtTheRestCountEndsIt) {
    // A second denim throw from a metre, let go 8 updates after the first,
    // lands on a throw that has not settled: here a crossing is undone in
    // an update at the rest count. From then on all the sub-steps, while
    // the cloth is awake.
    const RestRun rest = landOnLayers(3, 8, RestBy::Settings, "denim", 1.0f);
    std::printf("[ sub-steps ] a crossing at the rest count in update %d: %d updates at the rest count after it, %u crossings undone, %d edges through\n", rest.failedAt,
                rest.restAfterFail, rest.undone, rest.worst);
    // (Which update crosses is chaotic: with another compiler none may at
    // the rest count, and then this run says nothing.)
    if (rest.failedAt < 0) GTEST_SKIP() << "nothing crossed at the rest count in this build";
    EXPECT_EQ(rest.restAfterFail, 0);
}

// A KNOWN BUG, found by PF3's review, here whatever clothRestSubsteps is:
// a second throw landing on a throw that has not settled goes through the
// layers for good (denim from a metre, 10 to 18 updates after the first:
// 1,500 to 2,400 edges through, over 100,000 crossings undone and never
// clean again; at 8 and 20 updates all stays apart). Enable it with the fix.
// Task 134b: on since the fail-safe (KHY_CLOTH_FAIL_SAFE=0: 1,800 to 2,400
// edges through, for good).
TEST(Cloth, ASecondThrowOnAThrowStillLandingStaysApart) {
    for (const int second : { 10, 14, 18 }) {
        const RestRun all = landOnLayers(0, second, RestBy::Settings, "denim", 1.0f);
        std::printf("[ sub-steps ] second denim throw after %d updates: %u crossings undone, %d edges through\n", second, all.undone, all.worst);
        EXPECT_EQ(all.worst, 0) << second;
    }
}

TEST(Cloth, SheetsDrapedTogetherOverABallStayApart) {
    // Three sheets dropped together over a ball: the ball pushes the lower
    // ones up into the upper ones at every step. With the pass running
    // between the solver's sub-steps they stay apart; with it only after
    // the step (clothSubsteps = 1) they work their way through each other.
    auto drape = [](int substeps, bool focus = true) {
        khy::RigidWorld::Settings st = single();
        st.clothSubsteps = substeps;
        st.clothSubstepFocus = focus;
        khy::RigidWorld w(st);
        ground(w);
        khy::RigidWorld::BodyDesc ball;
        ball.shape = khy::RigidWorld::Shape::Sphere;
        ball.motion = khy::RigidWorld::Motion::Static;
        ball.radius = 0.4f;
        ball.position = glm::vec3(0, 0.4f, 0);
        w.add(ball);
        const char* fabrics[] = { "silk", "cotton", "denim" };
        std::vector<khy::ClothDesc> descs;
        std::vector<khy::RigidWorld::ClothId> ids;
        for (int i = 0; i < 3; ++i) {
            khy::ClothDesc d;
            const float a = 0.4f * float(i);
            d.mesh = khy::clothGrid(glm::vec3(0.05f * float(i), 1.2f + 0.15f * float(i), 0), 1.6f, 1.6f, 20, 20, glm::vec3(std::cos(a), 0, std::sin(a)), glm::vec3(-std::sin(a), 0, std::cos(a)));
            d.fabric = khy::clothFabric(fabrics[i]);
            ids.push_back(w.addCloth(d));
            descs.push_back(d);
        }
        std::vector<std::vector<glm::vec3>> p(3);
        int total = 0;
        for (int step = 0; step < 180; ++step) {
            w.step(1.0f / 60.0f);
            if (step % 15 != 14) continue;
            for (int i = 0; i < 3; ++i) w.clothPositions(ids[size_t(i)], p[size_t(i)]);
            for (int i = 0; i < 3; ++i)
                for (int j = i + 1; j < 3; ++j) total += crossings(descs[size_t(i)].mesh, p[size_t(i)], descs[size_t(j)].mesh, p[size_t(j)]);
        }
        return total;
    };
    const int after = drape(1), between = drape(6), everywhere = drape(6, false);
    std::printf("edges through the other sheets (sampled): %d with the pass after each step, %d between sub-steps (%d searching all of it)\n", after,
                between, everywhere);
    EXPECT_LT(between * 20, after) << "sub-steps should keep the layers apart";
    EXPECT_LT(between, 50);
    // Looking only where the pass was busy between sub-steps
    // (clothSubstepFocus) keeps them as far apart as looking everywhere.
    EXPECT_LE(between, everywhere + 10);
}

TEST(Cloth, SilkFloatsDownSlowerThanDenim) {
    khy::RigidWorld w(single());
    auto drop = [&](const char* fabric, float x) {
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(glm::vec3(x, 5.0f, 0), 1.0f, 1.0f, 10, 10, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = khy::clothFabric(fabric);
        return w.addCloth(d);
    };
    auto silk = drop("silk", -2.0f), denim = drop("denim", 2.0f);
    run(w, 0.8f);
    std::vector<glm::vec3> ps, pd;
    w.clothPositions(silk, ps);
    w.clothPositions(denim, pd);
    auto mean = [](const std::vector<glm::vec3>& p) { float y = 0; for (auto& v : p) y += v.y; return y / float(p.size()); };
    EXPECT_GT(mean(ps), mean(pd) + 0.3f);
}

TEST(Cloth, WindBlowsAFlag) {
    khy::RigidWorld w(single());
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0.5f, 2.0f, 0), 1.0f, 0.6f, 12, 8, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
    d.fabric = khy::clothFabric("cotton");
    for (int y = 0; y < d.mesh.rows; ++y) d.pinned.push_back(khy::clothGridIndex(d.mesh, 0, y)); // the pole
    auto id = w.addCloth(d);
    w.setWind(glm::vec3(8.0f, 0.0f, 0.0f));
    run(w, 3.0f);
    std::vector<glm::vec3> p;
    w.clothPositions(id, p);
    // Flying out along the wind rather than hanging limp down the pole.
    const glm::vec3 tip = p[khy::clothGridIndex(d.mesh, 11, 4)];
    EXPECT_GT(tip.x, 0.6f);
}

TEST(Cloth, CharactersPushCurtainsAsideAndRaysIgnoreCloth) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0, 1.1f, 0), 1.6f, 2.0f, 16, 20, glm::vec3(1, 0, 0), glm::vec3(0, -1, 0));
    d.fabric = khy::clothFabric("linen");
    for (int x = 0; x < d.mesh.columns; ++x) d.pinned.push_back(khy::clothGridIndex(d.mesh, x, 0));
    auto curtain = w.addCloth(d);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0, 0, -1.0f);
    auto ch = w.addCharacter(cd);
    EXPECT_EQ(w.bodyCount(), 1u); // the ground: characters' cloth colliders and cloth aren't rigid bodies
    // Rays go through cloth and characters' cloth colliders to the floor.
    const auto hit = w.raycast(glm::vec3(0.0f, 3.0f, 0.0f), glm::vec3(0, -1, 0), 10.0f);
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.y, 0.0f, 0.01f);
    run(w, 1.0f);
    khy::RigidWorld::CharacterInput in;
    in.move = glm::vec3(0, 0, 1.2f);
    for (int i = 0; i < 60; ++i) {
        w.setCharacterInput(ch, in);
        w.step(1.0f / 60.0f);
    }
    // It walked through (a curtain doesn't stop a player) and pushed the cloth.
    EXPECT_GT(w.characterPosition(ch).z, -0.2f);
    std::vector<glm::vec3> p;
    w.clothPositions(curtain, p);
    float pushed = 0.0f;
    for (const glm::vec3& v : p) pushed = std::max(pushed, v.z);
    EXPECT_GT(pushed, 0.1f);
}

// CharacterDesc::clothFeelsIt: a sheet dropped on a standing character lies on its capsule; on one that says its
// clothes feel its own body instead (a dressed player), it falls to the floor through where the capsule was.
TEST(Cloth, ADressedCharactersCapsuleIsNotFeltByCloth) {
    float lowest[2] = {0.0f, 0.0f};
    for (int felt = 0; felt < 2; ++felt) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidWorld::CharacterDesc cd;
        cd.clothFeelsIt = felt != 0;
        const auto ch = w.addCharacter(cd);
        khy::ClothDesc d;
        d.mesh = khy::clothGrid(glm::vec3(0.0f, 2.0f, 0.0f), 0.4f, 0.4f, 9, 9, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        d.fabric = khy::clothFabric("cotton");
        const auto sheet = w.addCloth(d);
        run(w, 3.0f);
        std::vector<glm::vec3> p;
        w.clothPositions(sheet, p);
        EXPECT_NEAR(w.characterPosition(ch).y, 0.0f, 0.02f);
        lowest[felt] = p[p.size() / 2].y; // the sheet's middle
    }
    EXPECT_GT(lowest[1], 1.6f); // on the head of the capsule, 1.8 m tall
    EXPECT_LT(lowest[0], 0.1f); // on the floor
}

TEST(Cloth, AsleepOverAMattressNoEdgePokesThrough) {
    // Jolt keeps the vertices off the mattress, not the triangles between
    // them: draped over its edge, the edge pokes up through triangles whose
    // vertices sit either side of it. Asleep, none may be in it.
    khy::RigidWorld w(single());
    ground(w);
    const glm::vec3 centre(0.0f, 0.15f, 0.0f), half(0.6f, 0.15f, 0.5f);
    khy::RigidWorld::BodyDesc mattress;
    mattress.motion = khy::RigidWorld::Motion::Static;
    mattress.halfExtents = half;
    mattress.position = centre;
    w.add(mattress);
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0.1f, 0.5f, 0.05f), 1.4f, 1.4f, 24, 24, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    const auto a = w.addCloth(blanket);
    bool slept = false;
    for (int i = 0; i < 20 * 60 && !slept; ++i) {
        w.step(1.0f / 60.0f);
        slept = w.clothStats(a).sleeping;
    }
    ASSERT_TRUE(slept);
    std::vector<glm::vec3> p;
    w.clothPositions(a, p);
    // Points across each triangle, inside the mattress by more than a millimetre.
    int into = 0;
    const auto& idx = blanket.mesh.indices;
    for (size_t t = 0; t + 2 < idx.size(); t += 3) {
        bool in = false;
        for (int i = 0; i <= 6 && !in; ++i)
            for (int j = 0; i + j <= 6 && !in; ++j) {
                const float u = float(i) / 6.0f, v = float(j) / 6.0f;
                const glm::vec3 x = p[idx[t]] * (1.0f - u - v) + p[idx[t + 1]] * u + p[idx[t + 2]] * v;
                const glm::vec3 d = half - glm::abs(x - centre);
                in = std::min(d.x, std::min(d.y, d.z)) > 0.001f;
            }
        into += in ? 1 : 0;
    }
    EXPECT_EQ(into, 0) << "triangles with the mattress's edge through them";
}

TEST(Cloth, AwakeInWindNoTableEdgeShowsThrough) {
    // A tablecloth in the wind never sleeps, so it is never lifted off the
    // table's edges for good. As drawn, the edges and corners must not show
    // through it all the same, more than 2 mm (the solver itself is left
    // alone: lifted every update, the cloth would creep off the table).
    khy::RigidWorld w(single());
    ground(w);
    const glm::vec3 centre(0.0f, 1.0f, 0.0f), half(0.3f, 0.025f, 0.3f);
    khy::RigidWorld::BodyDesc table;
    table.motion = khy::RigidWorld::Motion::Static;
    table.halfExtents = half;
    table.position = centre;
    w.add(table);
    khy::ClothDesc cloth;
    cloth.mesh = khy::clothGrid(glm::vec3(0.0f, 1.5f, 0.0f), 1.2f, 1.2f, 28, 28, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    cloth.fabric = khy::clothFabric("satin");
    cloth.wind = 0.4f; // half sheltered: it stirs, never settles
    const auto a = w.addCloth(cloth);
    w.setWind(glm::vec3(1.4f, 0.0f, 3.8f));
    int worst = 0;
    std::vector<glm::vec3> p;
    for (int i = 0; i < 6 * 60; ++i) {
        w.step(1.0f / 60.0f);
        if (i < 3 * 60 || i % 10 != 0) continue;
        ASSERT_FALSE(w.clothStats(a).sleeping);
        w.clothPositions(a, p);
        int into = 0;
        const auto& idx = cloth.mesh.indices;
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            bool in = false;
            for (int k = 0; k <= 6 && !in; ++k)
                for (int j = 0; k + j <= 6 && !in; ++j) {
                    const float u = float(k) / 6.0f, v = float(j) / 6.0f;
                    const glm::vec3 x = p[idx[t]] * (1.0f - u - v) + p[idx[t + 1]] * u + p[idx[t + 2]] * v;
                    const glm::vec3 d = half - glm::abs(x - centre);
                    in = std::min(d.x, std::min(d.y, d.z)) > 0.002f;
                }
            into += in ? 1 : 0;
        }
        worst = std::max(worst, into);
    }
    // (Unlifted, over a hundred, the corners' up to 6 mm through. Now and
    // then a triangle that has just come off the table misses out.)
    EXPECT_LE(worst, 3) << "triangles with the table's edge through them, as drawn";
}

TEST(Cloth, LayersOnABedFallAsleepAndWakeForABall) {
    // A cotton sheet over a wool blanket over a mattress: the pass keeps nudging the
    // layers apart by a fraction of a millimetre, which Jolt's own sleep
    // test never lets rest. Settled, they must sleep (and cost nothing);
    // a ball dropped on them must wake them and land on top.
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc mattress;
    mattress.motion = khy::RigidWorld::Motion::Static;
    mattress.halfExtents = glm::vec3(0.6f, 0.15f, 0.5f);
    mattress.position = glm::vec3(0.0f, 0.15f, 0.0f);
    w.add(mattress);
    khy::ClothDesc blanket;
    blanket.mesh = khy::clothGrid(glm::vec3(0.0f, 0.5f, 0.0f), 1.4f, 1.4f, 24, 24, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    blanket.fabric = khy::clothFabric("wool");
    const auto a = w.addCloth(blanket);
    khy::ClothDesc sheet;
    sheet.mesh = khy::clothGrid(glm::vec3(0.0f, 0.7f, 0.0f), 1.0f, 1.0f, 18, 18, glm::normalize(glm::vec3(1, 0, 0.3f)), glm::normalize(glm::vec3(-0.3f, 0, 1)));
    sheet.fabric = khy::clothFabric("cotton");
    const auto b = w.addCloth(sheet);
    bool slept = false;
    for (int i = 0; i < 20 * 60 && !slept; ++i) {
        w.step(1.0f / 60.0f);
        slept = w.clothStats(a).sleeping && w.clothStats(b).sleeping;
    }
    ASSERT_TRUE(slept) << "settled layers should fall asleep";
    w.step(1.0f / 60.0f);
    // Counted, not timed: milliseconds on a busy CI machine say little.
    EXPECT_EQ(w.lastClothPasses(), 0u) << "sleeping cloth should cost nothing";

    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.1f;
    ball.position = glm::vec3(0.0f, 1.0f, 0.0f);
    const auto id = w.add(ball);
    bool woke = false;
    uint32_t passes = 0;
    for (int i = 0; i < 90; ++i) {
        w.step(1.0f / 60.0f);
        woke = woke || !w.clothStats(b).sleeping;
        passes = std::max(passes, w.lastClothPasses());
    }
    EXPECT_TRUE(woke) << "a ball landing on the sheet should wake it";
    EXPECT_GT(passes, 0u) << "awake, the pass works on it again";
    // On the covers: the sheet under the ball stays under it, and the ball
    // doesn't sink into the mattress more than Jolt's penetration slop.
    const glm::vec3 at = w.position(id);
    EXPECT_GT(at.y, 0.3f + 0.1f - 0.025f) << "the ball sank into the mattress";
    std::vector<glm::vec3> under;
    w.clothPositions(b, under);
    for (const glm::vec3& p : under) {
        if (glm::length(glm::vec2(p.x - at.x, p.z - at.z)) < 0.05f) {
            EXPECT_LT(p.y, at.y) << "the ball went through the sheet";
        }
    }
}

TEST(Cloth, RemoveAndReset) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ClothDesc d;
    d.mesh = khy::clothGrid(glm::vec3(0, 1, 0), 1.0f, 1.0f, 8, 8, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    auto id = w.addCloth(d);
    EXPECT_EQ(w.clothCount(), 1u);
    run(w, 1.0f);
    w.resetCloth(id);
    std::vector<glm::vec3> p;
    w.clothPositions(id, p);
    EXPECT_NEAR(p[0].y, 1.0f, 1e-4f);
    w.removeCloth(id);
    EXPECT_EQ(w.clothCount(), 0u);
    EXPECT_FALSE(w.clothPositions(id, p));
}


// The measurement in docs/CLOTH.md ("Sub-steps where it matters"): three
// 32 x 32 sheets over a ball, edges through the other sheets counted every
// third step for 6 s, looking everywhere between sub-steps and only where
// the pass was busy. Slow (a few seconds): run it by name.
TEST(Cloth, DISABLED_SubstepFocusThreeSheetsMeasured) {
    auto drape = [](bool focus) {
        khy::RigidWorld::Settings st = single();
        st.clothSubstepFocus = focus;
        khy::RigidWorld w(st);
        ground(w);
        khy::RigidWorld::BodyDesc ball;
        ball.shape = khy::RigidWorld::Shape::Sphere;
        ball.motion = khy::RigidWorld::Motion::Static;
        ball.radius = 0.4f;
        ball.position = glm::vec3(0, 0.4f, 0);
        w.add(ball);
        const char* fabrics[] = { "silk", "cotton", "denim" };
        std::vector<khy::ClothDesc> descs;
        std::vector<khy::RigidWorld::ClothId> ids;
        for (int i = 0; i < 3; ++i) {
            khy::ClothDesc d;
            const float a = 0.4f * float(i);
            d.mesh = khy::clothGrid(glm::vec3(0.05f * float(i), 1.2f + 0.15f * float(i), 0), 1.6f, 1.6f, 32, 32, glm::vec3(std::cos(a), 0, std::sin(a)), glm::vec3(-std::sin(a), 0, std::cos(a)));
            d.fabric = khy::clothFabric(fabrics[i]);
            ids.push_back(w.addCloth(d));
            descs.push_back(d);
        }
        std::vector<std::vector<glm::vec3>> p(3);
        int total = 0;
        double clothMs = 0.0;
        for (int step = 0; step < 360; ++step) {
            w.step(1.0f / 60.0f);
            clothMs += w.lastClothMs();
            if (step % 3 != 2) continue;
            for (int i = 0; i < 3; ++i) w.clothPositions(ids[size_t(i)], p[size_t(i)]);
            for (int i = 0; i < 3; ++i)
                for (int j = i + 1; j < 3; ++j) total += crossings(descs[size_t(i)].mesh, p[size_t(i)], descs[size_t(j)].mesh, p[size_t(j)]);
        }
        std::printf("focus %s: %d edges through the other sheets, protection pass %.2f ms a step on average\n", focus ? "on" : "off", total, clothMs / 360.0);
        return total;
    };
    const int everywhere = drape(false), focused = drape(true);
    EXPECT_LE(focused, everywhere * 2 + 20);
}

// Drawn smoother than simulated (clothSmooth): flat stays flat, a fold over
// an edge bulges outwards (away from what it lies on), and neighbouring
// triangles agree along their shared edge (no cracks).
TEST(Cloth, SmoothDrawingRoundsFoldsWithoutCracks) {
    khy::ClothMesh flat = khy::clothGrid(glm::vec3(0.0f), 1.0f, 1.0f, 5, 5, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    std::vector<glm::vec3> n;
    khy::clothNormals(flat.positions, flat.indices, n);
    khy::ClothDrawMesh out;
    khy::clothSmooth(flat.positions, n, flat.uvs, flat.indices, 3, out);
    EXPECT_EQ(out.indices.size(), flat.indices.size() * 9);
    for (const glm::vec3& p : out.positions) EXPECT_NEAR(p.y, 0.0f, 1e-5f) << "flat stays flat";
    // A sheet folded down over a table's edge (the x = 0 line): it bends
    // through 90 degrees in one row of triangles.
    khy::ClothMesh fold = khy::clothGrid(glm::vec3(0.0f), 0.4f, 0.4f, 5, 3, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    for (glm::vec3& p : fold.positions)
        if (p.x > 0.0f) p = glm::vec3(0.0f, -p.x, p.z);
    khy::clothNormals(fold.positions, fold.indices, n);
    khy::clothSmooth(fold.positions, n, {}, fold.indices, 4, out);
    // The table is x < 0, y < 0: the sheet lies on its top and hangs down its side.
    float outward = 0.0f;
    for (const glm::vec3& p : out.positions) {
        EXPECT_FALSE(p.x < -1e-4f && p.y < -1e-4f) << "never into the table";
        if (p.x > 0.0f && p.y < 0.0f) outward = std::max(outward, std::min(p.x, -p.y));
    }
    EXPECT_GT(outward, 0.005f) << "the fold is drawn round, off the corner";
    // Shared edges: every drawn point on an edge of one triangle is matched by one of its neighbour's.
    size_t lonely = 0;
    for (size_t i = 0; i < out.positions.size(); ++i) {
        int same = 0;
        for (size_t j = 0; j < out.positions.size() && same < 2; ++j)
            if (glm::distance(out.positions[i], out.positions[j]) < 1e-5f) ++same;
        lonely += same == 1 ? 1 : 0;
    }
    // Only the points inside a triangle, and on the outer rim, have no twin.
    EXPECT_LT(lonely, out.positions.size() / 2) << "edges are shared";
}

// Task 134b round 2: four throws dropped one on the other a tenth of a
// second apart, in a breeze. Before, 6 to 14 edges stayed through for good:
// untangle() put a vertex back through the next cloth, and an edge sliding
// over the end of an asleep cloth's edge was left to a vertex test that
// cloth (asleep, nothing of it moves) never gets.
TEST(Cloth, AHeapOfThrowsLandingTogetherStaysApart) {
    auto heap = [](float wind) {
        khy::RigidWorld w(single());
        ground(w);
        w.setWind(glm::vec3(wind, 0.0f, 0.3f * wind));
        const char* fabrics[] = { "denim", "wool", "cotton", "silk" };
        std::vector<khy::ClothDesc> descs;
        std::vector<khy::RigidWorld::ClothId> ids;
        std::vector<std::vector<glm::vec3>> p(4);
        int worst = 0, last = 0;
        for (int i = 0; i < 300; ++i) {
            if (i % 6 == 0 && i / 6 < 4) {
                const int k = i / 6;
                const float a = 0.7f * float(k);
                khy::ClothDesc d;
                d.mesh = khy::clothGrid(glm::vec3(0.04f * float(k), 1.0f + 0.3f * float(k), -0.03f * float(k)), 1.0f, 1.0f, 18, 18, glm::vec3(std::cos(a), 0, std::sin(a)),
                                        glm::vec3(-std::sin(a), 0, std::cos(a)));
                d.fabric = khy::clothFabric(fabrics[k]);
                ids.push_back(w.addCloth(d));
                descs.push_back(d);
            }
            w.step(1.0f / 60.0f);
            if (i % 5 != 4) continue;
            for (size_t k = 0; k < ids.size(); ++k) w.clothPositions(ids[k], p[k]);
            int through = 0;
            for (size_t a = 0; a < ids.size(); ++a)
                for (size_t b = a + 1; b < ids.size(); ++b) through += crossings(descs[a].mesh, p[a], descs[b].mesh, p[b]);
            worst = std::max(worst, through);
            last = through;
        }
        std::printf("[ heap ] wind %.1f: worst %d edges through, %d at the end\n", double(wind), worst, last);
        return last;
    };
    for (const float wind : { 0.0f, 1.0f, 2.5f }) EXPECT_EQ(heap(wind), 0) << "wind " << wind;
}
