#pragma once

#include <glm/glm.hpp>

#include <functional>

namespace kke {

// Sound bending round edges (ENG-F41, docs/AUDIO.md "Diffraction"): a sound
// hidden behind a pillar, a car or a corner without a door is heard round
// the obstacle's nearest edge, quieter and duller the further the way round
// is than the straight line. Maekawa's barrier formula (1968): the edge
// costs 10 log10(3 + 20 N) dB, N = 2 delta / lambda the Fresnel number of
// the extra path delta; 5 dB right at the shadow line, ~20 dB a metre
// round at 500 Hz, more for highs (shorter waves), so walls muffle by
// their material and edges by their geometry.

// Maekawa's loss in dB for an extra path of `delta` metres at `hz` (capped
// at 24 dB, the usual limit for a single edge).
float maekawaLossDb(float delta, float hz);
// The amplitude (0..1) round an edge at `hz`.
float diffractionGain(float delta, float hz);
// What the mixer's transmission means for a way round an edge: the gain at
// 500 Hz (the mixer's low-pass then takes the highs, as for walls).
float diffractionTransmission(float delta);

// A path sound takes around an edge: whether one was found and where.
struct DiffractionPath {
    bool found = false;
    glm::vec3 via{0.0f};     // the edge point the sound bends round
    float pathLength = 0.0f; // listener -> via -> source
    float transmission = 0.0f;
};

// The shortest way round whatever blocks listener -> source: from where the
// straight line first hits (`blocked` returns that point), points to the
// left, right and above it at 0.5, 1, 2 and 4 m out, the first that both
// ends see. `blocked(from, to, hit)` = true and the first hit when
// something is in the way. At most 2 + 3 x 4 x 2 = 26 queries.
DiffractionPath findDiffractionEdge(const glm::vec3& listener, const glm::vec3& source,
                                    const std::function<bool(const glm::vec3& from, const glm::vec3& to, glm::vec3& hit)>& blocked);

} // namespace kke
