#version 450
// Screen-space fluid, clear water (khy::FluidSurfaceRenderer, Settings::clearWater):
// every particle's sphere added up, front and back alike: how much water
// each pixel looks through (r, metres) and how much of it is foam (g).
layout(location = 0) in vec3 fragCenter;
layout(location = 1) in vec3 fragColor;
layout(location = 2) in vec3 fragParams;   // radius, glow, foam
layout(location = 3) in vec2 fragCorner;
layout(location = 0) out vec2 outThickness;
layout(push_constant) uniform PC { vec4 params; } pc; // x = water volume a particle stands for (0 = its sphere's), y = 1: soft blobs

void main() {
    float r2 = dot(fragCorner, fragCorner); // in radii; the quad reaches 2
    float radius = fragParams.x;
    float sphere = 4.18879 * radius * radius * radius;
    float volume = pc.params.x > 0.0 ? pc.params.x : sphere;
    float t;
    if (pc.params.y > 0.5) {
        // A soft blob: a Gaussian out to twice the radius (sigma 0.8
        // radius), holding the same water as the sphere. Neighbours' blobs
        // overlap smoothly, so the water's colour has no ball outlines.
        if (r2 > 4.0) discard;
        const float s2 = 0.64; // sigma^2 in radii^2
        float norm = volume / (6.2831853 * s2 * radius * radius * (1.0 - exp(-4.0 / (2.0 * s2))));
        t = norm * exp(-r2 / (2.0 * s2));
    } else {
        if (r2 > 1.0) discard;
        // The sphere's chord here, scaled so the spheres together hold the
        // particles' water (they overlap: drawn bigger than the spacing).
        t = 2.0 * radius * sqrt(1.0 - r2) * (volume / sphere);
    }
    outThickness = vec2(t, t * clamp(fragParams.z, 0.0, 1.0));
}
