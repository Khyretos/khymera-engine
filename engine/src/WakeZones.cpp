// Wake-up zones' bookkeeping (khy/WakeZones.h, row 29c step 1).
#include "khy/WakeZones.h"

#include <algorithm>
#include <cmath>

namespace khy {

WakeZones::WakeZones(const WakeZoneOptions& options) : m_options(options) {}

uint32_t WakeZones::add(const glm::vec3& lo, const glm::vec3& hi, size_t tets, size_t coarseTets, float importance) {
    Thing t;
    t.id = m_nextId++;
    t.lo = glm::min(lo, hi);
    t.hi = glm::max(lo, hi);
    t.tets = tets;
    t.coarseTets = coarseTets < tets ? coarseTets : 0; // a "coarser" cage that isn't smaller is no fallback
    t.importance = std::max(importance, 0.0f);
    m_things.push_back(t);
    return t.id;
}

WakeZones::Thing* WakeZones::find(uint32_t id) {
    for (Thing& t : m_things)
        if (t.id == id) return &t;
    return nullptr;
}

const WakeZones::Thing* WakeZones::find(uint32_t id) const {
    for (const Thing& t : m_things)
        if (t.id == id) return &t;
    return nullptr;
}

void WakeZones::release(Thing& t) {
    m_awakeTets -= std::min(m_awakeTets, t.holding);
    t.holding = 0;
    t.state = State::Static;
    t.coarse = false;
}

void WakeZones::remove(uint32_t sleeper) {
    for (size_t i = 0; i < m_things.size(); ++i)
        if (m_things[i].id == sleeper) {
            release(m_things[i]);
            m_things.erase(m_things.begin() + std::ptrdiff_t(i));
            return;
        }
}

void WakeZones::setBox(uint32_t sleeper, const glm::vec3& lo, const glm::vec3& hi) {
    if (Thing* t = find(sleeper)) {
        t->lo = glm::min(lo, hi);
        t->hi = glm::max(lo, hi);
    }
}

WakeZones::Decision WakeZones::hit(const glm::vec3& point, const glm::vec3& eye) {
    const glm::vec3 m(m_options.margin);
    const Thing* best = nullptr;
    float bestVolume = 0.0f;
    for (const Thing& t : m_things) {
        if (glm::any(glm::lessThan(point, t.lo - m)) || glm::any(glm::greaterThan(point, t.hi + m))) continue;
        const glm::vec3 s = t.hi - t.lo;
        const float volume = s.x * s.y * s.z;
        if (!best || volume < bestVolume) {
            best = &t;
            bestVolume = volume;
        }
    }
    if (!best) return {};
    return wake(best->id, eye);
}

WakeZones::Decision WakeZones::wake(uint32_t sleeper, const glm::vec3& eye) {
    Decision d;
    Thing* t = find(sleeper);
    if (!t) return d;
    d.sleeper = sleeper;
    // How much it matters now: its importance times how big it looks from the eye (size over distance, never closer than
    // 1 m: right under the camera everything is "huge").
    const glm::vec3 middle = 0.5f * (t->lo + t->hi);
    const float size = glm::length(t->hi - t->lo);
    const float priority = t->importance * size / std::max(glm::length(middle - eye), 1.0f);
    if (t->state != State::Static) {
        // Hit again while awake (or resting): it stays as it is, its clocks start over.
        t->state = State::Awake;
        t->priority = std::max(t->priority, priority);
        t->wokeAt = ++m_wakeCounter;
        t->age = t->still = 0.0f;
        t->fastest = 1e9f;
        d.woke = d.again = true;
        d.coarse = t->coarse;
        return d;
    }
    // What may bake early to make room: awake or resting things that matter less, the least first, the oldest of equals.
    std::vector<Thing*> lower;
    size_t freeable = 0;
    for (Thing& o : m_things)
        if (&o != t && o.state != State::Static && o.priority < priority) {
            lower.push_back(&o);
            freeable += o.holding;
        }
    std::sort(lower.begin(), lower.end(), [](const Thing* a, const Thing* b) {
        if (a->priority != b->priority) return a->priority < b->priority;
        return a->wokeAt < b->wokeAt;
    });
    const size_t budget = m_options.tetBudget;
    auto fits = [&](size_t need) { return need <= budget && m_awakeTets - std::min(m_awakeTets, freeable) + need <= budget; };
    size_t need = 0;
    if (fits(t->tets)) {
        need = t->tets;
    } else if (t->coarseTets > 0 && fits(t->coarseTets)) {
        need = t->coarseTets;
        d.coarse = true;
    } else {
        d.refused = true;
        ++m_stats.refused;
        return d;
    }
    // Bake the least important until it fits (no more than that).
    for (Thing* o : lower) {
        if (m_awakeTets + need <= budget) break;
        d.bakeNow.push_back(o->id);
        release(*o);
        ++m_stats.forcedBakes;
    }
    t->state = State::Awake;
    t->coarse = d.coarse;
    t->holding = need;
    m_awakeTets += need;
    t->priority = priority;
    t->wokeAt = ++m_wakeCounter;
    t->age = t->still = 0.0f;
    t->fastest = 1e9f;
    d.woke = true;
    ++m_stats.wakes;
    if (d.coarse) ++m_stats.coarseWakes;
    return d;
}

void WakeZones::moving(uint32_t sleeper, float fastestSpeed) {
    if (Thing* t = find(sleeper)) t->fastest = std::max(fastestSpeed, 0.0f);
}

std::vector<WakeZones::Settled> WakeZones::update(float dt) {
    std::vector<Settled> out;
    for (Thing& t : m_things) {
        if (t.state != State::Awake) continue;
        t.age += dt;
        t.still = t.fastest < m_options.settleSpeed ? t.still + dt : 0.0f;
        if (t.still < m_options.settleSeconds && t.age < m_options.maxAwakeSeconds) continue;
        if (m_options.bake) {
            release(t);
            ++m_stats.settledBakes;
            out.push_back({ t.id, true });
        } else {
            t.state = State::Resting; // its tets stay counted until it bakes or is woken again
            ++m_stats.settledRests;
            out.push_back({ t.id, false });
        }
    }
    return out;
}

void WakeZones::baked(uint32_t sleeper) {
    if (Thing* t = find(sleeper)) release(*t);
}

WakeZones::State WakeZones::state(uint32_t sleeper) const {
    const Thing* t = find(sleeper);
    return t ? t->state : State::Static;
}

bool WakeZones::coarse(uint32_t sleeper) const {
    const Thing* t = find(sleeper);
    return t && t->coarse;
}

size_t WakeZones::awakeCount() const {
    return size_t(std::count_if(m_things.begin(), m_things.end(), [](const Thing& t) { return t.state == State::Awake; }));
}

} // namespace khy
