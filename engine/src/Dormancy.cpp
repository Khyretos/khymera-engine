#include "khy/Dormancy.h"

#include <algorithm>
#include <limits>

namespace khy {

Dormancy::Dormancy(Config config) { setConfig(config); }

void Dormancy::setConfig(Config config) {
    m_config = config;
    m_config.wakeDistance = std::max(m_config.wakeDistance, 0.0f);
    m_config.sleepDistance = std::max(m_config.sleepDistance, m_config.wakeDistance + 1.0f); // never flicker at the edge
    m_config.settleSeconds = std::max(m_config.settleSeconds, 0.0f);
}

bool Dormancy::near(int id, const glm::vec3& point, float reach) const {
    if (id < 0 || static_cast<size_t>(id) >= m_entries.size() || !m_entries[static_cast<size_t>(id)].alive) return false;
    const Entry& e = m_entries[static_cast<size_t>(id)];
    return glm::length(point - e.centre) - e.radius <= reach;
}

int Dormancy::add(const glm::vec3& centre, float radius, bool awake) {
    Entry e;
    e.centre = centre;
    e.radius = std::max(radius, 0.0f);
    e.state = awake ? State::Awake : State::Dormant;
    e.alive = true;
    for (size_t i = 0; i < m_entries.size(); ++i)
        if (!m_entries[i].alive) { m_entries[i] = e; return static_cast<int>(i); }
    m_entries.push_back(e);
    return static_cast<int>(m_entries.size()) - 1;
}

void Dormancy::remove(int id) {
    if (id >= 0 && static_cast<size_t>(id) < m_entries.size()) m_entries[static_cast<size_t>(id)] = Entry{};
}

void Dormancy::touch(int id) {
    if (id < 0 || static_cast<size_t>(id) >= m_entries.size() || !m_entries[static_cast<size_t>(id)].alive) return;
    m_entries[static_cast<size_t>(id)].touched = true;
    m_entries[static_cast<size_t>(id)].changed = true;
}

void Dormancy::markChanged(int id) {
    if (id >= 0 && static_cast<size_t>(id) < m_entries.size() && m_entries[static_cast<size_t>(id)].alive) m_entries[static_cast<size_t>(id)].changed = true;
}

void Dormancy::setAtRest(int id, bool atRest) {
    if (id >= 0 && static_cast<size_t>(id) < m_entries.size() && m_entries[static_cast<size_t>(id)].alive) m_entries[static_cast<size_t>(id)].atRest = atRest;
}

std::vector<Dormancy::Event> Dormancy::update(std::span<const glm::vec3> viewers, float dt) {
    std::vector<Event> events;
    int sleeps = 0;
    for (size_t i = 0; i < m_entries.size(); ++i) {
        Entry& e = m_entries[i];
        if (!e.alive) continue;
        float nearest = std::numeric_limits<float>::max(); // from the building's edge, the closest viewer
        for (const glm::vec3& v : viewers) nearest = std::min(nearest, std::max(0.0f, glm::length(v - e.centre) - e.radius));
        if (e.state == State::Dormant) {
            if (e.touched || nearest <= m_config.wakeDistance) {
                e.state = State::Awake;
                e.farFor = 0.0f;
                events.push_back({ static_cast<int>(i), Change::Wake, false });
            }
            e.touched = false;
            continue;
        }
        e.touched = false; // already awake
        if (nearest >= m_config.sleepDistance && e.atRest) {
            e.farFor += dt;
            const bool room = m_config.sleepsPerStep <= 0 || sleeps < m_config.sleepsPerStep; // else it waits, ready, for the next update
            if (e.farFor >= m_config.settleSeconds && room) {
                ++sleeps;
                events.push_back({ static_cast<int>(i), Change::Sleep, e.changed });
                e.state = State::Dormant;
                e.changed = false;
                e.farFor = 0.0f;
            }
        } else {
            e.farFor = 0.0f;
        }
    }
    return events;
}

Dormancy::State Dormancy::state(int id) const {
    if (id < 0 || static_cast<size_t>(id) >= m_entries.size()) return State::Dormant;
    return m_entries[static_cast<size_t>(id)].state;
}

size_t Dormancy::awakeCount() const {
    return static_cast<size_t>(std::count_if(m_entries.begin(), m_entries.end(), [](const Entry& e) { return e.alive && e.state == State::Awake; }));
}

size_t Dormancy::dormantCount() const {
    return static_cast<size_t>(std::count_if(m_entries.begin(), m_entries.end(), [](const Entry& e) { return e.alive && e.state == State::Dormant; }));
}

} // namespace khy
