#include "khy/StuckRounds.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace khy {

void StuckRounds::add(const RigidWorld& world, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& velocity, float scale) {
    if (settings.max == 0) return;
    const float speed = glm::length(velocity);
    Round r;
    r.body = body;
    r.dir = speed > 1e-4f ? velocity / speed : glm::vec3(0.0f, -1.0f, 0.0f);
    r.local = point;
    r.scale = std::max(0.05f, scale);
    if (body != RigidWorld::kNoBody && world.exists(body) && world.mass(body) > 0.0f) {
        r.follows = true;
        const glm::quat q = world.rotation(body);
        const glm::quat inv = glm::inverse(q);
        r.local = inv * (point - world.position(body));
        r.dir = inv * r.dir;
    }
    if (m_rounds.size() >= settings.max) m_rounds.erase(m_rounds.begin(), m_rounds.begin() + static_cast<std::ptrdiff_t>(m_rounds.size() - settings.max + 1));
    m_rounds.push_back(r);
}

void StuckRounds::update(const RigidWorld& world) {
    std::erase_if(m_rounds, [&world](const Round& r) { return r.body != RigidWorld::kNoBody && !world.exists(r.body); });
}

void StuckRounds::removeBody(RigidWorld::BodyId body) {
    std::erase_if(m_rounds, [body](const Round& r) { return r.body == body; });
}

StuckRounds::Placed StuckRounds::placed(const RigidWorld& world, size_t i) const {
    Placed p;
    if (i >= m_rounds.size()) return p;
    const Round& r = m_rounds[i];
    if (!r.follows) {
        p.point = r.local;
        p.dir = r.dir;
        return p;
    }
    const glm::quat q = world.rotation(r.body);
    p.point = world.position(r.body) + q * r.local;
    p.dir = q * r.dir;
    return p;
}

void StuckRounds::build(const RigidWorld& world, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const {
    constexpr int kSides = 6;
    v.reserve(v.size() + m_rounds.size() * (kSides * 2 + 1));
    idx.reserve(idx.size() + m_rounds.size() * kSides * 9);
    for (size_t i = 0; i < m_rounds.size(); ++i) {
        const Placed p = placed(world, i);
        const float len = settings.length * m_rounds[i].scale, rad = settings.radius * m_rounds[i].scale;
        const glm::vec3 back = -p.dir;                            // out of the surface, toward the shooter
        const glm::vec3 inner = p.point - back * (len * (1.0f - settings.out));
        const glm::vec3 outer = p.point + back * (len * settings.out);
        const glm::vec3 a = std::fabs(back.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 s = glm::normalize(glm::cross(back, a));
        const glm::vec3 t = glm::cross(back, s);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (int k = 0; k < kSides; ++k) {
            const float ang = 6.2831853f * float(k) / float(kSides);
            const glm::vec3 n = s * std::cos(ang) + t * std::sin(ang);
            v.push_back(Vertex{ inner + n * rad, settings.color, n, glm::vec2(0.0f) });
            v.push_back(Vertex{ outer + n * rad, settings.color, n, glm::vec2(0.0f) });
        }
        v.push_back(Vertex{ outer, settings.color * 0.85f, back, glm::vec2(0.0f) }); // the flat back end
        const uint32_t cap = base + kSides * 2;
        for (int k = 0; k < kSides; ++k) {
            const uint32_t i0 = base + uint32_t(k) * 2, i1 = base + uint32_t((k + 1) % kSides) * 2;
            idx.insert(idx.end(), { i0, i1, i0 + 1, i1, i1 + 1, i0 + 1 }); // the side
            idx.insert(idx.end(), { cap, i0 + 1, i1 + 1 });               // the back end
        }
    }
}

} // namespace khy
