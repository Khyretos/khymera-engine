#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// An ocean surface as a sum of Gerstner (trochoidal) waves — the classic
// real-time ocean (GPU Gems 1 ch. 1; Tessendorf's notes). Each wave moves
// surface points in circles, which gives sharp crests and flat troughs
// like real swell, at the cost of a few sin/cos per wave.
//
// The same math runs on the GPU (engine/shaders/ocean.vert, with the parameters
// from toGpu()) and on the CPU here, so floating objects ride exactly the
// waves that are drawn. Dispersion is real (omega = sqrt(g k)): long waves
// travel faster than short ones, which is most of why it looks right.
struct GerstnerWave {
    glm::vec2 direction{1.0f, 0.0f};  // normalized travel direction
    float wavelength = 10.0f;         // metres
    float amplitude = 0.3f;           // metres
    float steepness = 0.5f;           // 0 = sine wave .. 1 = sharp crest (keep sum over waves < 1)
    float phase = 0.0f;
};

// An ocean made of a few waves added together.
class OceanWaves {
public:
    // 4 waves: what fits in the 128 bytes of push constants every Vulkan
    // device guarantees (engine/shaders/ocean.vert), so CPU and GPU match exactly.
    static constexpr int kMaxWaves = 4;

    OceanWaves();                          // a pleasant default swell
    // The waves, to change.
    std::vector<GerstnerWave>& waves() { return m_waves; }
    // The waves.
    const std::vector<GerstnerWave>& waves() const { return m_waves; }
    float seaLevel = 0.0f;
    // How fast the waves travel, times their deep-water speed (1 = the open sea's).
    // A river's mesh waves stand in for ripples shorter than it can draw, which
    // travel slower (ScriptWater sets it); 0 = the pattern stands still.
    float speed = 1.0f;

    // Builds a swell from wind: wave heights and lengths scale with wind
    // speed (roughly Pierson-Moskowitz), directions spread +-40 degrees.
    void setWind(float speedMetresPerSecond, float directionRadians, float choppiness = 0.6f);

    // Displacement of the undisturbed surface point (x, 0, z) at time t.
    glm::vec3 displacement(const glm::vec2& xz, float t) const;
    // Water height at world (x, z): Gerstner moves points sideways, so this
    // inverts that with a few fixed-point iterations (converges fast for
    // steepness < 1).
    float height(const glm::vec2& xz, float t) const;
    // The height and its slope (dh/dx, dh/dz) at (x, z) in one go: the slope comes from the waves' own
    // derivatives at the point found for the height, not from four more height look-ups.
    float heightAndSlope(const glm::vec2& xz, float t, glm::vec2& slope) const;
    // Surface normal and the water's own velocity at (x, z).
    glm::vec3 normal(const glm::vec2& xz, float t) const;
    glm::vec3 velocity(const glm::vec2& xz, float t) const; // (see normal)

    // Packed for engine/shaders/ocean.vert's push constants (7 vec4):
    // out[0..3] = vec4(dir.x, dir.y, k = 2 pi / wavelength, amplitude) per wave,
    // out[4] = Q per wave, out[5] = omega per wave, out[6] = phase per wave.
    void toGpu(std::vector<glm::vec4>& out) const;

private:
    std::vector<GerstnerWave> m_waves;
};

} // namespace khy
