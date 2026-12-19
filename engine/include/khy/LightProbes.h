#pragma once
// Learned from, written anew (nothing copied):
// - Majercik, Guertin, Nowrouzezahrai, McGuire 2019, "Dynamic Diffuse Global Illumination with Ray-Traced Irradiance
//   Fields" (JCGT 8(2)): probes that keep how far their rays went, the visibility weighting of the eight nearest probes.
// - Ramamoorthi, Hanrahan 2001, "An Efficient Representation for Irradiance Environment Maps" (SIGGRAPH 2001):
//   irradiance as low-order spherical harmonics.

#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// How much of a lamp's light reaches `distance` metres from it (khy::Light::falloffAt, the shaders'
// lightFalloff, the probes' lamps): (1 - (d / range)^4)^2 clamped at 0, 1 at the light and 0 at
// range (1 everywhere for range <= 0), times 1 / (1 + d^2) when inverseSquare.
inline float lampFalloff(float distance, float range, bool inverseSquare) {
    float w = 1.0f;
    if (range > 0.0f) {
        const float t = distance / range;
        w = 1.0f - t * t * t * t;
        w = w > 0.0f ? w * w : 0.0f;
    }
    return inverseSquare ? w / (1.0f + distance * distance) : w;
}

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

// What a probe ray found: whether it hit, how far and the surface's direction.
struct ProbeHit {
    bool hit = false;
    float distance = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f}; // faces the ray's origin
    glm::vec3 albedo{-1.0f};             // < 0: ProbeBakeSettings::albedo
    // The light the surface gives off itself (linear radiance: a glowing material's emissive
    // colour times its strength). It reaches the probe as it is, like the sky's; 0 for most.
    glm::vec3 emissive{0.0f};
};

// The scene the probes look at: a function that traces rays and one that gives light.
struct ProbeScene {
    // Traces a ray: what it hits within a distance.
    std::function<ProbeHit(const glm::vec3& origin, const glm::vec3& dir, float maxDistance)> trace;
    std::function<glm::vec3(const glm::vec3& dir)> sky; // radiance from the sky along dir
    glm::vec3 toSun{0.0f, 1.0f, 0.0f};                  // unit, towards the sun
    glm::vec3 sun{0.0f};                                // the sun's irradiance (colour * intensity); 0 = no sun
    // Lamps (point lights): what they put on the surfaces the rays hit
    // bounces into the probes like the sun's, with a shadow ray each.
    struct Lamp {
        glm::vec3 position{0.0f};
        glm::vec3 light{0.0f}; // colour * intensity
        float range = 0.0f;    // as khy::Light::range: 0 = everywhere, else fading to nothing there
        bool inverseSquare = false; // khy::Light::inverseSquare
        glm::vec4 cone{ 0.0f, 0.0f, 0.0f, 1.0f }; // G837: a spot's cone (khy::Light::spotCone, khy/SpotLight.h); (0, 0, 0, 1) = none
    };
    std::vector<Lamp> lamps;
    // How much glowing surfaces (ProbeHit::emissive) light the probes: 1 as they are, 0 not at all.
    float emissive = 1.0f;
    // What the geometry the rays see was gathered from (Application: probeSceneSignature). Live
    // probes measure their ray distances again (probe visibility) only when this has changed since.
    uint64_t geometry = 0;
};

// How to bake the probes: the box, the spacing and the rays.
struct ProbeBakeSettings {
    glm::vec3 min{-10.0f, 0.0f, -10.0f}, max{10.0f, 6.0f, 10.0f};
    float spacing = 2.0f;   // metres between probes (grown if the box would need more than kMaxProbes)
    int rays = 256;         // per probe, the same Fibonacci-sphere directions everywhere
    int bounces = 2;        // 1: the sky, and the sun on what the rays hit; 2+: the light on those from the probes too
    float albedo = 0.45f;   // what surfaces reflect when trace() doesn't say
    float maxDistance = 200.0f;
    // Probe visibility (ENG-F01, as DDGI does it): each probe keeps how far its rays went in every
    // direction, and a point the probe can't see (behind a wall from it) takes little of its light.
    // Here: whether the bake's bounces weigh probes so (irradiance()); the distances are always kept.
    bool visibility = true;
    static constexpr int kMaxProbes = 32 * 32 * 32;
};

