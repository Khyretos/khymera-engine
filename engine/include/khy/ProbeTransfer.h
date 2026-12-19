#pragma once

#include "khy/LightProbes.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace khy {

// Instant bounce (ENG-F01, docs/RENDERING_PRINCIPLES.md "Instant bounce"): light probes relit
// in full every frame from what their rays saw once, instead of tracing the rays again.
//
// Built once for a grid and the static level: every probe traces its rays as a bake does and
// keeps what each ray hit, merged into surface patches (a piece of floor or wall about
// patchSize across, with its colour, glow, normal and a few points on it) and, for the rays that
// escaped, which part of the sky they see. After that a frame only does sums: the sun and the
// lamps light each patch (their shadows tested once and kept while the light stands still), each
// patch takes the bounce light from the probes around it, and each probe adds up its patches and
// its sky. A lamp switched on, the sun moving or a mood's sky changing lights the probes in the
// next frame; every frame adds one more bounce, as the live probes do.
//
// The idea is the one real-time radiosity middleware has used since the 2000s (Enlighten,
// Martin & Einarsson, "A Real Time Radiosity Architecture for Video Games", SIGGRAPH 2010
// course; Lightsprint's precomputed "Fireball"): precompute how light goes between surfaces of
// the static level, relight it cheaply. Written here from those descriptions, no code taken.
//
// What it can't see: geometry that moves after the build (a door, a knocked-down wall). The
// engine builds it again once the level has held still (Application), and the live probes stay
// the mode for levels that change all the time.
struct ProbeTransferSettings {
    float patchSize = 1.0f;     // metres: hits closer than this (on the same side) share a patch
    int shadowSamples = 4;      // points per patch the sun and lamp shadows are tested at
    float sunTurnDegrees = 0.5f; // the sun's shadows are tested again once it has turned this much
    // Shadow rays one update may spend testing the sun again after it turned (a day going by): the
    // patches are done a slice at a time, so the shadows sweep along in a few frames. 0 = no limit.
    int sunRayBudget = 4096;
    // Metres a lamp may move before its shadows are traced again (a torch in a walking hand moves
    // every frame). Below it only the light is weighed again at the new place, with the shadows
    // last traced: no rays. The bounce light the probes carry is soft (cells of metres), so a
    // shadow a few centimetres late does not show. 0 = trace again on every move.
    float lampMoveTolerance = 0.25f;
};

// Instant bounce: light probes that react at once when a light changes.
class ProbeTransfer {
// Builds it for a grid, by tracing the probes' rays.
public:
    // Traces the rays of every probe of `grid` (as LightProbeGrid::bake with `settings`) through
    // `scene` and keeps what they hit. The grid's light is not touched.
    static ProbeTransfer build(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& settings,
                               const ProbeTransferSettings& transfer = {});
    // The same split over frames (the engine's way: the rays read the physics world, so they run
    // on the main thread): begin(), then buildMore() until it returns true. Until then empty().
    void begin(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& settings, const ProbeTransferSettings& transfer = {});
    bool buildMore(const LightProbeGrid& grid, const ProbeScene& scene, size_t probes); // traces up to `probes` more probes; true once built
    [[nodiscard]] bool building() const { return m_next < m_buildProbes; } // begun and not finished
    // 0..1 through the build (1 when not building).
    float buildProgress() const { return m_buildProbes ? static_cast<float>(m_next) / static_cast<float>(m_buildProbes) : 1.0f; }

    // True when it has nothing.
    bool empty() const { return m_sky.empty() || building(); }
    // Whether it was built for this grid's layout (the same box and probes).
    bool matches(const LightProbeGrid& grid) const;
    // ProbeScene::geometry it was built in.
    uint64_t geometry() const { return m_geometry; }

    // Relights every probe of `grid` (which must match()) with the scene's lights and sky as they
    // are now; the bounce light on the patches comes from `grid` as it is (the last update), so
    // each update adds a bounce. Shadow rays go through scene.trace only for lights that moved.
    void update(LightProbeGrid& grid, const ProbeScene& scene);

