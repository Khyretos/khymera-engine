#include "TheoryBench.h"

#include "TheoryShapes.h"

#include "khy/Parse.h"
#include "khy/Cloth.h"
#include "khy/DistanceMap.h"
#include "khy/Hair.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

// The raid: Kees's question in game terms. Eight players in a pillared hall fight 64 enemies for 20 s. Every player
// wears a shirt (1,440 points) and long hair (160 guide strands); pots, hoops, pipes and crates stand about and are
// knocked over, and every hit throws rubble. The same fight four ways (research/contact-theory.md, section 49):
//   bare      no shirts and no hair: what the fighters, the props and the rubble cost on their own
//   usual     shirts and hair on a ball and four capsules a player, every prop one wrap
//   Kontact   shirts and hair on the body's real faces, every prop its real faces (Shape::Automatic)
//   + rest    Kontact with Settings::stillPartsRest
// KHY_RAID_WAY=0..3 runs one of them only.
// Walking bodies are capsules every way: a fighter touches the floor and the fighter next to it, nothing finer.
namespace khy_theory {

namespace {

using Clock = std::chrono::steady_clock;

// (from the axis, height) from the top of the head to the hips, round the head's centre: the figure of the tests
// DistanceMap.AShirtOnTheRealFacesOfABody and of the cloth demo's Faces scene.
const std::vector<glm::vec2>& profile() {
    static const std::vector<glm::vec2> p = [] {
        std::vector<glm::vec2> out;
        for (int i = 1; i <= 20; ++i) {
            const float a = glm::radians(150.0f * float(i) / 20.0f);
            out.push_back({0.1f * std::sin(a), 0.1f * std::cos(a)});
        }
        for (int i = 1; i <= 4; ++i) out.push_back({0.05f, -0.0866f - 0.02f * float(i)});
        for (int i = 1; i <= 8; ++i) {
            const float a = glm::radians(90.0f * float(i) / 8.0f);
            out.push_back({0.05f + 0.15f * std::sin(a), -0.1666f - 0.06f * (1.0f - std::cos(a))});
        }
        for (const glm::vec2& q : {glm::vec2{0.2f, -0.30f}, {0.19f, -0.40f}, {0.165f, -0.50f}, {0.15f, -0.58f}, {0.16f, -0.66f}, {0.185f, -0.74f}, {0.185f, -0.80f}})
            out.push_back(q);
        return out;
    }();
    return p;
}
float radiusAt(float y) {
    const std::vector<glm::vec2>& p = profile();
    for (size_t i = 0; i + 1 < p.size(); ++i)
        if (y <= p[i].y && y >= p[i + 1].y) return glm::mix(p[i].x, p[i + 1].x, (p[i].y - y) / std::max(1e-6f, p[i].y - p[i + 1].y));
    return y > p.front().y ? p.front().x : p.back().x;
}
float depthAt(float y) { return y < -0.1666f ? glm::mix(1.0f, 0.55f, std::min(1.0f, (-0.1666f - y) / 0.03f)) : 1.0f; }

void bodyModel(std::vector<glm::vec3>& points, std::vector<uint32_t>& indices, int around = 48) {
    const std::vector<glm::vec2>& p = profile();
    const int n = int(p.size());
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const float a = glm::two_pi<float>() * float(i) / float(around);
            glm::vec3 v{p[size_t(j)].x * std::sin(a), p[size_t(j)].y, p[size_t(j)].x * depthAt(p[size_t(j)].y) * std::cos(a)};
            const auto bump = [&v](const glm::vec3& at, float width, const glm::vec3& push) {
                const glm::vec3 d = v - at;
                v += push * std::exp(-glm::dot(d, d) / (width * width));
            };
            bump({0.0f, -0.01f, 0.1f}, 0.022f, {0.0f, 0.0f, 0.03f});    // nose
            bump({0.0f, -0.075f, 0.07f}, 0.03f, {0.0f, -0.01f, 0.025f}); // chin
            bump({0.1f, 0.0f, 0.0f}, 0.025f, {0.025f, 0.0f, 0.0f});      // ears
            bump({-0.1f, 0.0f, 0.0f}, 0.025f, {-0.025f, 0.0f, 0.0f});
            points.push_back(v);
        }
    const uint32_t top = uint32_t(points.size());
    points.push_back({0.0f, 0.1f, 0.0f});
    const uint32_t bottom = uint32_t(points.size());
    points.push_back({0.0f, p.back().y, 0.0f});
    for (int i = 0; i < around; ++i) {
        const uint32_t a = uint32_t(i * n), b = uint32_t(((i + 1) % around) * n);
        for (uint32_t x : {top, a, b}) indices.push_back(x);
        for (int j = 0; j + 1 < n; ++j)
            for (uint32_t x : {a + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j), b + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j) + 1}) indices.push_back(x);
        for (uint32_t x : {a + uint32_t(n - 1), bottom, b + uint32_t(n - 1)}) indices.push_back(x);
    }
}

