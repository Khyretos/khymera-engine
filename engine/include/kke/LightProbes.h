#pragma once

#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace kke {

// Light probes with baking (ENG-F15, docs/RENDERING_PRINCIPLES.md "Light
// probes"): a box of points, each holding the light that reaches it from
// every direction as first-order spherical harmonics in SkySH's convention
// (coefficients already convolved with the clamped cosine and divided by
// pi, so irradiance(n) * albedo is the diffuse light a surface facing n
// gets). Lit shaders use it in place of the sky's ambient inside the box:
// under a roof the sky's blue goes, beside a sunlit wall its bounce comes.
//
// Baked on the CPU by tracing rays from every probe through what the
// caller's trace() sees (the engine passes the physics world: collision
// shapes stand in for the scene). A ray that escapes brings the sky's
// light; one that hits brings that surface's light: the sun on it (with a
// shadow ray) plus, from the second bounce on, the light the previous
// bounce's probes found there (sky included), times the surface's albedo. Stable by construction: the same
// directions every bake, no noise, nothing blended over frames.

struct ProbeHit {
    bool hit = false;
    float distance = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f}; // faces the ray's origin
    glm::vec3 albedo{-1.0f};             // < 0: ProbeBakeSettings::albedo
};

struct ProbeScene {
    std::function<ProbeHit(const glm::vec3& origin, const glm::vec3& dir, float maxDistance)> trace;
    std::function<glm::vec3(const glm::vec3& dir)> sky; // radiance from the sky along dir
    glm::vec3 toSun{0.0f, 1.0f, 0.0f};                  // unit, towards the sun
    glm::vec3 sun{0.0f};                                // the sun's irradiance (colour * intensity); 0 = no sun
    // Lamps (point lights): what they put on the surfaces the rays hit
    // bounces into the probes like the sun's, with a shadow ray each.
    struct Lamp {
        glm::vec3 position{0.0f};
        glm::vec3 light{0.0f}; // colour * intensity
        float range = 0.0f;    // as kke::Light::range: 0 = everywhere, else fading to nothing there
    };
    std::vector<Lamp> lamps;
};

struct ProbeBakeSettings {
    glm::vec3 min{-10.0f, 0.0f, -10.0f}, max{10.0f, 6.0f, 10.0f};
    float spacing = 2.0f;   // metres between probes (grown if the box would need more than kMaxProbes)
    int rays = 256;         // per probe, the same Fibonacci-sphere directions everywhere
    int bounces = 2;        // 1: the sky, and the sun on what the rays hit; 2+: the light on those from the probes too
    float albedo = 0.45f;   // what surfaces reflect when trace() doesn't say
    float maxDistance = 200.0f;
    static constexpr int kMaxProbes = 32 * 32 * 32;
};

class LightProbeGrid {
public:
    using Coeffs = std::array<glm::vec3, 4>; // c0 (constant), c1 (y), c2 (z), c3 (x): SkySH's first four

    bool empty() const { return m_probes.empty(); }
    glm::ivec3 dims() const { return m_dims; }
    glm::vec3 min() const { return m_min; }
    glm::vec3 cell() const { return m_cell; } // metres between neighbouring probes on each axis
    glm::vec3 max() const { return m_min + m_cell * glm::vec3(glm::max(m_dims - 1, glm::ivec3(0))); }
    const std::vector<Coeffs>& probes() const { return m_probes; }
    // How much of each probe's light came from the sun (or the moon: the key light), 0..1, directly
    // on what its rays hit or bounced on from there. Lit shaders take that part away under a cloud's
    // shadow (the living sky), so the bounce light dims with the sunlight it came from.
    const std::vector<float>& sunShares() const { return m_sunShare; }
    float sunShareAt(const glm::vec3& position) const; // trilinear, as irradiance()
    glm::vec3 probePosition(int x, int y, int z) const { return m_min + m_cell * glm::vec3(x, y, z); }
    const Coeffs& at(int x, int y, int z) const { return m_probes[index(x, y, z)]; }
    // Probes inside solid geometry (most of their rays start in it); their
    // light is their valid neighbours' average.
    int invalidProbes() const { return m_invalid; }

    // The grid for these settings, nothing baked yet (every probe dark).
    static LightProbeGrid layout(const ProbeBakeSettings& settings);
    // Bakes probes [first, first + count) of this grid with bounce `bounce`
    // (0-based; bounce > 0 reads `previous` for the light at hits). Split
    // over frames by the engine; bake() does it all at once.
    void bakeRange(const ProbeScene& scene, const ProbeBakeSettings& settings, int bounce, const LightProbeGrid* previous, size_t first,
                   size_t count);
    // After the last range of a bounce: fills probes found inside geometry from their neighbours.
    void finishBounce();
    // Live probes (ENG-F01, docs/RENDERING_PRINCIPLES.md "Live light probes"):
    // traces probes [first, first + count) again with the scene as it is now
    // and moves each a step towards what it found: keep 0.9 keeps 90% of the
    // old light. The light at the rays' hits comes from this grid itself, so
    // every sweep adds a bounce (as DDGI does). A probe now inside a solid
    // takes its neighbours' average. `cancel` (a worker's): checked between
    // rays; once set, the probe being traced is left as it was and the call
    // returns. Returns how many probes it relit.
    size_t relightRange(const ProbeScene& scene, const ProbeBakeSettings& settings, size_t first, size_t count, float keep,
                        const std::atomic<bool>* cancel = nullptr);
    static LightProbeGrid bake(const ProbeScene& scene, const ProbeBakeSettings& settings);

    // Trilinear between the eight nearest probes (clamped to the box):
    // what shaders/lighting_ubo.glsl probeIrradiance() gives on the GPU.
    glm::vec3 irradiance(const glm::vec3& position, const glm::vec3& normal) const;
    static glm::vec3 evaluate(const Coeffs& c, const glm::vec3& n);

    // A small binary file (.kkprobes): dims, min, cell, then the probes.
    bool save(const std::string& path) const;
    bool load(const std::string& path);

    // The same directions every bake (golden-angle spiral).
    static std::vector<glm::vec3> directions(int count);

private:
    // One probe's light from `dirs` (bakeRange's rays); `inside`: most rays start in a solid.
    // `cancel` set while it traces: it stops and `cancelled` is true (the result means nothing).
    Coeffs traceProbe(size_t i, const ProbeScene& scene, const ProbeBakeSettings& s, const std::vector<glm::vec3>& dirs, int bounce,
                      const LightProbeGrid* previous, bool& inside, float& sunShare, const std::atomic<bool>* cancel = nullptr,
                      bool* cancelled = nullptr) const;
    // directions(rays), kept: relightRange is called a probe at a time.
    std::vector<glm::vec3> m_dirs;
    size_t index(int x, int y, int z) const {
        return static_cast<size_t>(x) + static_cast<size_t>(m_dims.x) * (static_cast<size_t>(y) + static_cast<size_t>(m_dims.y) * static_cast<size_t>(z));
    }
    glm::ivec3 m_dims{0};
    glm::vec3 m_min{0.0f}, m_cell{1.0f};
    std::vector<Coeffs> m_probes;
    std::vector<float> m_sunShare; // per probe, 0..1 (sunShares())
    std::vector<uint8_t> m_inside; // 1 = inside geometry this bounce
    int m_invalid = 0;
};

} // namespace kke
