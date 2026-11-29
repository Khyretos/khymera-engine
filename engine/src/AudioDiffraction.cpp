// Credit: see khy/AudioDiffraction.h.
#include "khy/AudioDiffraction.h"

#include <algorithm>
#include <cmath>

namespace khy {

float maekawaLossDb(float delta, float hz) {
    const float lambda = 343.0f / std::max(hz, 1.0f);
    const float n = 2.0f * std::max(delta, 0.0f) / lambda;
    return std::min(10.0f * std::log10(3.0f + 20.0f * n), 24.0f);
}

float diffractionGain(float delta, float hz) { return std::pow(10.0f, -maekawaLossDb(delta, hz) / 20.0f); }

float diffractionTransmission(float delta) { return diffractionGain(delta, 500.0f); }

DiffractionPath findDiffractionEdge(const glm::vec3& listener, const glm::vec3& source,
                                    const std::function<bool(const glm::vec3& from, const glm::vec3& to, glm::vec3& hit)>& blocked) {
    DiffractionPath best;
    glm::vec3 hit;
    if (!blocked(listener, source, hit)) return best; // nothing to bend round
    const glm::vec3 line = source - listener;
    const float direct = glm::length(line);
    if (direct < 1e-3f) return best;
    const glm::vec3 dir = line / direct;
    // Sideways and up, square to the line (straight up when it is level).
    glm::vec3 side = glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f));
    if (glm::length(side) < 1e-3f) side = glm::vec3(1.0f, 0.0f, 0.0f);
    side = glm::normalize(side);
    const glm::vec3 up = glm::normalize(glm::cross(side, dir));
    const glm::vec3 ways[3] = { side, -side, up };
    const float steps[4] = { 0.5f, 1.0f, 2.0f, 4.0f };
    glm::vec3 ignored;
    for (const glm::vec3& w : ways) {
        for (float k : steps) {
            const glm::vec3 p = hit - dir * 0.05f + w * k; // just in front of the face, so the way back to it is clear
            if (blocked(listener, p, ignored) || blocked(p, source, ignored)) continue;
            const float len = glm::length(p - listener) + glm::length(source - p);
            if (!best.found || len < best.pathLength) {
                best.found = true;
                best.via = p;
                best.pathLength = len;
            }
            break; // further out this way is only longer
        }
    }
    if (best.found) best.transmission = diffractionTransmission(best.pathLength - direct);
    return best;
}

} // namespace khy
