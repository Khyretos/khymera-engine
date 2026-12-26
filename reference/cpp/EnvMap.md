# khy/EnvMap.h

Learned from, written anew (nothing copied): Karis 2013, "Real Shading in Unreal Engine 4" (SIGGRAPH 2013, Physically Based Shading course): GGX importance sampling of the half vector, prefiltered environment levels per roughness. Walter, Marschner, Li, Torrance 2007, "Microfacet Models for Refraction through Rough Surfaces" (EGSR 2007): GGX.

- `class EnvMap`: Level i is levelWidth(i) x levelWidth(i) / 2 RGB texels, rows from the zenith down, for perceptual roughness levelRoughness(i); level 0 is the radiance itself.
- `static EnvMap prefilter(const std::function<glm::vec3(const glm::vec3&)>& radiance, int width = kWidth, int levels = kLevels, int samples = 256, unsigned maxThreads = 8)`: Makes the sky's reflections from a function that gives the light in a direction.
- `static float levelRoughness(int level, int levels)`: The perceptual roughness of a level, level / (levels - 1).
- `int levelCount() const`: How many levels it has.
- `int levelWidth(int level) const`: Texels across a level (half as many down).
- `const std::vector<glm::vec3>& level(int level) const`: Returns the vector of radiance samples for a specific level.
- `glm::vec3 texel(int level, int x, int y) const`: Gets the radiance value at a specific texel (x, y) within a level.
- `glm::vec3 sample(int level, const glm::vec3& dir) const`: Samples the environment map towards dir using bilinear interpolation, wrapping around the horizon and clamped at the poles.
- `std::vector<uint16_t> toHalfRgba() const`: Converts every level to a vector of RGBA half floats (alpha 1), with level 0 first.
- `glm::vec2 hammersley(uint32_t i, uint32_t count)`: Generates a point i of `count` of the Hammersley set in [0, 1)^2: (i / count, i's bits mirrored).
- `glm::vec3 importanceSampleGGX(const glm::vec2& xi, const glm::vec3& n, float alpha)`: Samples a GGX half vector around n for the random pair xi, alpha = roughness squared.
- `glm::vec3 envBRDFApprox(const glm::vec3& specularColor, float roughness, float NdotV)`: The split sum's second factor, Karis's analytic fit: what a surface of this specular colour and perceptual roughness reflects of an environment, seen at NdotV.
