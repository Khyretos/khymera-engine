#include "khy/ai/Sightlines.h"

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>

namespace khy::ai {

namespace {
// A number, or `fallback` when it isn't one, clamped.
float sane(float v, float lo, float hi, float fallback) { return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; }
} // namespace

void Sightlines::setSettings(const Settings& s) {
    const Settings d;
    Settings& m = m_settings;
    m.on = s.on;
    m.raysPerSecond = sane(s.raysPerSecond, 0.0f, 10000.0f, d.raysPerSecond);
    m.every = sane(s.every, 0.0f, 10.0f, d.every);
    m.margin = sane(s.margin, 0.0f, 10.0f, d.margin);
    m.eye = sane(s.eye, 0.0f, 10.0f, d.eye);
    m.range = sane(s.range, 0.0f, 10000.0f, d.range);
    m.coneDegrees = sane(s.coneDegrees, 0.0f, 180.0f, d.coneDegrees);
    m.near = sane(s.near, 0.0f, 1000.0f, d.near);
    m.fade = sane(s.fade, 0.0f, 10.0f, d.fade);
    m.hiddenOpacity = sane(s.hiddenOpacity, 0.0f, 1.0f, d.hiddenOpacity);
    m.startOut = sane(s.startOut, 0.0f, 5.0f, d.startOut);
    for (size_t i = 0; i < m.heights.size(); ++i) m.heights[i] = sane(s.heights[i], -10.0f, 10.0f, d.heights[i]);
}

int Sightlines::withoutRays(const Settings& s, const Viewer& v, const glm::vec3& target) {
    const glm::vec3 flat(target.x - v.feet.x, 0.0f, target.z - v.feet.z);
    const float dist = glm::length(flat);
    if (dist >= s.range || dist <= s.near) return 1;
    // the cone: where the body faces or where the camera looks, whichever has it nearer the middle
    const float cosCone = std::cos(glm::radians(s.coneDegrees));
    const glm::vec3 to = flat / dist;
    bool any = false;
    for (const glm::vec3& d : { v.facing, v.look }) {
        const glm::vec3 f(d.x, 0.0f, d.z);
        const float len = glm::length(f);
        if (len < 1e-3f) continue; // not given (or straight up/down: no way it faces)
        any = true;
        if (glm::dot(f / len, to) >= cosCone) return -1;
    }
    return any ? 0 : -1; // no direction at all: the rays alone decide
}

bool Sightlines::sees(const Settings& s, const Viewer& v, const glm::vec3& target, const Ray& ray, int& raysUsed) {
    const int quick = withoutRays(s, v, target);
    if (quick >= 0) return quick == 1;
    const glm::vec3 eye = v.feet + glm::vec3(0.0f, s.eye, 0.0f);
    for (const float h : s.heights) {
        const glm::vec3 d = target + glm::vec3(0.0f, h, 0.0f) - eye;
        const float len = glm::length(d);
        if (len < 0.6f) return true; // eye to eye
        const glm::vec3 dir = d / len;
        const float length = std::max(len - s.startOut, 0.0f);
        ++raysUsed;
        if (!ray || ray(eye + dir * s.startOut, dir, length) >= length - s.margin) return true;
    }
    return false;
}

void Sightlines::watch(const std::string& key, const glm::vec3& feet, const uint32_t* instances, size_t count, double now) {
    auto [it, made] = m_watched.try_emplace(key);
    Watched& w = it->second;
    // a copy no longer with it (put down, thrown, a new body): shown again
    for (const uint32_t old : w.instances)
        if (w.opacity < 1.0f && std::find(instances, instances + count, old) == instances + count) m_changes.push_back({ old, 1.0f });
    // a copy new to it (picked up) takes its fade at once
    for (size_t i = 0; i < count; ++i)
        if (instances[i] && w.opacity < 1.0f && std::find(w.instances.begin(), w.instances.end(), instances[i]) == w.instances.end() &&
            std::find(instances, instances + i, instances[i]) == instances + i) // (once, if listed twice)
            m_changes.push_back({ instances[i], w.opacity });
    w.instances.clear();
    for (size_t i = 0; i < count; ++i)
        if (instances[i] && std::find(w.instances.begin(), w.instances.end(), instances[i]) == w.instances.end()) w.instances.push_back(instances[i]);
    (void)made;
    w.feet = feet;
    w.seenAt = now;
}

void Sightlines::forget(const std::string& key) {
    const auto it = m_watched.find(key);
    if (it == m_watched.end()) return;
    showAll(it->second);
    m_watched.erase(it);
}

void Sightlines::forgetPrefix(const std::string& prefix) {
    for (auto it = m_watched.begin(); it != m_watched.end();) {
        if (it->first.compare(0, prefix.size(), prefix) == 0) {
            showAll(it->second);
            it = m_watched.erase(it);
        } else {
            ++it;
        }
    }
}

void Sightlines::update(float dt, double now, const Ray& ray) {
    dt = std::isfinite(dt) ? std::max(dt, 0.0f) : 0.0f;
    // not watched for a while (it died, the round ended, the script stopped asking): shown and dropped
    for (auto it = m_watched.begin(); it != m_watched.end();) {
        if (now - it->second.seenAt > kDropAfter) {
            showAll(it->second);
            it = m_watched.erase(it);
        } else {
            ++it;
        }
    }
    const Settings& s = m_settings;
    const bool active = s.on && m_hasViewer;
    // The budget: rays per second, saved up to a quarter second's worth (and at least one full check) so a quiet
    // stretch doesn't turn into a burst.
    const float cap = std::max(s.raysPerSecond * 0.25f, float(s.heights.size()));
    m_credit = std::min(m_credit + s.raysPerSecond * dt, cap);
    if (active) {
        m_due.clear();
        for (auto& [key, w] : m_watched)
            if (now - w.checkedAt >= double(s.every)) m_due.emplace_back(w.checkedAt, &w);
        // oldest check first; ties (new ones) by where they stand, so the order doesn't hang on the map's
        std::sort(m_due.begin(), m_due.end(), [](const auto& a, const auto& b) {
            if (a.first != b.first) return a.first < b.first;
            const glm::vec3 &p = a.second->feet, &q = b.second->feet;
            return p.x != q.x ? p.x < q.x : p.z < q.z;
        });
        for (auto& [at, w] : m_due) {
            const int quick = withoutRays(s, m_viewer, w->feet);
            if (quick < 0 && m_credit < 1.0f) continue; // no rays left this frame: it waits (the free ones still go)
            int used = 0;
            const bool seen = quick >= 0 ? quick == 1 : sees(s, m_viewer, w->feet, ray, used);
            m_credit -= float(used);
            m_rays += uint64_t(used);
            ++m_checks;
            w->hidden = !seen;
            w->checkedAt = now;
        }
    }
    // the fades
    const float step = s.fade > 0.0f ? dt / s.fade : 1.0f;
    for (auto& [key, w] : m_watched) {
        if (!active) w.hidden = false;
        const float want = w.hidden ? s.hiddenOpacity : 1.0f;
        const float was = w.opacity;
        w.opacity = was < want ? std::min(want, was + step) : std::max(want, was - step);
        if (w.opacity != was)
            for (const uint32_t inst : w.instances) m_changes.push_back({ inst, w.opacity });
    }
}

void Sightlines::showAll(const Watched& w) {
    if (w.opacity < 1.0f)
        for (const uint32_t inst : w.instances) m_changes.push_back({ inst, 1.0f });
}

bool Sightlines::hidden(const std::string& key) const {
    const auto it = m_watched.find(key);
    return it != m_watched.end() && it->second.hidden;
}

float Sightlines::opacity(const std::string& key) const {
    const auto it = m_watched.find(key);
    return it != m_watched.end() ? it->second.opacity : 1.0f;
}

} // namespace khy::ai