khy::ClothMesh shirtMesh(const glm::vec3& centre, int around, int rows) {
    khy::ClothMesh m;
    for (int j = 0; j < rows; ++j) {
        const float y = glm::mix(-0.13f, -0.72f, float(j) / float(rows - 1));
        const float r = radiusAt(y) + 0.02f;
        for (int i = 0; i < around; ++i) {
            const float a = glm::two_pi<float>() * float(i) / float(around);
            m.positions.push_back(centre + glm::vec3(r * std::sin(a), y, (r * depthAt(y) + 0.008f) * std::cos(a)));
        }
    }
    for (int j = 0; j + 1 < rows; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : {a, c, b, b, c, d}) m.indices.push_back(x);
        }
    return m;
}

constexpr float kHeadAboveFeet = 1.62f, kHipsAboveFeet = 0.85f;
constexpr int kPlayers = 8, kEnemies = 64, kProps = 32, kSteps = 1200;

struct RaidResult {
    double ms = 0.0, worst = 0.0, p99 = 0.0;
    int inside = 0;          // most shirt and hair points inside a player's real body in one frame, summed over the players
    int eachWorst = 0;       // each player's own most in one frame, added up (cloth_demo's raid sign "most so far")
    size_t clothPoints = 0;  // all the players' shirt and hair points
    float lowestCollar = 0.0f; // the lowest any shirt's top got above its player's feet (a shirt on the floor shows here)
    size_t bodies = 0;
    uint64_t solidHash = 0, softHash = 0; // every fighter, prop and stone at the end, to the bit; every shirt and hair point
};

