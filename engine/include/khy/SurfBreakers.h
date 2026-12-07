#pragma once

#include "khy/Mesh.h"
#include "khy/SurfWave.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// The breaking waves' own surface (G370): a ribbon along each crest near the camera, its cross-section the wave's
// profile (khy/SurfWave.h) with the face steepened into a wall and the lip thrown forward over it as a thin sheet
// that curls down (a barrel), whitewater foam where it has broken. A height field cannot fold over itself, so the
// sea's grid carries the swell and this layer carries the breakers, drawn by the same water shader
// (engine/shaders/ocean.vert's breaker mode: colour.b = -1, colour.g = foam, the vertex normal = the sheet's).
// Positions are world x and z, y the height above the sea level (the swell is added on the GPU).
// How finely the ribbons are built (the look itself is the spot's: SurfBreak::lipCurl and faceWall).
struct SurfBreakerSettings {
    float radius = 140.0f;     // m round the camera: crests (and parts of crests) farther are not built
    float column = 1.5f;       // m between cross-sections along the crest
    int profileRows = 22;      // points across the wave, back to front
    int curlRows = 10;         // points along the thrown lip
    int sprayPerSecond = 1500; // most spray puffs a second over all the breakers (docs/SURF.md: the phone gets half)
};

// What one build made.
struct SurfBreakerStats {
    int crests = 0, columns = 0;
    size_t vertices = 0, triangles = 0;
};

// Builds the ribbons for time t round the camera into vertices/indices (cleared first).
SurfBreakerStats buildSurfBreakers(const SurfWaves& waves, double t, const glm::vec3& camera, const SurfBreakerSettings& settings,
                                   std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);

// A puff of spray to emit (khy::ParticleEffects draws it): off the lip's edge as it throws, and up where it lands.
struct SurfSpray {
    glm::vec3 position{ 0.0f }, velocity{ 0.0f };
    float radius = 0.4f;
};
// The spray of the frame from t - dt to t round the camera, by the spot's SurfBreak::spray; the same frames give
// the same puffs (from a hash of the time), whoever emits them.
void surfSpray(const SurfWaves& waves, double t, float dt, const glm::vec3& camera, const SurfBreakerSettings& settings,
               std::vector<SurfSpray>& out);

} // namespace khy
