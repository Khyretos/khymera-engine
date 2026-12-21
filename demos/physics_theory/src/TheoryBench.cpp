#include "TheoryBench.h"

#include "TheoryShapes.h"

#include "khy/Cloth.h"
#include "khy/DistanceMap.h"
#include "khy/JigglePhysics.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace khy_theory {

namespace {

using Clock = std::chrono::steady_clock;
double msSince(Clock::time_point t0) { return std::chrono::duration<double, std::milli>(Clock::now() - t0).count(); }

// Every value is a double. The attribute lets the compiler check each format against its values.
[[gnu::format(printf, 1, 2)]] std::string text(const char* format, ...) {
    char line[320];
    va_list values;
    va_start(values, format);
    std::vsnprintf(line, sizeof(line), format, values);
    va_end(values);
    return line;
}

khy::RigidWorld::Settings oneCore() {
    khy::RigidWorld::Settings s;
    s.threads = 0; // maxBodies stays the engine's own: the room for contacts is a quarter of it, and a pile needs that room
    return s;
}

void addFloor(khy::RigidWorld& w, float half) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(half, 0.5f, half);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

// 1. A pile: 100 rings, pipes, cups, dumbbells, balls and crates fall into a pen. usual: every thing one wrap (convex
// hull). ours: Shape::Automatic.
struct PileResult {
    double ms = 0.0, worst = 0.0;
    size_t awake = 0;
    double restedAt = -1.0; // s
};
PileResult pile(const std::vector<TheoryShape>& shapes, bool ours) {
    khy::RigidWorld::Settings s = oneCore();
    s.stepsPerFrame = 2;
    s.overlapAllowed = 0.001f;
    s.contactMemory = 0.005f;
    khy::RigidWorld w(s);
    addFloor(w, 1.5f);
    for (int side = 0; side < 4; ++side) { // the pen, as in the demo's Pile scene
        khy::RigidWorld::BodyDesc wall;
        wall.shape = khy::RigidWorld::Shape::Box;
        wall.motion = khy::RigidWorld::Motion::Static;
        const bool alongX = side < 2;
        const float at = (side % 2 ? 1.0f : -1.0f) * 1.55f;
        wall.halfExtents = alongX ? glm::vec3(1.6f, 3.0f, 0.05f) : glm::vec3(0.05f, 3.0f, 1.5f);
        wall.position = alongX ? glm::vec3(0.0f, 3.0f, at) : glm::vec3(at, 3.0f, 0.0f);
        w.add(wall);
    }
    // 100 things in layers of 5 x 5, 0.56 m apart, each turned its own way; nothing starts inside anything else.
    uint32_t rng = 0x1234abcdu;
    const auto random01 = [&rng] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    for (int n = 0; n < 100; ++n) {
        const TheoryShape& shape = shapes[size_t(n) % shapes.size()];
        const int layer = n / 25, cell = n % 25;
        khy::RigidWorld::BodyDesc b;
        b.position = glm::vec3((float(cell % 5) - 2.0f) * 0.56f, 0.5f + float(layer) * 0.56f, (float(cell / 5) - 2.0f) * 0.56f);
        const glm::vec3 axis = glm::normalize(glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) + glm::vec3(1e-3f));
        b.rotation = glm::angleAxis(random01() * 6.28f, axis);
        b.density = 1000.0f;
        b.friction = 0.5f;
        b.restitution = 0.05f;
        if (shape.ballRadius > 0.0f) {
            b.shape = khy::RigidWorld::Shape::Sphere;
            b.radius = shape.ballRadius;
            b.spinLoss = 0.8f;
        } else {
            b.shape = ours ? khy::RigidWorld::Shape::Automatic : khy::RigidWorld::Shape::ConvexHull;
            b.points = shape.points;
            b.indices = shape.indices;
            b.mapPointSpacing = 0.025f;
            b.shareKey = "bench/" + shape.name;
        }
        w.add(b);
    }
    PileResult r;
    const int steps = 1200; // 20 s
    for (int i = 0; i < steps; ++i) {
        const auto t0 = Clock::now();
        w.step(1.0f / 60.0f);
        const double ms = msSince(t0);
        r.ms += ms / double(steps);
        r.worst = std::max(r.worst, ms);
        r.awake = w.activeBodyCount();
        if (r.awake == 0 && r.restedAt < 0.0) r.restedAt = double(i + 1) / 60.0;
        if (r.awake != 0) r.restedAt = -1.0;
    }
    return r;
}

