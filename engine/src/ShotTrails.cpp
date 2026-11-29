#include "khy/ShotTrails.h"

#include <algorithm>
#include <cmath>

namespace khy {

void ShotTrails::flown(const Projectiles& shots) {
    for (const Projectiles::Shot& s : shots.shots())
        if (s.age > 0.0f) add(s.previous, s.position);
}

void ShotTrails::hit(const Projectiles::Hit& h) { add(h.from, h.point); }

void ShotTrails::add(const glm::vec3& from, const glm::vec3& to) {
    glm::vec3 a = from;
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 1e-4f) return;
    if (len > settings.maxLength) a = to - d * (settings.maxLength / len);
    if (m_stretches.size() >= settings.maxStretches) m_stretches.erase(m_stretches.begin());
    m_stretches.push_back({ a, to, 0.0f });
}

void ShotTrails::update(float dt) {
    for (Stretch& s : m_stretches) s.age += dt;
    const float life = settings.life;
    m_stretches.erase(std::remove_if(m_stretches.begin(), m_stretches.end(), [life](const Stretch& s) { return s.age >= life; }), m_stretches.end());
}

void ShotTrails::build(const glm::vec3& eye, std::vector<Vertex>& v, std::vector<uint32_t>& idx) const {
    for (const Stretch& s : m_stretches) {
        const float fade = 1.0f - std::clamp(s.age / std::max(settings.life, 1e-4f), 0.0f, 1.0f);
        const glm::vec3 along = s.to - s.from;
        const glm::vec3 mid = (s.to + s.from) * 0.5f;
        glm::vec3 side = glm::cross(along, eye - mid);
        const float sl = glm::length(side);
        if (sl < 1e-8f) continue;
        side /= sl;
        const glm::vec3 n = glm::normalize(eye - mid);
        const glm::vec3 head = settings.color * fade, tail = settings.color * (0.35f * fade);
        const float wHead = settings.width * (0.5f + 0.5f * fade), wTail = settings.tailWidth;
        const uint32_t base = static_cast<uint32_t>(v.size());
        const glm::vec2 uv(settings.glow * fade, 0.0f);
        v.push_back(Vertex{ s.from - side * wTail, tail, n, uv });
        v.push_back(Vertex{ s.from + side * wTail, tail, n, uv });
        v.push_back(Vertex{ s.to + side * wHead, head, n, uv });
        v.push_back(Vertex{ s.to - side * wHead, head, n, uv });
        // Both windings: seen from either side.
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

} // namespace khy
