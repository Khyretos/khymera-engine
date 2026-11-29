#include "khy/WorldButtons.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy {

int WorldButtons::add(const std::string& owner, const glm::vec3& position, float reach, std::string label, std::string action, int callback) {
    Button b;
    b.id = m_next++;
    b.owner = owner;
    b.position = position;
    b.reach = std::max(reach, 0.1f);
    b.label = std::move(label);
    b.action = action.empty() ? std::string("interact") : std::move(action);
    b.callback = callback;
    m_buttons.push_back(std::move(b));
    return m_buttons.back().id;
}

bool WorldButtons::remove(int id) {
    const auto it = std::find_if(m_buttons.begin(), m_buttons.end(), [id](const Button& b) { return b.id == id; });
    if (it == m_buttons.end()) return false;
    m_buttons.erase(it);
    return true;
}

WorldButtons::Button* WorldButtons::find(int id) {
    for (Button& b : m_buttons)
        if (b.id == id) return &b;
    return nullptr;
}

const WorldButtons::Button* WorldButtons::find(int id) const {
    for (const Button& b : m_buttons)
        if (b.id == id) return &b;
    return nullptr;
}

bool WorldButtons::owns(int id, const std::string& owner) const {
    const Button* b = find(id);
    return b && b->owner == owner;
}

std::vector<int> WorldButtons::releaseAll(const std::string& owner) {
    std::vector<int> refs;
    for (const Button& b : m_buttons)
        if (b.owner == owner && b.callback) refs.push_back(b.callback);
    std::erase_if(m_buttons, [&](const Button& b) { return b.owner == owner; });
    return refs;
}

std::vector<int> WorldButtons::clear() {
    std::vector<int> refs;
    for (const Button& b : m_buttons)
        if (b.callback) refs.push_back(b.callback);
    m_buttons.clear();
    return refs;
}

int WorldButtons::focus(const glm::vec3& player) const {
    int best = 0;
    float bestD = 0.0f;
    for (const Button& b : m_buttons) {
        if (!b.enabled) continue;
        const glm::vec2 side(b.position.x - player.x, b.position.z - player.z);
        const float d = glm::length(side);
        if (d > b.reach || std::fabs(b.position.y - player.y) > b.reach + 1.0f) continue;
        if (!best || d < bestD) {
            best = b.id;
            bestD = d;
        }
    }
    return best;
}

size_t WorldButtons::count(const std::string& owner) const {
    return static_cast<size_t>(std::count_if(m_buttons.begin(), m_buttons.end(), [&](const Button& b) { return b.owner == owner; }));
}

} // namespace khy
