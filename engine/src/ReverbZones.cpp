#include "kke/ReverbZones.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace kke {

namespace {

struct Preset {
    const char* name;
    ReverbParams params;
};

// Rough measured and textbook RT60s; wet set by ear on headphones.
const std::array<Preset, 10>& presets() {
    static const std::array<Preset, 10> list{ {
        { "outdoors", { 0.3f, 0.6f, 0.0f, 0.0f } },
        { "room", { 0.5f, 0.55f, 0.18f, 0.005f } },
        { "bathroom", { 1.1f, 0.15f, 0.35f, 0.003f } },
        { "hall", { 1.8f, 0.4f, 0.32f, 0.02f } },
        { "cathedral", { 4.5f, 0.35f, 0.45f, 0.04f } },
        { "cave", { 3.0f, 0.25f, 0.42f, 0.03f } },
        { "sewer", { 2.2f, 0.2f, 0.4f, 0.01f } },
        { "arena", { 2.6f, 0.45f, 0.3f, 0.05f } },
        { "forest", { 0.8f, 0.8f, 0.08f, 0.02f } },
        { "underwater", { 1.5f, 0.95f, 0.5f, 0.0f } },
    } };
    return list;
}

} // namespace

bool reverbPreset(const std::string& name, ReverbParams& out) {
    for (const Preset& p : presets())
        if (name == p.name) {
            out = p.params;
            return true;
        }
    return false;
}

const std::vector<std::string>& reverbPresetNames() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> n;
        for (const Preset& p : presets()) n.emplace_back(p.name);
        return n;
    }();
    return names;
}

uint32_t ReverbZones::add(ReverbZone zone) {
    zone.id = m_next++;
    m_zones.push_back(zone);
    return zone.id;
}

bool ReverbZones::remove(uint32_t id) {
    const auto it = std::find_if(m_zones.begin(), m_zones.end(), [id](const ReverbZone& z) { return z.id == id; });
    if (it == m_zones.end()) return false;
    m_zones.erase(it);
    return true;
}

float ReverbZones::weight(const ReverbZone& z, const glm::vec3& p) {
    float outside = 0.0f; // metres outside the shape
    if (z.halfExtents.x > 0.0f || z.halfExtents.y > 0.0f || z.halfExtents.z > 0.0f) {
        const glm::vec3 d = glm::max(glm::abs(p - z.centre) - z.halfExtents, glm::vec3(0.0f));
        outside = glm::length(d);
    } else {
        outside = std::max(0.0f, glm::length(p - z.centre) - z.radius);
    }
    if (outside <= 0.0f) return 1.0f;
    if (z.fade <= 0.0f || outside >= z.fade) return 0.0f;
    const float t = 1.0f - outside / z.fade;
    return t * t * (3.0f - 2.0f * t);
}

ReverbParams ReverbZones::apply(const glm::vec3& p, const ReverbParams& room, uint32_t* zoneId) const {
    const ReverbZone* best = nullptr;
    float bestWeight = 0.0f;
    for (const ReverbZone& z : m_zones) {
        const float w = weight(z, p);
        if (w <= 0.0f) continue;
        if (!best || z.priority > best->priority || (z.priority == best->priority && w >= bestWeight)) {
            best = &z;
            bestWeight = w;
        }
    }
    if (zoneId) *zoneId = best ? best->id : 0;
    if (!best) return room;
    auto mix = [bestWeight](float a, float b) { return a + (b - a) * bestWeight; };
    ReverbParams out;
    out.rt60 = mix(room.rt60, best->params.rt60);
    out.damping = mix(room.damping, best->params.damping);
    out.wet = mix(room.wet, best->params.wet);
    out.preDelay = mix(room.preDelay, best->params.preDelay);
    return out;
}

} // namespace kke