// 2. Five balls dropped into a cup that can move: how many end inside it.
int ballsInCup(const TheoryShape& cup, bool ours) {
    khy::RigidWorld w(oneCore());
    addFloor(w, 5.0f);
    khy::RigidWorld::BodyDesc c;
    c.shape = ours ? khy::RigidWorld::Shape::Automatic : khy::RigidWorld::Shape::ConvexHull;
    c.points = cup.points;
    c.indices = cup.indices;
    c.mapPointSpacing = 0.025f;
    c.density = 8000.0f;
    c.position = glm::vec3(0.0f, 0.181f, 0.0f); // a cup is made round its middle: this stands it on the floor
    w.add(c);
    std::vector<khy::RigidWorld::BodyId> balls;
    for (int i = 0; i < 5; ++i) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.radius = 0.05f;
        b.density = 500.0f;
        b.spinLoss = 0.8f;
        b.position = glm::vec3(0.02f * float(i % 2), 0.7f + 0.25f * float(i), 0.015f * float(i % 3));
        balls.push_back(w.add(b));
    }
    for (int i = 0; i < 360; ++i) w.step(1.0f / 60.0f);
    int inside = 0;
    for (const auto id : balls) {
        const glm::vec3 p = w.position(id);
        if (std::sqrt(p.x * p.x + p.z * p.z) < 0.2f && p.y < 0.36f) ++inside;
    }
    return inside;
}

// 3. A sheet of cloth laid over the cup. kind 0: cloth on the wrap, 1: on the real faces, 2: the cup as a static
// triangle mesh (the usual exact answer, only for things that never move).
struct SheetResult {
    double ms = 0.0, worst = 0.0;
    float middle = 0.0f;
    int inside = 0; // cloth points inside the cup's wall or floor
};
SheetResult sheet(const TheoryShape& cup, const khy::DistanceMap& truth, int kind) {
    khy::RigidWorld::Settings s = oneCore();
    s.mapClothOnFaces = kind != 0;
    khy::RigidWorld w(s);
    addFloor(w, 5.0f);
    khy::RigidWorld::BodyDesc c;
    c.shape = kind == 2 ? khy::RigidWorld::Shape::Mesh : khy::RigidWorld::Shape::DistanceMap;
    c.motion = kind == 2 ? khy::RigidWorld::Motion::Static : khy::RigidWorld::Motion::Dynamic;
    c.points = cup.points;
    c.indices = cup.indices;
    c.density = 8000.0f;
    c.position = glm::vec3(0.0f, 0.2f, 0.0f); // the tub is made round its middle: this stands it on the floor
    khy::ClothDesc d;
    d.mesh = khy::clothGrid({0.0f, 0.50f, 0.0f}, 1.2f, 1.2f, 33, 33, {1, 0, 0}, {0, 0, 1});
    d.fabric = khy::clothFabric("cotton");
    d.protection = khy::ClothProtection::Basic;
    const auto cloth = w.addCloth(d);
    const auto body = w.add(c);
    SheetResult r;
    const int steps = 300;
    for (int i = 0; i < steps; ++i) {
        const auto t0 = Clock::now();
        w.step(1.0f / 60.0f);
        const double ms = msSince(t0);
        r.ms += ms / double(steps);
        r.worst = std::max(r.worst, ms);
    }
    std::vector<glm::vec3> p;
    w.clothPositions(cloth, p);
    r.middle = p.empty() ? 0.0f : p[size_t(33 * 16 + 16)].y;
    const glm::mat4 back = glm::inverse(w.transform(body));
    for (const glm::vec3& v : p) {
        float distance = 0.0f;
        if (truth.sample(glm::vec3(back * glm::vec4(v, 1.0f)), distance) && distance < -0.002f) ++r.inside;
    }
    return r;
}

// 4. A block of jelly dropped on a ring lying on the floor. usual: the jelly knows only the floor.
struct JellyResult {
    double us = 0.0;
    int inside = 0;
};
JellyResult jelly(const TheoryShape& ring, bool ours) {
    std::vector<glm::vec3> lifted = ring.points;
    float low = 1e9f;
    for (const glm::vec3& p : lifted) low = std::min(low, p.y);
    for (glm::vec3& p : lifted) p.y -= low;
    const khy::DistanceMap map = khy::DistanceMap::bake(lifted, ring.indices, 32, 0.08f);
    khy::JellyBody::Params p;
    p.min = glm::vec3(-0.4f, 0.4f, -0.4f);
    p.max = glm::vec3(0.4f, 0.8f, 0.4f);
    p.cells = glm::ivec3(12, 8, 12);
    p.pinBottom = false;
    khy::JellyBody body(p);
    std::vector<khy::JellyBody::Ball> balls;
    std::vector<khy::JellyBody::Solid> solids;
    if (ours) solids.push_back({&map, glm::mat4(1.0f), 0.5f});
    const int frames = 240;
    const auto t0 = Clock::now();
    for (int f = 0; f < frames; ++f) body.step(1.0f / 60.0f, balls, solids);
    JellyResult r;
    r.us = msSince(t0) * 1000.0 / double(frames);
    for (const glm::vec3& x : body.particles()) {
        float d = 0.0f;
        if (map.sample(x, d) && d < 0.0f) ++r.inside;
    }
    return r;
}

} // namespace

