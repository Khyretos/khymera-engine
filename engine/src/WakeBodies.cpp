// Things that bend when hit and stand still otherwise (khy/WakeBodies.h, row 29c step 2). Credit: original.
#include "khy/WakeBodies.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

WakeBodies::WakeBodies(const WakeBodyOptions& options) : m_options(options), m_zones(options.zones) {}

WakeBodies::Body* WakeBodies::find(uint32_t zone) {
    for (const std::unique_ptr<Body>& b : m_bodies)
        if (b->zone == zone) return b.get();
    return nullptr;
}

const WakeBodies::Body* WakeBodies::body(uint32_t zone) const {
    for (const std::unique_ptr<Body>& b : m_bodies)
        if (b->zone == zone) return b.get();
    return nullptr;
}

std::vector<uint32_t> WakeBodies::ids() const {
    std::vector<uint32_t> out;
    out.reserve(m_bodies.size());
    for (const std::unique_ptr<Body>& b : m_bodies) out.push_back(b->zone);
    return out;
}

uint32_t WakeBodies::add(uint32_t instance, const ModelData& model, const glm::mat4& place, float importance, const std::string& name) {
    auto b = std::make_unique<Body>();
    b->instance = instance;
    b->name = name;
    b->place = place;
    b->scale = std::max(1e-4f, glm::length(glm::vec3(place[0])));
    b->dented = makeDentedBody(model);
    if (b->dented.empty() || b->dented.triangles() == 0) return 0;
    // Its box in the world, from its own corners.
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const ModelMesh& mesh : model.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            const glm::vec3 p(place * glm::vec4(v.position, 1.0f));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    if (lo.x > hi.x) return 0;
    b->lo = lo;
    b->hi = hi;
    b->cage = buildVehicleCage(model, b->scale, m_options.cage);
    if (b->cage.empty()) return 0;
    // The coarser cage: cells coarseCell times bigger (and as many fewer as that makes).
    VehicleCageOptions coarse = m_options.cage;
    const float k = std::max(1.0f, m_options.coarseCell);
    coarse.cell *= k;
    coarse.maxCells = std::max<size_t>(8, static_cast<size_t>(static_cast<float>(coarse.maxCells) / (k * k * k)));
    if (k > 1.0f) b->coarseCage = buildVehicleCage(model, b->scale, coarse);
    b->zone = m_zones.add(lo, hi, b->cage.tets.tets.size(), b->coarseCage.tets.tets.size(), importance);
    const uint32_t id = b->zone;
    m_bodies.push_back(std::move(b));
    return id;
}

void WakeBodies::wakeSolver(Body& b, bool coarse) {
    if (b.solver && b.onCoarse == coarse) return;
    b.onCoarse = coarse && !b.coarseCage.empty();
    const VehicleCage& c = b.running();
    b.solver = makeCageSolver(c, m_options.cage, m_options.solver);
    if (!b.solver) return;
    b.skin = skinOnCage(c, b.dented, b.scale);
    b.now = c.tets.vertices;
    b.deepest = 0.0f;
    ++b.wakes;
}

void WakeBodies::bake(Body& b) {
    // The shape it settled in becomes its still mesh: the next wake bends on from there, its cage as made again.
    for (size_t m = 0; m < b.dented.rest.size() && m < b.dented.positions.size(); ++m)
        for (size_t k = 0; k < b.dented.rest[m].size() && k < b.dented.positions[m].size(); ++k) {
            b.dented.rest[m][k].position = b.dented.positions[m][k];
            if (k < b.dented.normals[m].size()) b.dented.rest[m][k].normal = b.dented.normals[m][k];
        }
    b.topology = true;
    b.solver.reset();
    b.skin = CageSkin{};
    b.now.clear();
    b.deepest = 0.0f;
    ++b.bakes;
}

