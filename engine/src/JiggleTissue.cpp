// Soft parts bouncing with the body (G262 r2): springs per axis, and a Jolt soft body to compare (khy/JiggleTissue.h).
// The FEMFX one is in backends/femfx/FemfxTissue.cpp.
#include "khy/JiggleTissue.h"

#include "khy/Cloth.h"
#include "khy/JigglePhysics.h"
#include "khy/Profiler.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

constexpr float kTwoPi = 6.28318531f;
constexpr float kTeleport = 1.5f;     // m a part's middle may move in one frame before it is reset instead
constexpr float kHardTravel = 1.6f;   // the spring is stopped at this x travel (what is drawn eases into 1 x travel)

// What is drawn of a spring stretched `x`: eases into `travel`, never stops on it (tanh: slope 1 at rest).
float eased(float x, float travel) { return travel > 0.0f ? travel * std::tanh(x / travel) : 0.0f; }

glm::vec3 eased(const glm::vec3& x, const glm::vec3& travel) {
    return { eased(x.x, travel.x), eased(x.y, travel.y), eased(x.z, travel.z) };
}

// ------------------------------------------------------------------ springs

// A damped spring per axis of each part's frame, driven by how the part's middle speeds up and slows down: in the
// part's frame the body's acceleration is a push the other way (a body that stops dead throws the breasts forward;
// one in the air lets them float up, landing throws them down). Semi-implicit Euler at 120 Hz: stable to far beyond
// any bounce a body has (omega h < 2), the same at every frame rate, the drawn offset blended between steps.
class SpringTissue final : public TissueSolver {
public:
    explicit SpringTissue(const std::vector<TissueZone>& zones) : m_zones(zones), m_state(zones.size()), m_clock(120.0f, 8) {}
    TissueKind kind() const override { return TissueKind::Springs; }
    size_t points() const override { return m_zones.size(); }
    void reset() override { m_initialized = false; }
    void retune(const std::vector<TissueZone>& zones) override {
        if (zones.size() != m_zones.size()) {
            m_state.assign(zones.size(), State{});
            m_initialized = false;
        }
        m_zones = zones;
    }

