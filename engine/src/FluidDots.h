#pragma once

// The GL tier's liquid (FluidSurfaceRenderer there): WebGL2 and GLES 3.0 have no compute, so instead of the blurred
// screen-space surface each particle is drawn as a lit sphere impostor. This is what each one looks like.

#include "kke/FluidSurface.h"
#include "kke/SphereImpostors.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace kke {

// `out`: one sphere for each of the first `depthCount` particles (the rest are buried inside clear water, where nothing
// outside can see them). Opaque liquids keep their colour and glow. Clear water has no see-through here: water blue,
// tinted towards `color` by `glow`, and white by `foam`.
inline void fluidDots(const FluidSurfaceRenderer::Settings& settings, const std::vector<FluidSurfaceRenderer::Particle>& particles, size_t depthCount,
                      std::vector<SphereImpostorRenderer::Sphere>& out) {
    out.resize(std::min(depthCount, particles.size()));
    const glm::vec3 water(0.16f, 0.42f, 0.58f), white(0.93f, 0.96f, 0.98f); // sRGB
    for (size_t i = 0; i < out.size(); ++i) {
        const FluidSurfaceRenderer::Particle& p = particles[i];
        SphereImpostorRenderer::Sphere& s = out[i];
        s.center = p.center;
        s.radius = p.radius;
        if (settings.clearWater) {
            const glm::vec3 tinted = glm::mix(water, p.color, std::clamp(p.glow, 0.0f, 1.0f));
            s.color = glm::mix(tinted, white, std::clamp(p.foam, 0.0f, 1.0f));
            s.glow = 0.0f;
            s.roughness = 0.2f;
        } else {
            s.color = p.color;
            s.glow = p.glow;
            s.roughness = 0.35f;
        }
    }
}

} // namespace kke