// way 0: bare, 1: usual, 2: Kontact, 3: Kontact with early rest.
RaidResult raid(int way, const std::vector<glm::vec3>& model, const std::vector<uint32_t>& faces, const khy::DistanceMap& truth,
                const std::vector<TheoryShape>& props) {
    khy::RigidWorld::Settings s; // the engine's own: all cores, as a game runs it
    s.stillPartsRest = way == 3;
    khy::RigidWorld w(s);
    {
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        for (int i = 0; i < 12; ++i) { // pillars in a ring
            const float a = glm::two_pi<float>() * float(i) / 12.0f;
            g.halfExtents = glm::vec3(0.4f, 3.0f, 0.4f);
            g.position = glm::vec3(9.0f * std::cos(a), 3.0f, 9.0f * std::sin(a));
            w.add(g);
        }
    }
    uint32_t rng = 0x51f15eedu;
    if (const char* seed = std::getenv("KHY_RAID_SEED")) rng ^= uint32_t(std::strtoul(seed, nullptr, 10)) * 0x9e3779b9u; // another fight, same rules
    const auto random01 = [&rng] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    // Props between the pillars and the fight.
    std::vector<khy::RigidWorld::BodyId> propBodies;
    for (int i = 0; i < kProps; ++i) {
        const TheoryShape& shape = props[size_t(i) % props.size()];
        const float a = glm::two_pi<float>() * float(i) / float(kProps) + 0.1f;
        khy::RigidWorld::BodyDesc b;
        b.shape = way >= 2 ? khy::RigidWorld::Shape::Automatic : khy::RigidWorld::Shape::ConvexHull;
        b.points = shape.points;
        b.indices = shape.indices;
        b.mapPointSpacing = 0.025f;
        b.shareKey = "raid/" + shape.name;
        b.density = 900.0f;
        b.friction = 0.5f;
        b.position = glm::vec3((5.5f + 1.5f * float(i % 2)) * std::cos(a), 0.4f, (5.5f + 1.5f * float(i % 2)) * std::sin(a));
        propBodies.push_back(w.add(b));
    }
    struct Fighter {
        khy::RigidWorld::CharacterId id{};
        float angle = 0.0f, ring = 0.0f, speed = 0.0f;
    };
    std::vector<Fighter> fighters;
    for (int i = 0; i < kPlayers + kEnemies; ++i) {
        const bool player = i < kPlayers;
        Fighter f;
        f.angle = glm::two_pi<float>() * (player ? float(i) / float(kPlayers) : random01());
        f.ring = player ? 2.2f : 3.6f + 1.4f * random01();
        f.speed = player ? 0.5f : (random01() < 0.5f ? -0.35f : 0.35f) * (0.6f + random01()); // rad/s round the fight
        khy::RigidWorld::CharacterDesc c;
        c.position = glm::vec3(f.ring * std::cos(f.angle), 0.0f, f.ring * std::sin(f.angle));
        c.solidToCharacters = true;
        c.clothFeelsIt = !player; // a player's shirt and hair feel its body, not the capsule round it (which squeezes a shirt off)
        f.id = w.addCharacter(c);
        fighters.push_back(f);
    }
    struct Part {
        khy::RigidWorld::BodyId body{};
        glm::vec3 at{0.0f}; // from the head's centre
        glm::quat turn{1, 0, 0, 0};
    };
    struct Dress {
        std::vector<Part> parts;
        khy::RigidWorld::ClothId shirt{};
        khy::RigidWorld::HairId hair{};
        std::vector<char> counted;
        int perGuide = 0;
        glm::vec3 start{0.0f}; // the head's centre when it was dressed
    };
    std::vector<Dress> dressed;
    if (way > 0)
        for (int i = 0; i < kPlayers; ++i) {
            Dress d;
            const glm::vec3 centre = w.characterPosition(fighters[size_t(i)].id) + glm::vec3(0.0f, kHeadAboveFeet, 0.0f);
            d.start = centre;
            const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
                b.motion = khy::RigidWorld::Motion::Kinematic;
                b.clothOnly = true;
                b.position = centre + at;
                b.rotation = turn;
                d.parts.push_back({w.add(b), at, turn});
            };
            const glm::quat upright(1, 0, 0, 0);
            if (way >= 2) {
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::DistanceMap;
                b.points = model;
                b.indices = faces;
                b.mapCells = 64;
                b.shareKey = "raid/body";
                add(b, glm::vec3(0.0f), upright);
            } else {
                const auto capsule = [&](float radius, float half, const glm::vec3& at, const glm::quat& turn) {
                    khy::RigidWorld::BodyDesc b;
                    b.shape = khy::RigidWorld::Shape::Capsule;
                    b.radius = radius;
                    b.halfHeight = half;
                    add(b, at, turn);
                };
                khy::RigidWorld::BodyDesc head;
                head.shape = khy::RigidWorld::Shape::Sphere;
                head.radius = 0.1f;
                add(head, glm::vec3(0.0f), upright);
                capsule(0.05f, 0.05f, {0.0f, -0.125f, 0.0f}, upright);
                capsule(0.07f, 0.13f, {0.0f, -0.24f, 0.0f}, glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1)));
                capsule(0.1f, 0.2f, {0.08f, -0.52f, 0.0f}, upright);
                capsule(0.1f, 0.2f, {-0.08f, -0.52f, 0.0f}, upright);
            }
            khy::ClothDesc c;
            c.mesh = shirtMesh(centre, 48, 30);
            c.fabric = khy::clothFabric("cotton");
            c.fabric.iterations = 10; // a garment that carries its own weight stretches off the shoulders at the fabric's 6
            c.protection = khy::ClothProtection::Basic;
            // Sewn to the body at the collar, as a game dresses a character: a loose tube is thrown off the first time
            // its fighter is shoved or steps onto rubble (it was, in every way, within 12 s).
            for (uint32_t k = 0; k < 48; ++k) c.pinned.push_back(k);
            d.shirt = w.addCloth(c);
            khy::HairDesc h;
            h.style = khy::hairStyle("long");
            khy::hairScalp(h, centre, 0.1f, 160);
            d.perGuide = khy::hairStrandVertices(h.style);
            d.counted.assign(h.roots.size(), 1);
            for (size_t g = 0; g < h.roots.size(); ++g) {
                float distance = 0.0f;
                if (truth.sample(h.roots[g] - centre, distance) && distance < -0.002f) d.counted[g] = 0;
            }
            d.hair = w.addHair(h);
            dressed.push_back(std::move(d));
        }
    struct Rubble {
        khy::RigidWorld::BodyId body{};
        int born = 0;
    };
    std::vector<Rubble> rubble;
    RaidResult r;
    r.lowestCollar = 1e9f;
    std::vector<double> times;
    times.reserve(size_t(kSteps));
    std::vector<glm::vec3> p;
    std::vector<int> playerWorst; // each player's own most points inside in one frame
    const float dt = 1.0f / 60.0f;
    for (int step = 0; step < kSteps; ++step) {
        const float t = float(step) * dt;
        // Everyone circles the fight; the enemies press in and fall back.
        for (size_t i = 0; i < fighters.size(); ++i) {
            Fighter& f = fighters[i];
            f.angle += f.speed * dt;
            const float ring = f.ring + (i >= size_t(kPlayers) ? 0.6f * std::sin(t * 0.9f + float(i)) : 0.0f);
            const glm::vec3 want(ring * std::cos(f.angle), 0.0f, ring * std::sin(f.angle));
            const glm::vec3 at = w.characterPosition(f.id);
            khy::RigidWorld::CharacterInput in;
            in.move = glm::vec3(want.x - at.x, 0.0f, want.z - at.z) * 4.0f;
            const float speed = glm::length(in.move);
            if (speed > 3.0f) in.move *= 3.0f / speed;
            w.setCharacterInput(f.id, in);
        }
        // A player's body follows its feet, turned to face out and twisting with each swing.
        std::vector<glm::mat4> placed(dressed.size(), glm::mat4(1.0f));
        for (size_t i = 0; i < dressed.size(); ++i) {
            const glm::vec3 feet = w.characterPosition(fighters[i].id);
            const float ease = std::min(1.0f, t * 0.5f); // dressed standing upright: the swings come in over the first two seconds
            const glm::quat q = glm::angleAxis(0.7f * ease * std::sin(t * 3.0f + float(i)), glm::vec3(0, 1, 0)) * glm::angleAxis(0.25f * ease * std::sin(t * 2.1f + float(i)), glm::vec3(1, 0, 0));
            const glm::vec3 hips = feet + glm::vec3(0.0f, kHipsAboveFeet, 0.0f);
            // model space (round the head's centre) to the world: stand it on the feet, then twist about the hips
            const glm::mat4 m = glm::translate(glm::mat4(1.0f), hips) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, kHeadAboveFeet - kHipsAboveFeet, 0.0f));
            placed[i] = m;
            for (const Part& part : dressed[i].parts) w.moveKinematic(part.body, glm::vec3(m * glm::vec4(part.at, 1.0f)), q * part.turn, dt);
            w.setHairJoint(dressed[i].hair, m * glm::translate(glm::mat4(1.0f), -dressed[i].start));
            w.setClothJoints(dressed[i].shirt, {m * glm::translate(glm::mat4(1.0f), -dressed[i].start)});
        }
        // Every third of a second a blow lands: a prop is knocked away and a dozen pieces of rubble fly.
        if (step % 20 == 10) {
            const size_t which = size_t(step / 20) % propBodies.size();
            const glm::vec3 at = w.position(propBodies[which]);
            w.addImpulse(propBodies[which], glm::vec3(random01() - 0.5f, 0.6f, random01() - 0.5f) * 60.0f, at + glm::vec3(0.0f, 0.1f, 0.0f));
            const float a = glm::two_pi<float>() * random01();
            const glm::vec3 hit(3.0f * std::cos(a), 1.2f, 3.0f * std::sin(a));
            for (int k = 0; k < 12; ++k) {
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::Box;
                b.halfExtents = glm::vec3(0.04f + 0.06f * random01(), 0.03f + 0.04f * random01(), 0.04f + 0.06f * random01());
                b.position = hit + glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) * 0.4f;
                b.velocity = glm::vec3(random01() - 0.5f, random01(), random01() - 0.5f) * 5.0f;
                b.density = 2200.0f;
                rubble.push_back({w.add(b), step});
            }
        }
        while (rubble.size() > 240) { // the oldest rubble is swept away, as a game does
            w.remove(rubble.front().body);
            rubble.erase(rubble.begin());
        }
        const auto t0 = Clock::now();
        w.step(dt);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        if (step >= 60) times.push_back(ms); // the first second everything falls into place
        if (step < 60) continue;
        int inside = 0;
        size_t points = 0;
        playerWorst.resize(dressed.size(), 0);
        for (size_t i = 0; i < dressed.size(); ++i) {
            const int before = inside;
            const glm::mat4 back = glm::inverse(placed[i]);
            const auto check = [&](const glm::vec3& v) {
                float distance = 0.0f;
                if (truth.sample(glm::vec3(back * glm::vec4(v, 1.0f)), distance) && distance < -0.001f) ++inside;
            };
            if (w.clothPositions(dressed[i].shirt, p)) {
                points += p.size();
                float top = -1e9f;
                for (const glm::vec3& v : p) {
                    check(v);
                    top = std::max(top, v.y);
                }
                r.lowestCollar = std::min(r.lowestCollar, top - w.characterPosition(fighters[i].id).y);
            }
            if (w.hairPositions(dressed[i].hair, p)) {
                points += p.size();
                for (size_t k = 0; k < p.size(); ++k) {
                    const size_t guide = k / size_t(dressed[i].perGuide);
                    if (guide >= dressed[i].counted.size() || !dressed[i].counted[guide] || k % size_t(dressed[i].perGuide) < 2) continue;
                    check(p[k]);
                }
            }
            playerWorst[i] = std::max(playerWorst[i], inside - before);
        }
        r.inside = std::max(r.inside, inside);
        r.clothPoints = points;
    }
    for (int worst : playerWorst) r.eachWorst += worst;
    std::sort(times.begin(), times.end());
    for (double ms : times) r.ms += ms / double(times.size());
    r.worst = times.back();
    r.p99 = times[size_t(double(times.size()) * 0.99)];
    // The end of the fight to the bit: two machines that agree on this need only send each other what the players did.
    const auto mix = [](uint64_t& h, const glm::vec3& v) {
        for (int k = 0; k < 3; ++k) {
            uint32_t bits = 0;
            std::memcpy(&bits, &v[k], sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
    };
    r.solidHash = r.softHash = 1469598103934665603ull;
    for (const Fighter& f : fighters) mix(r.solidHash, w.characterPosition(f.id));
    for (const khy::RigidWorld::BodyId b : propBodies) mix(r.solidHash, w.position(b));
    for (const Rubble& b : rubble) mix(r.solidHash, w.position(b.body));
    for (const Dress& d : dressed) {
        if (w.clothPositions(d.shirt, p))
            for (const glm::vec3& v : p) mix(r.softHash, v);
        if (w.hairPositions(d.hair, p))
            for (const glm::vec3& v : p) mix(r.softHash, v);
    }
    r.bodies = w.bodyCount();
    return r;
}

} // namespace