    void update(const std::vector<glm::mat4>& frames, const std::vector<JiggleCollider>& colliders, float dt,
                std::vector<glm::vec3>& offsets) override {
        const Stopwatch sw;
        const size_t n = std::min(frames.size(), m_zones.size());
        offsets.assign(n, glm::vec3(0.0f));
        for (size_t i = 0; i < n; ++i) {
            State& s = m_state[i];
            s.to = glm::vec3(frames[i][3]);
            s.axes = glm::mat3(frames[i]);
            if (!m_initialized || glm::length(s.to - s.from) > kTeleport) {
                const glm::vec3 at = s.to;
                const glm::mat3 axes = s.axes;
                s = State{};
                s.from = s.to = at;
                s.axes = axes;
            }
        }
        m_initialized = true;
        const int steps = m_clock.advance(dt);
        const float h = m_clock.step();
        for (int k = 0; k < steps; ++k) {
            const float t0 = static_cast<float>(k) / static_cast<float>(steps), t1 = static_cast<float>(k + 1) / static_cast<float>(steps);
            for (size_t i = 0; i < n; ++i) {
                State& s = m_state[i];
                const TissueZone& z = m_zones[i];
                const TissueSpring& sp = z.spring;
                const glm::vec3 a0 = glm::mix(s.from, s.to, t0), a1 = glm::mix(s.from, s.to, t1);
                const glm::vec3 vel = (a1 - a0) / h;
                // The middle's change of speed, as a push the other way in the part's frame.
                if (s.primed) s.v -= glm::transpose(s.axes) * (vel - s.vel);
                s.vel = vel;
                s.primed = true;
                for (int j = 0; j < 3; ++j) {
                    const float w = kTwoPi * std::max(sp.hz[j], 0.1f);
                    const float zeta = std::clamp(sp.damping[j], 0.0f, 2.0f);
                    s.v[j] += h * (-w * w * s.x[j] - 2.0f * zeta * w * s.v[j]);
                    s.x[j] += h * s.v[j];
                    const float most = kHardTravel * std::max(sp.travel[j], 0.0f);
                    if (std::abs(s.x[j]) > most) {
                        s.x[j] = std::copysign(most, s.x[j]);
                        if (s.v[j] * s.x[j] > 0.0f) s.v[j] = 0.0f;
                    }
                }
                // Contact: a collider reaching `depth` into the part where the animation puts it moves the part away
                // by `give` of that depth (the rest is a dent in the skin, JiggleSkin), and the part stops moving into it.
                for (const JiggleCollider& c : colliders) {
                    glm::mat4 frame(s.axes);
                    frame[3] = glm::vec4(a1, 1.0f);
                    glm::vec3 way(0.0f);
                    const float depth = tissueContact(frame, a1, z.half, c, nullptr, &way);
                    if (depth <= 0.0f) continue;
                    const glm::vec3 wayLocal = glm::transpose(s.axes) * way;
                    const float want = depth * std::clamp(z.give, 0.0f, 1.0f), now = -glm::dot(eased(s.x, sp.travel), wayLocal);
                    if (now < want) s.x -= wayLocal * (want - now);
                    const float into = glm::dot(s.v, wayLocal);
                    if (into > 0.0f) s.v -= wayLocal * into;
                }
                s.drawnBefore = s.drawn;
                s.drawn = s.axes * eased(s.x, sp.travel) * std::clamp(sp.blend, 0.0f, 1.0f);
            }
        }
        const float a = m_clock.alpha();
        for (size_t i = 0; i < n; ++i) {
            State& s = m_state[i];
            if (steps > 0) s.from = s.to;
            offsets[i] = glm::mix(s.drawnBefore, s.drawn, a);
        }
        m_lastMs = sw.ms();
    }

private:
    struct State {
        glm::vec3 from{ 0.0f }, to{ 0.0f }; // the middle at the last step run and now (world)
        glm::mat3 axes{ 1.0f };             // the frame now (world)
        glm::vec3 vel{ 0.0f };              // the middle's speed at the last step (world)
        bool primed = false;
        glm::vec3 x{ 0.0f }, v{ 0.0f };     // the spring per axis (frame)
        glm::vec3 drawnBefore{ 0.0f }, drawn{ 0.0f }; // world offset at the last two steps
    };
    std::vector<TissueZone> m_zones;
    std::vector<State> m_state;
    JiggleClock m_clock;
    bool m_initialized = false;
};

// ------------------------------------------------------------------ Jolt soft body

// Each part a closed bag (khy::clothPillow rounded into a dome, filled: Jolt's pressure soft body), its back held on
// the body (pinned, following the frame through RigidWorld::setClothJoints), in a physics world of its own with no
// gravity (the body's shape already hangs as it does at rest: what moves it is the body speeding up and slowing
// down, as for the springs). Its middle = the mean of its free vertices. A collider is a kinematic capsule there.
// Bounce from the parameters: fill pressure and edge softness scaled by (hz / 2.6)^2 [theory: the bench and the
// film measure what bounce it really gives].
class JoltTissue final : public TissueSolver {
public:
    explicit JoltTissue(const std::vector<TissueZone>& zones) : m_zones(zones), m_clock(60.0f, 4) {}
    TissueKind kind() const override { return TissueKind::Jolt; }
    size_t points() const override {
        size_t n = 0;
        for (const Part& p : m_parts) n += p.vertices;
        return n;
    }
    void reset() override { m_built = false; }
    void retune(const std::vector<TissueZone>& zones) override {
        m_zones = zones;
        m_built = false;
    }

