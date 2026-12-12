#include "khy/ai/NavDebris.h"

#include <algorithm>
#include <unordered_map>

namespace khy::ai {

namespace {
bool passes(const NavDebris::Piece& p, const NavDebris::Settings& s) {
    const glm::vec3 e = p.max - p.min;
    return std::max(e.x, e.z) >= s.size && e.y >= s.step;
}
float footprint(const NavDebris::Piece& p) { return (p.max.x - p.min.x) * (p.max.z - p.min.z); }
bool movedFrom(const glm::vec3& aMin, const glm::vec3& aMax, const glm::vec3& bMin, const glm::vec3& bMax, float metres) {
    const glm::vec3 d0 = glm::abs(aMin - bMin), d1 = glm::abs(aMax - bMax);
    return std::max({ d0.x, d0.y, d0.z, d1.x, d1.y, d1.z }) > metres;
}
} // namespace

void NavDebris::sync(NavMesh& nav, const std::vector<Piece>& pieces, const Settings& s) {
    std::unordered_map<uint64_t, const Piece*> now;
    now.reserve(pieces.size());
    for (const Piece& p : pieces)
        if (passes(p, s)) now.emplace(p.key, &p);
    // out: gone or moved (awake but still where it went in: kept)
    m_kept.erase(std::remove_if(m_kept.begin(), m_kept.end(),
                                [&](const Kept& k) {
                                    auto it = now.find(k.key);
                                    const bool keep = it != now.end() && !movedFrom(k.min, k.max, it->second->min, it->second->max, s.moved);
                                    if (!keep) nav.removeObstacle(k.id);
                                    return !keep;
                                }),
                 m_kept.end());
    // in: biggest first
    std::vector<const Piece*> fresh;
    for (const auto& [key, p] : now)
        if (p->resting && std::none_of(m_kept.begin(), m_kept.end(), [k = key](const Kept& e) { return e.key == k; })) fresh.push_back(p);
    std::sort(fresh.begin(), fresh.end(), [](const Piece* a, const Piece* b) {
        const float fa = footprint(*a), fb = footprint(*b);
        return fa != fb ? fa > fb : a->key < b->key; // the same order every run
    });
    m_left = 0;
    const size_t room = size_t(std::max(0, s.count));
    for (const Piece* p : fresh) {
        if (m_kept.size() >= room) {
            ++m_left;
            continue;
        }
        const glm::vec3 half = (p->max - p->min) * 0.5f;
        const NavMesh::ObstacleId id = nav.addBoxObstacle((p->min + p->max) * 0.5f, half, 0.0f);
        if (!id) {
            ++m_left; // the navmesh's queue is full this frame: next time
            continue;
        }
        m_kept.push_back({ p->key, p->min, p->max, id });
    }
}

void NavDebris::clear(NavMesh* nav) {
    if (nav)
        for (const Kept& k : m_kept) nav->removeObstacle(k.id);
    m_kept.clear();
    m_left = 0;
}

} // namespace khy::ai