    // Numbers for probes.info() and the docs.
    size_t patches() const { return m_patches.size(); }
    size_t links() const { return m_links.size(); }        // probe-to-patch links
    size_t bytes() const;                                  // what it holds in memory
    size_t lastShadowRays() const { return m_lastRays; }  // shadow rays the last update traced
    // Whether the sun's shadows are still being tested again after it turned (a slice a frame).
    bool sunCatchingUp() const { return m_sunNext < m_patches.size(); }

private:
    // A small piece of surface the probes' rays hit: where, which way, its colour and glow, and its shadow points.
    struct Patch {
        glm::vec3 position{0.0f}; // the mean of its hits
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        glm::vec3 albedo{0.0f};
        glm::vec3 emissive{0.0f};
        uint32_t firstSample = 0, samples = 0; // m_samples[firstSample, +samples)
        std::array<uint32_t, 8> probes{};      // the grid's eight probes around it (bounce light), and their weights
        std::array<float, 8> weights{};
    };
    // A probe sees a patch: how much of each of its coefficients the patch's light gives.
    struct Link {
        uint32_t patch = 0;
        std::array<float, 4> y{}; // the patch's share of each of the probe's four coefficients (SH basis x solid angle)
    };
    // One lamp's shadows on the patches, kept until it moves.
    struct LampShadow {
        glm::vec3 position{0.0f}; // where its shadows were traced
        glm::vec3 weighedAt{0.0f}; // where `lit` was last weighed (the lamp's place in the last update)
        float range = -1.0f;
        bool inverseSquare = false;
        // Patches in its reach and not behind it, with a bit per sample point: set where the lamp
        // was seen (or not tested: facing away or out of reach then), clear where a ray was blocked.
        std::vector<std::pair<uint32_t, uint16_t>> seen;
        std::vector<std::pair<uint32_t, float>> lit; // the patches it lights, and how much of each it sees
    };
    struct Building { // a patch while its hits are gathered
        glm::vec3 position{0.0f}, normal{0.0f}, albedo{0.0f}, emissive{0.0f};
        float count = 0.0f;
        std::vector<glm::vec3> samples;
    };
    // A probe inside a solid: its light is grown from these neighbours' mean.
    struct Fill {
        uint32_t probe = 0;
        uint32_t first = 0, count = 0; // m_fillFrom[first, +count): the probes its light is the mean of
    };

    // Patch::probes and weights from the grid (its bounce light, weighed as irradiance() does at the patch).
    static void weigh(const LightProbeGrid& grid, Patch& p);
    // Shadow tests: how much of patch p the sun reaches (0..1) along toSun, or a lamp at `at`.
    float sunSeen(const ProbeScene& scene, uint32_t p, const glm::vec3& toSun, size_t& rays) const;
    // A lamp at `at`: traced (seen gets the sample points it reaches) or weighed with `seen` from
    // an earlier trace (no rays).
    float lampSeen(const ProbeScene& scene, uint32_t p, const glm::vec3& at, float range, bool inverseSquare, size_t& rays, uint16_t& seen) const;
    // A lamp's light on patch p from its sample points' `seen` bits only (no rays).
    float lampWeigh(uint32_t p, const glm::vec3& at, float range, bool inverseSquare, uint16_t seen) const;

    glm::ivec3 m_dims{0};
    glm::vec3 m_min{0.0f}, m_cell{1.0f};
    uint64_t m_geometry = 0;
    float m_maxDistance = 200.0f;
    float m_patchReach = 1.0f; // patchSize: how far a patch's points are from its middle, about
    float m_sunTurnDegrees = 0.5f;
    int m_sunRayBudget = 4096;
    float m_lampMoveTolerance = 0.25f;
    bool m_weightsVisibility = false; // whether Patch::weights were made with probe visibility
    int m_rays = 0;
    std::vector<glm::vec3> m_dirs;
    std::vector<Patch> m_patches;
    std::vector<glm::vec3> m_samples;          // points on the patches, for shadow rays
    std::vector<uint32_t> m_probeLinks;        // probes + 1 offsets into m_links
    std::vector<Link> m_links;
    std::vector<std::array<float, 36>> m_sky;  // per probe: 4 x 9, its coefficients from the sky's nine (escaped rays only)
    std::vector<uint8_t> m_inside;             // per probe: most rays start in a solid
    std::vector<Fill> m_fills;                 // inside probes, in the order their light is grown in
    std::vector<uint32_t> m_fillFrom;
    // While it is built (begin / buildMore).
    ProbeBakeSettings m_bake;
    float m_patchSize = 1.0f;
    uint32_t m_maxSamples = 4;
    size_t m_next = 0, m_buildProbes = 0;
    std::vector<Building> m_building;
    std::unordered_map<uint64_t, uint32_t> m_byKey; // patch key -> m_building index
    void finishBuild(const LightProbeGrid& grid); // the gathered hits become patches, links and fills
    // Cached shadows.
    std::vector<float> m_sunSeen; // per patch
    glm::vec3 m_sunDir{0.0f};     // what m_sunSeen was tested along (0: never)
    glm::vec3 m_sunTarget{0.0f};  // a test in progress (sunCatchingUp)
    std::vector<float> m_sunNew;
    size_t m_sunNext = 0;
    std::vector<LampShadow> m_lamps; // by the scene's lamp index
    // Per update, kept to save the allocations.
    std::vector<glm::vec3> m_light, m_sunLight, m_rad;
    std::vector<float> m_sunLuma;
    size_t m_lastRays = 0;
};

} // namespace khy