    void update(const std::vector<glm::mat4>& frames, const std::vector<JiggleCollider>& colliders, float dt,
                std::vector<glm::vec3>& offsets) override {
        const Stopwatch sw;
        const size_t n = std::min(frames.size(), m_zones.size());
        offsets.assign(n, glm::vec3(0.0f));
        bool jumped = false;
        for (size_t i = 0; i < n && i < m_parts.size(); ++i)
            if (glm::length(glm::vec3(frames[i][3]) - m_parts[i].at) > kTeleport) jumped = true;
        if (!m_built || jumped || m_parts.size() != n) build(frames, n);
        for (size_t i = 0; i < n; ++i) {
            m_world->setClothJoints(m_parts[i].cloth, { frames[i] });
            m_parts[i].at = glm::vec3(frames[i][3]);
        }
        placeColliders(colliders, dt);
        const int steps = m_clock.advance(dt);
        for (int k = 0; k < steps; ++k) m_world->step(m_clock.step());
        for (size_t i = 0; i < n; ++i) {
            Part& p = m_parts[i];
            if (!m_world->clothPositions(p.cloth, m_scratch) || m_scratch.empty()) continue;
            glm::vec3 mid(0.0f);
            size_t count = 0;
            for (const uint32_t v : p.loose)
                if (v < m_scratch.size()) {
                    mid += m_scratch[v];
                    ++count;
                }
            if (count == 0) continue;
            mid /= static_cast<float>(count);
            const glm::vec3 restMid = glm::vec3(frames[i] * glm::vec4(p.restMid, 1.0f));
            const glm::mat3 axes(frames[i]);
            const TissueSpring& sp = m_zones[i].spring;
            offsets[i] = axes * eased(glm::transpose(axes) * (mid - restMid), sp.travel) * std::clamp(sp.blend, 0.0f, 1.0f);
        }
        m_lastMs = sw.ms();
    }

private:
    struct Part {
        RigidWorld::ClothId cloth = 0;
        glm::vec3 restMid{ 0.0f };    // the free vertices' mean at rest, in the frame
        std::vector<uint32_t> loose;  // vertices not held
        size_t vertices = 0;
        glm::vec3 at{ 0.0f };         // the frame's origin last update
    };

    void build(const std::vector<glm::mat4>& frames, size_t n) {
        RigidWorld::Settings settings;
        settings.gravity = glm::vec3(0.0f);
        settings.threads = 0;
        m_world = std::make_unique<RigidWorld>(settings);
        m_parts.assign(n, Part{});
        m_sticks.clear();
        for (size_t i = 0; i < n; ++i) {
            const TissueZone& z = m_zones[i];
            const glm::vec3 half = glm::max(z.half, glm::vec3(0.01f));
            const float spacing = std::clamp(std::min({ half.x, half.y, half.z }) * 0.5f, 0.01f, 0.03f);
            ClothMesh mesh = clothPillow(glm::vec3(0.0f), half, spacing);
            Part& p = m_parts[i];
            std::vector<uint32_t> held;
            for (size_t v = 0; v < mesh.positions.size(); ++v) {
                glm::vec3& q = mesh.positions[v];
                const bool back = q.z <= -half.z + 1e-4f;
                // The box rounded onto the ellipsoid, then the back half flattened against the body: a dome.
                const float l = glm::length(q / half);
                if (l > 1e-6f) q /= l;
                if (q.z < 0.0f) q.z *= 0.35f;
                if (back) held.push_back(static_cast<uint32_t>(v));
                else {
                    p.loose.push_back(static_cast<uint32_t>(v));
                    p.restMid += q;
                }
            }
            if (!p.loose.empty()) p.restMid /= static_cast<float>(p.loose.size());
            p.vertices = mesh.positions.size();
            // Surface area, so the bag weighs what the part does.
            float area = 0.0f;
            for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                const glm::vec3 &a = mesh.positions[mesh.indices[t]], &b = mesh.positions[mesh.indices[t + 1]], &c = mesh.positions[mesh.indices[t + 2]];
                area += 0.5f * glm::length(glm::cross(b - a, c - a));
            }
            const float volume = 0.5f * (4.0f / 3.0f) * 3.14159265f * half.x * half.y * half.z * 1.35f; // the dome
            // (firm 1 at the breasts' default up-and-down rate: 4.4 Hz since G262 r3, was 2.6; the r2 films had the Jolt bag
            // bounce less than the springs already, so the default bag stays as soft as it was)
            const float firm = (z.spring.hz.y / 4.4f) * (z.spring.hz.y / 4.4f);
            for (glm::vec3& q : mesh.positions) q = glm::vec3(frames[i] * glm::vec4(q, 1.0f));
            ClothDesc d;
            d.name = "tissue";
            d.mesh = std::move(mesh);
            d.fabric = clothFabric("rubber");
            d.fabric.density = area > 1e-6f ? z.density * volume / area : 1.0f;
            d.fabric.stretch = 2.0f / firm;
            d.fabric.shear = 2.0f / firm;
            d.fabric.bend = 5.0f / firm;
            // Jolt's damping is against the world, not the body: kept low, or the bag would trail a running body.
            d.fabric.damping = 0.2f + 0.5f * z.spring.damping.y;
            d.protection = ClothProtection::Off;
            d.pinned = held;
            d.pinJoint = 0;
            d.bindPose = { frames[i] };
            d.gravity = 0.0f;
            d.wind = 0.0f;
            d.fill = 1500.0f * firm; // Pa above the air outside [theory]
            p.cloth = m_world->addCloth(d);
            p.at = glm::vec3(frames[i][3]);
        }
        m_built = true;
    }

    // Kinematic capsules where the colliders are (made the first time, one per collider).
    void placeColliders(const std::vector<JiggleCollider>& colliders, float dt) {
        while (m_sticks.size() < colliders.size()) {
            RigidWorld::BodyDesc b;
            b.shape = RigidWorld::Shape::Capsule;
            b.motion = RigidWorld::Motion::Kinematic;
            b.radius = std::max(colliders[m_sticks.size()].radius, 0.005f);
            b.halfHeight = std::max(0.5f * glm::length(colliders[m_sticks.size()].b - colliders[m_sticks.size()].a), 0.001f);
            b.position = 0.5f * (colliders[m_sticks.size()].a + colliders[m_sticks.size()].b);
            m_sticks.push_back(m_world->add(b));
        }
        for (size_t i = 0; i < m_sticks.size(); ++i) {
            // A collider gone: parked far away.
            glm::vec3 at(0.0f, -1000.0f - 10.0f * static_cast<float>(i), 0.0f);
            glm::quat turn(1.0f, 0.0f, 0.0f, 0.0f);
            if (i < colliders.size()) {
                const glm::vec3 along = colliders[i].b - colliders[i].a;
                at = 0.5f * (colliders[i].a + colliders[i].b);
                if (glm::length(along) > 1e-6f) turn = glm::quat(glm::vec3(0, 1, 0), glm::normalize(along)); // the turn from +Y onto it
            }
            m_world->moveKinematic(m_sticks[i], at, turn, std::max(dt, 1e-3f));
        }
    }

    std::vector<TissueZone> m_zones;
    std::unique_ptr<RigidWorld> m_world;
    std::vector<Part> m_parts;
    std::vector<RigidWorld::BodyId> m_sticks;
    std::vector<glm::vec3> m_scratch;
    JiggleClock m_clock;
    bool m_built = false;
};

} // namespace