std::vector<std::string> runRaidBench(const std::function<void(const std::string&)>& say) {
    std::vector<std::string> lines;
    const auto out = [&](const std::string& line) {
        lines.push_back(line);
        if (say) say(line);
    };
    char line[400];
    std::snprintf(line, sizeof(line), "Kontact raid: %d players in shirts and long hair, %d enemies, %d props, rubble from a blow every third of a second, 20 s. "
                                      "Physics only, all cores (%u threads). Lower ms is better; a 60 fps frame has 16.7 ms for everything.",
                  kPlayers, kEnemies, kProps, std::thread::hardware_concurrency());
    out(line);
    std::vector<glm::vec3> model;
    std::vector<uint32_t> faces;
    bodyModel(model, faces);
    const khy::DistanceMap truth = khy::DistanceMap::bake(model, faces, 96);
    std::vector<TheoryShape> props;
    {
        khy::RigidWorld setup;
        props = {makeCup(0.25f, 0.215f, 0.36f, 0.035f), makeRing(0.30f, 0.06f), makeTube(0.2f, 0.16f, 0.5f), makeCrate(glm::vec3(0.25f, 0.2f, 0.25f))};
        props[0].name = "pot";
        props[1].name = "hoop";
        props[2].name = "pipe";
        props[3].name = "crate";
    }
    const char* names[] = {"bare (no shirts, no hair)", "usual (capsules, wraps)", "Kontact (real faces)", "Kontact + early rest"};
    for (int way = 0; way < 4; ++way) {
        if (const char* only = std::getenv("KHY_RAID_WAY"); only && khy::toInt(only) != way) continue;
        RaidResult best, first;
        best.ms = 1e12;
        bool twice = false;
        for (int go = 0; go < 2; ++go) {
            const RaidResult r = raid(way, model, faces, truth, props);
            if (std::getenv("KHY_RAID_ONCE")) { best = r; break; }
            if (go == 0) first = r;
            else twice = true;
            if (r.ms < best.ms) best = r;
            if (go == 1) { best.solidHash = r.solidHash; best.softHash = r.softHash; }
        }
        std::snprintf(line, sizeof(line), "%-26s ms a step %.2f | 99 of 100 steps under %.2f | worst %.2f | shirt and hair points inside a body, most at once %d of %zu, each player's most added %d | lowest collar above the feet %.2f m | bodies %zu",
                      names[way], best.ms, best.p99, best.worst, best.inside, best.clothPoints, best.eachWorst, way == 0 ? 0.0 : double(best.lowestCollar), best.bodies);
        out(line);
        if (twice) {
            // The two numbers name the end of the fight: the same numbers on another machine mean the same fight there.
            std::snprintf(line, sizeof(line), "%-26s the same fight twice ends the same to the bit: fighters, props and stones %s (%016llx) | shirts and hair %s (%016llx)", names[way],
                          first.solidHash == best.solidHash ? "yes" : "NO", static_cast<unsigned long long>(best.solidHash), way == 0 ? "-" : first.softHash == best.softHash ? "yes" : "NO",
                          static_cast<unsigned long long>(way == 0 ? 0 : best.softHash));
            out(line);
        }
    }
    // What a blow costs to judge: the same 20,000 strikes at one body as hit boxes and at its real faces.
    for (int exact = 0; exact < 2; ++exact) {
        khy::RigidWorld w;
        const glm::vec3 centre(0.0f, 1.62f, 0.0f);
        const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
            b.motion = khy::RigidWorld::Motion::Static;
            b.position = centre + at;
            b.rotation = turn;
            w.add(b);
        };
        const glm::quat upright(1, 0, 0, 0);
        if (exact) {
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::DistanceMap;
            b.points = model;
            b.indices = faces;
            b.mapCells = 64;
            add(b, glm::vec3(0.0f), upright);
        } else {
            const auto capsule = [&](float radius, float half, const glm::vec3& at, const glm::quat& turn) {
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::Capsule;
                b.radius = radius;
                b.halfHeight = half;
                add(b, at, turn);
            };
            khy::RigidWorld::BodyDesc head;
            head.shape = khy::RigidWorld::Shape::Sphere;
            head.radius = 0.1f;
            add(head, glm::vec3(0.0f), upright);
            capsule(0.05f, 0.05f, {0.0f, -0.125f, 0.0f}, upright);
            capsule(0.07f, 0.13f, {0.0f, -0.24f, 0.0f}, glm::angleAxis(glm::half_pi<float>(), glm::vec3(0, 0, 1)));
            capsule(0.1f, 0.2f, {0.08f, -0.52f, 0.0f}, upright);
            capsule(0.1f, 0.2f, {-0.08f, -0.52f, 0.0f}, upright);
        }
        w.step(1.0f / 60.0f);
        uint32_t rng = 0x0badf00du;
        const auto random01 = [&rng] {
            rng = rng * 1664525u + 1013904223u;
            return float(rng >> 8) / float(1u << 24);
        };
        const int strikes = 20000;
        int landed = 0;
        const auto t0 = Clock::now();
        for (int i = 0; i < strikes; ++i) {
            const float a = glm::two_pi<float>() * random01();
            const glm::vec3 from = centre + glm::vec3(1.2f * std::cos(a), -0.8f * random01() + 0.1f, 1.2f * std::sin(a));
            const glm::vec3 to = centre + glm::vec3(0.3f * (random01() - 0.5f), -0.8f * random01() + 0.1f, 0.3f * (random01() - 0.5f));
            if (w.raycast(from, glm::normalize(to - from), 2.5f).hit) ++landed;
        }
        const double micros = std::chrono::duration<double, std::micro>(Clock::now() - t0).count() / double(strikes);
        std::snprintf(line, sizeof(line), "a strike judged on %-22s %.2f millionths of a second each (%d of %d landed)", exact ? "the body's real faces" : "hit boxes", micros, landed, strikes);
        out(line);
    }
    out("done");
    return lines;
}

} // namespace khy_theory
