#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Authored reverb zones (ENG-F42, docs/AUDIO.md "Reverb zones"): places a
// level designer says sound a certain way (a cathedral, a sewer pipe, under
// water), whatever the ray-traced room probe (khy/RoomAcoustics.h) hears.
// Inside a zone its reverb replaces the probe's; across its `fade` margin
// the two blend, so walking in glides. Where zones overlap, the higher
// priority wins (then the later one). Pure logic: AudioModule applies it.
struct ReverbParams {
    float rt60 = 0.3f;     // s to die away by 60 dB
    float damping = 0.5f;  // 0..1: how fast the tail loses its highs
    float wet = 0.0f;      // 0..~0.6: reverb level (0 = none)
    float preDelay = 0.0f; // s before the first reflections
};

// The named presets; false for an unknown name.
bool reverbPreset(const std::string& name, ReverbParams& out);
const std::vector<std::string>& reverbPresetNames(); // every preset's name ("outdoors", "room"...)

// A reverb zone: its place, size and sound.
struct ReverbZone {
    uint32_t id = 0;
    glm::vec3 centre{0.0f};
    glm::vec3 halfExtents{0.0f}; // a box (axis aligned) when > 0 ...
    float radius = 0.0f;         // ... else a sphere
    float fade = 2.0f;           // m outside the shape over which it fades out
    ReverbParams params;
    int priority = 0;
};

// The reverb zones of a level.
class ReverbZones {
public:
    uint32_t add(ReverbZone zone); // returns its id
    bool remove(uint32_t id); // false when there is no such zone
    void clear() { m_zones.clear(); } // removes them all
    size_t size() const { return m_zones.size(); } // zones now

    // How much `zone` holds a listener at `p`: 1 inside, falling to 0 at
    // `fade` metres outside.
    static float weight(const ReverbZone& zone, const glm::vec3& p);
    // The reverb at `p`: the strongest zone's (priority first) blended over `room` by its weight.
    ReverbParams apply(const glm::vec3& p, const ReverbParams& room, uint32_t* zoneId = nullptr) const;

private:
    std::vector<ReverbZone> m_zones;
    uint32_t m_next = 1;
};

} // namespace khy