// A grid of light probes that give each point soft light from around it.
class LightProbeGrid {
    friend class ProbeTransfer; // instant bounce relights m_probes and m_sunShare in place
public:
    using Coeffs = std::array<glm::vec3, 4>; // c0 (constant), c1 (y), c2 (z), c3 (x): SkySH's first four

    // Probe visibility (ENG-F01, DDGI's depth moments): every probe keeps, in an octahedral tile of
    // kDepthTile x kDepthTile texels (kDepthTexels across inside a one-texel border, as the GPU image
    // holds it), the mean distance its rays went around that texel's direction and the mean of its
    // square, both capped at depthRange(). A point farther from the probe than its rays usually got
    // in that direction is likely behind something: Chebyshev's inequality says how likely.
    static constexpr int kDepthTexels = 8;
    static constexpr int kDepthTile = kDepthTexels + 2;
    static constexpr int kDepthTileTexels = kDepthTile * kDepthTile;
    using DepthTile = std::array<glm::vec2, kDepthTileTexels>;

    // True when it has no probes.
    bool empty() const { return m_probes.empty(); }
    // How many probes there are on each axis.
    glm::ivec3 dims() const { return m_dims; }
    // The corner of the grid.
    glm::vec3 min() const { return m_min; }
    glm::vec3 cell() const { return m_cell; } // metres between neighbouring probes on each axis
    glm::vec3 max() const { return m_min + m_cell * glm::vec3(glm::max(m_dims - 1, glm::ivec3(0))); } // the far corner (the last probe)
    const std::vector<Coeffs>& probes() const { return m_probes; } // every probe's light, x fastest, then y, then z
    // How much of each probe's light came from the sun (or the moon: the key light), 0..1, directly
    // on what its rays hit or bounced on from there. Lit shaders take that part away under a cloud's
    // shadow (the living sky), so the bounce light dims with the sunlight it came from.
    const std::vector<float>& sunShares() const { return m_sunShare; }
    float sunShareAt(const glm::vec3& position) const; // trilinear, as irradiance()
    glm::vec3 probePosition(int x, int y, int z) const { return m_min + m_cell * glm::vec3(x, y, z); } // where probe (x, y, z) stands
    const Coeffs& at(int x, int y, int z) const { return m_probes[index(x, y, z)]; }                   // its light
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
    // A whole grid in one go: laid out from the settings and every probe traced, once per bounce.
    static LightProbeGrid bake(const ProbeScene& scene, const ProbeBakeSettings& settings);

    // Under the test harness (screenshots, videos, harness profiles) the live probes relight, and
    // instant bounce builds, a fixed number of probes a frame so that every run lights the same:
    // enough to go through the grid once in kHarnessSweepFrames frames, at least
    // kHarnessSliceMin and at most kHarnessSliceMax (task 159). Before, it was 64 a frame on the
    // main thread whatever the level: in walk_demo (252 probes through 3 million triangles) that
    // was 18.7 ms of every frame, 46 fps in harness profiles against 423 in play.
    static constexpr size_t kHarnessSweepFrames = 30;
    static constexpr size_t kHarnessSliceMin = 4, kHarnessSliceMax = 32;
    // How many probes one slice of work handles.
    static constexpr size_t harnessSlice(size_t probes) {
        const size_t n = (probes + kHarnessSweepFrames - 1) / kHarnessSweepFrames;
        return n < kHarnessSliceMin ? kHarnessSliceMin : (n > kHarnessSliceMax ? kHarnessSliceMax : n);
    }

    // Trilinear between the eight nearest probes (clamped to the box): what
    // engine/shaders/lighting_ubo.glsl ambientAt() gives on the GPU. With visibility
    // (useVisibility() and the grid has distances) each probe is also weighed
    // by how well it sees the point and faces it, as the shader does when
    // probes.visibility is on.
    glm::vec3 irradiance(const glm::vec3& position, const glm::vec3& normal) const;