std::vector<std::string> runTheoryBench(const std::function<void(const std::string&)>& say) {
    std::vector<std::string> lines;
    const auto out = [&](const std::string& line) {
        lines.push_back(line);
        if (say) say(line);
    };
    out("Kontact benchmark 1: plain processor numbers, one core, no graphics card used. Lower ms is better.");
#if defined(__ANDROID__)
    const char* system = "Android";
#elif defined(_WIN32)
    const char* system = "Windows";
#elif defined(__linux__)
    const char* system = "Linux";
#else
    const char* system = "other";
#endif
    out(std::string("machine: ") + system + text(", %.0f processor threads", double(std::thread::hardware_concurrency())));

    std::vector<TheoryShape> shapes;
    TheoryShape cup, bowl, ring;
    {
        khy::RigidWorld setup(oneCore()); // the hull maker needs a world
        shapes = {makeRing(0.17f, 0.045f), makeTube(0.14f, 0.10f, 0.30f), makeCup(0.15f, 0.12f, 0.26f, 0.03f),
                  makeDumbbell(0.11f, 0.035f, 0.42f), makeBall(0.08f), makeCrate(glm::vec3(0.13f, 0.10f, 0.16f))};
        cup = makeCup(0.25f, 0.215f, 0.36f, 0.035f);
        bowl = makeCup(0.40f, 0.36f, 0.40f, 0.04f);
        ring = makeRing(0.30f, 0.08f);
        for (TheoryShape& s : shapes) measure(s);
    }

    {
        PileResult usual, ours;
        usual.ms = ours.ms = 1e12;
        for (int go = 0; go < 2; ++go) {
            const PileResult a = pile(shapes, false), b = pile(shapes, true);
            if (a.ms < usual.ms) usual = a;
            if (b.ms < ours.ms) ours = b;
        }
        out(text("pile of 100 dented things, ms a step (worst): one wrap each %.3f (%.2f) | ours %.3f (%.2f)", usual.ms, usual.worst, ours.ms, ours.worst));
        out(text("pile of 100, at rest after s (-1: not within 20 s): one wrap each %.1f | ours %.1f", usual.restedAt, ours.restedAt));
    }
    out(text("balls that end inside a cup, of 5: wrap %.0f | ours %.0f", double(ballsInCup(cup, false)), double(ballsInCup(cup, true))));
    {
        const khy::DistanceMap truth = khy::DistanceMap::bake(bowl.points, bowl.indices, 96, 0.1f);
        SheetResult r[3];
        for (int kind = 0; kind < 3; ++kind) {
            r[kind].ms = 1e12;
            for (int go = 0; go < 3; ++go) {
                const SheetResult x = sheet(bowl, truth, kind);
                if (x.ms < r[kind].ms) r[kind] = x;
            }
        }
        out(text("cloth sheet over a tub, ms a step: wrap %.3f | ours %.3f | static triangle mesh %.3f", r[0].ms, r[1].ms, r[2].ms));
        out(text("cloth sheet, worst step ms: wrap %.2f | ours %.2f | static triangle mesh %.2f", r[0].worst, r[1].worst, r[2].worst));
        out(text("cloth sheet, height of its middle in m: wrap %.3f | ours %.3f | mesh %.3f", double(r[0].middle), double(r[1].middle),
                 double(r[2].middle)));
        out(text("cloth sheet, points inside the tub's wall: wrap %.0f | ours %.0f | mesh %.0f", double(r[0].inside), double(r[1].inside), double(r[2].inside)));
    }
    {
        JellyResult usual, ours;
        usual.us = ours.us = 1e12;
        for (int go = 0; go < 3; ++go) {
            const JellyResult a = jelly(ring, false), b = jelly(ring, true);
            if (a.us < usual.us) usual = a;
            if (b.us < ours.us) ours = b;
        }
        out(text("jelly of 1521 particles on a ring, millionths of a second a step: floor only %.0f | ours %.0f", usual.us, ours.us));
        out(text("jelly particles inside the ring: floor only %.0f | ours %.0f", double(usual.inside), double(ours.inside)));
    }
    out("done");
    return lines;
}

} // namespace khy_theory