WakeBodies::Hit WakeBodies::hit(const glm::vec3& point, const glm::vec3& push, float depth, const glm::vec3& eye) {
    Hit out;
    if (depth <= 0.0f || glm::length(push) < 1e-6f) return out;
    const WakeZones::Decision d = m_zones.hit(point, eye);
    for (const uint32_t id : d.bakeNow)
        if (Body* o = find(id)) {
            bake(*o);
            ++out.bakedEarly;
        }
    out.zone = d.sleeper;
    out.refused = d.refused;
    Body* b = d.sleeper ? find(d.sleeper) : nullptr;
    if (!b || !d.woke || b->broken) return out;
    wakeSolver(*b, d.coarse);
    if (!b->solver) {
        m_zones.baked(b->zone);
        out.refused = true;
        return out;
    }
    out.woke = true;
    out.coarse = b->onCoarse;
    // The hit in the thing's own space (metres): its place without the scale, undone.
    const glm::mat4 rigid = glm::scale(b->place, glm::vec3(1.0f / b->scale));
    const glm::mat4 toBody = glm::inverse(rigid);
    const glm::vec3 at(toBody * glm::vec4(point, 1.0f));
    const glm::vec3 dir = glm::normalize(glm::vec3(toBody * glm::vec4(push, 0.0f)));
    const float radius = m_options.hitRadius + depth * 2.5f;
    const VehicleCage& c = b->running();
    const size_t had = b->dented.triangles();
    refineNear(b->dented, at / b->scale, radius / b->scale, m_options.maxEdge / b->scale);
    if (b->dented.triangles() != had) {
        b->topology = true;
        b->skin = skinOnCage(c, b->dented, b->scale);
    }
    b->solver->push(cagePushes(c, b->now, at, dir, depth, radius));
    return out;
}

std::vector<uint32_t> WakeBodies::update(float dt) {
    std::vector<uint32_t> changed;
    if (dt <= 0.0f) return changed;
    for (const std::unique_ptr<Body>& bp : m_bodies) {
        Body& b = *bp;
        if (!b.solver || m_zones.state(b.zone) != WakeZones::State::Awake) continue;
        const std::vector<glm::vec3> before = b.now;
        b.solver->step(dt, b.now);
        moveSkin(b.running(), b.skin, b.now, b.dented);
        changed.push_back(b.zone);
        // How fast the fastest corner moves (when it has settled) and how far the furthest went (when it breaks).
        float fastest = 0.0f;
        const std::vector<glm::vec3>& made = b.running().tets.vertices;
        for (size_t i = 0; i < b.now.size(); ++i) {
            if (i < before.size()) fastest = std::max(fastest, glm::length(b.now[i] - before[i]) / dt);
            if (i < made.size()) b.deepest = std::max(b.deepest, glm::length(b.now[i] - made[i]));
        }
        m_zones.moving(b.zone, fastest);
        const float breakAt = b.breakDepth >= 0.0f ? b.breakDepth : m_options.breakDepth;
        if (breakAt > 0.0f && b.deepest >= breakAt) {
            b.broken = true;
            m_broken.push_back(b.zone);
            m_zones.remove(b.zone);
            b.solver.reset();
        }
    }
    for (const WakeZones::Settled& s : m_zones.update(dt))
        if (Body* b = find(s.sleeper); b && s.bake) bake(*b); // resting (bake off): it keeps its solver, still
    return changed;
}

std::vector<uint32_t> WakeBodies::takeBroken() {
    std::vector<uint32_t> out;
    out.swap(m_broken);
    return out;
}

bool WakeBodies::takeTopology(uint32_t zone) {
    Body* b = find(zone);
    if (!b || !b->topology) return false;
    b->topology = false;
    return true;
}

void WakeBodies::setBreakDepth(uint32_t zone, float metres) {
    if (Body* b = find(zone)) b->breakDepth = metres;
}

void WakeBodies::clear() {
    for (const std::unique_ptr<Body>& b : m_bodies) m_zones.remove(b->zone);
    m_bodies.clear();
    m_broken.clear();
}

glm::vec3 WakeBodies::closestPoint(uint32_t zone, const glm::vec3& point) const {
    const Body* b = body(zone);
    return b ? glm::clamp(point, b->lo, b->hi) : point;
}

} // namespace khy