    // Probe visibility's data (above): kDepthTileTexels per probe, in probe order; empty when the
    // grid has none (loaded from a file from before it).
    const std::vector<glm::vec2>& depthMoments() const;
    bool hasVisibility() const { return m_depth && m_depth->size() == m_probes.size() * kDepthTileTexels; } // the grid has distances
    float depthRange() const { return 1.5f * glm::length(m_cell); } // the longest distance kept (m): 1.5 cell diagonals
    // Goes up every time the distances change (the GPU copy is sent again only then).
    uint64_t depthVersion() const { return m_depthVersion; }
    // Whether irradiance() and sunShareAt() weigh by visibility (ProbeBakeSettings::visibility).
    void setUseVisibility(bool on) { m_useVisibility = on; }
    bool useVisibility() const { return m_useVisibility; } // (see setUseVisibility)
    // How much of probe `probe`'s light reaches `point` past what is between them: 1 in the open, down
    // towards 0 behind a wall (Chebyshev's bound on its distances there). 1 without visibility data.
    float visibility(size_t probe, const glm::vec3& point) const;
    // Live probes relit on a worker leave their new distances here while the grid shares them with
    // the main thread's; this applies them (call it on the grid's only owner).
    void applyPendingDepth();
    // Octahedral mapping of a unit direction to [0,1]^2 and back (the shader's octEncode/octDecode).
    static glm::vec2 octEncode(const glm::vec3& dir);
    static glm::vec3 octDecode(const glm::vec2& uv); // (and back)
    // A probe's light toward `n`: its four spherical-harmonic coefficients evaluated there (never below 0).
    static glm::vec3 evaluate(const Coeffs& c, const glm::vec3& n);

    // A small binary file (.kkprobes): dims, min, cell, then the probes.
    [[nodiscard]] bool save(const std::string& path) const;
    [[nodiscard]] bool load(const std::string& path); // false for a missing or damaged file (the grid stays as it was)

    // The same directions every bake (golden-angle spiral).
    static std::vector<glm::vec3> directions(int count);

private:
    // One probe's light from `dirs` (bakeRange's rays); `inside`: most rays start in a solid.
    // `cancel` set while it traces: it stops and `cancelled` is true (the result means nothing).
    // `distances` (dirs.size()): how far each ray went (capped at depthRange()), for the probe's visibility.
    Coeffs traceProbe(size_t i, const ProbeScene& scene, const ProbeBakeSettings& s, const std::vector<glm::vec3>& dirs, int bounce,
                      const LightProbeGrid* previous, bool& inside, float& sunShare, float* distances, const std::atomic<bool>* cancel = nullptr,
                      bool* cancelled = nullptr) const;
    // The depth tile of probe i from its rays' distances (all 0: inside a solid).
    DepthTile depthTile(const std::vector<glm::vec3>& dirs, const float* distances, bool inside);
    void storeDepth(size_t i, const DepthTile& tile); // directly, or pending while the distances are shared
    // For each texel of a depth tile, the rays that count towards it and their weights (built once per ray count).
    struct DepthGather {
        int rays = 0;
        std::array<std::vector<std::pair<uint32_t, float>>, kDepthTileTexels> texels;
    };
    std::shared_ptr<const DepthGather> m_gather;
    std::shared_ptr<std::vector<glm::vec2>> m_depth;             // kDepthTileTexels per probe; shared by copies until written
    std::vector<std::pair<uint32_t, DepthTile>> m_pendingDepth;  // written while shared (applyPendingDepth)
    std::vector<uint64_t> m_depthGeometry;                       // per probe: ProbeScene::geometry its distances were measured in
    uint64_t m_depthVersion = 0;
    bool m_useVisibility = true;
    // irradiance() and sunShareAt()'s eight weights at `position` (normal: the surface's, for the facing term).
    void weights(const glm::vec3& position, const glm::vec3* normal, std::array<size_t, 8>& probes, std::array<float, 8>& w) const;
    // directions(rays), kept: relightRange is called a probe at a time.
    std::vector<glm::vec3> m_dirs;
    // A probe's place in m_probes (x fastest, then y, then z).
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

} // namespace khy