const char* tissueKindName(TissueKind kind) {
    switch (kind) {
    case TissueKind::Springs: return "springs";
    case TissueKind::Jolt: return "jolt";
    case TissueKind::Femfx: return "femfx";
    }
    return "springs";
}

bool parseTissueKind(const std::string& text, TissueKind& out) {
    for (const TissueKind k : { TissueKind::Springs, TissueKind::Jolt, TissueKind::Femfx })
        if (text == tissueKindName(k)) {
            out = k;
            return true;
        }
    return false;
}

std::unique_ptr<TissueSolver> makeTissueSolver(TissueKind kind, const std::vector<TissueZone>& zones, std::string* why) {
    switch (kind) {
    case TissueKind::Springs: return std::make_unique<SpringTissue>(zones);
    case TissueKind::Jolt: return std::make_unique<JoltTissue>(zones);
    case TissueKind::Femfx: return makeFemfxTissue(zones, why);
    }
    return nullptr;
}

float tissueContact(const glm::mat4& frame, const glm::vec3& centre, const glm::vec3& half, const JiggleCollider& c, glm::vec3* surface,
                    glm::vec3* out) {
    // The collider's axis point nearest the part's middle.
    const glm::vec3 ab = c.b - c.a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-12f ? std::clamp(glm::dot(centre - c.a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    const glm::vec3 q = c.a + ab * t;
    const glm::mat3 axes(frame);
    const glm::vec3 local = glm::transpose(axes) * (q - centre);
    const float d = glm::length(local);
    const glm::vec3 dir = d > 1e-6f ? local / d : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 h = glm::max(half, glm::vec3(1e-4f));
    // The ellipsoid's reach that way, and its surface normal there.
    const glm::vec3 e = dir / h;
    const float reach = 1.0f / std::sqrt(glm::dot(e, e));
    const float depth = reach + c.radius - d;
    if (depth > 0.0f) {
        if (surface) *surface = centre + axes * (dir * reach);
        if (out) *out = glm::normalize(axes * (dir / (h * h)));
    }
    return depth;
}

} // namespace khy
