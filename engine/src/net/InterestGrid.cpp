#include "khy/net/InterestGrid.h"

#include <algorithm>
#include <cmath>

namespace khy::net {

InterestGrid::InterestGrid(float cellSize) : m_cell(std::isfinite(cellSize) ? std::max(1.0f, cellSize) : 32.0f) {}

void InterestGrid::clear() {
    for (auto& [k, items] : m_cells) items.clear();
    m_count = 0;
}

int32_t InterestGrid::cellOf(float v) const {
    // The world is +-4096 m (Protocol.h kWorldXZ); a NaN or a wild value lands in the edge cell rather than overflowing.
    const float c = std::isfinite(v) ? std::floor(std::clamp(v, -1.0e6f, 1.0e6f) / m_cell) : 0.0f;
    return static_cast<int32_t>(c);
}

void InterestGrid::add(uint16_t id, const glm::vec3& position) {
    m_cells[key(cellOf(position.x), cellOf(position.z))].push_back({ id, position });
    ++m_count;
}

void InterestGrid::within(const glm::vec3& at, float radius, std::vector<Hit>& out) const {
    if (!(radius >= 0.0f) || m_count == 0) return;
    const int32_t x0 = cellOf(at.x - radius), x1 = cellOf(at.x + radius);
    const int32_t z0 = cellOf(at.z - radius), z1 = cellOf(at.z + radius);
    const float r2 = radius * radius;
    // A circle wider than the grid's used cells: walk the cells instead of the empty squares between them.
    const int64_t squares = (int64_t(x1) - x0 + 1) * (int64_t(z1) - z0 + 1);
    auto take = [&](const std::vector<Item>& items) {
        for (const Item& it : items) {
            const glm::vec3 d = it.position - at;
            const float d2 = glm::dot(d, d);
            if (d2 <= r2) out.push_back({ it.id, std::sqrt(d2) });
        }
    };
    if (squares > static_cast<int64_t>(m_cells.size())) {
        for (const auto& [k, items] : m_cells) {
            const int32_t cx = int32_t(uint32_t(k >> 32)), cz = int32_t(uint32_t(k & 0xffffffffu));
            if (cx >= x0 && cx <= x1 && cz >= z0 && cz <= z1) take(items);
        }
        return;
    }
    for (int32_t cx = x0; cx <= x1; ++cx)
        for (int32_t cz = z0; cz <= z1; ++cz) {
            const auto it = m_cells.find(key(cx, cz));
            if (it != m_cells.end()) take(it->second);
        }
}

} // namespace khy::net
