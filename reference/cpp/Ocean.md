# khy/Ocean.h

An ocean surface as a sum of Gerstner (trochoidal) waves — the classic real-time ocean (GPU Gems 1 ch. 1; Tessendorf's notes). Each wave moves surface points in circles, which gives sharp crests and flat troughs like real swell, at the cost of a few sin/cos per wave.

- `struct GerstnerWave`: The same math runs on the GPU (engine/shaders/ocean.vert, with the parameters from toGpu()) and on the CPU here, so floating objects ride exactly the waves that are drawn. Dispersion is real (omega = sqrt(g k)): long waves travel faster than short ones, which is most of why it looks right.
- `class OceanWaves`: An ocean made of a few waves added together.
- `std::vector<GerstnerWave>& waves()`: The waves, to change.
- `const std::vector<GerstnerWave>& waves() const`: The waves.
- `void setWind(float speedMetresPerSecond, float directionRadians, float choppiness = 0.6f)`: Builds a swell from wind: wave heights and lengths scale with wind speed (roughly Pierson-Moskowitz), directions spread +-40 degrees.
- `glm::vec3 displacement(const glm::vec2& xz, float t) const`: Displacement of the undisturbed surface point (x, 0, z) at time t.
- `float height(const glm::vec2& xz, float t) const`: Water height at world (x, z): Gerstner moves points sideways, so this inverts that with a few fixed-point iterations (converges fast for steepness < 1).
- `float heightAndSlope(const glm::vec2& xz, float t, glm::vec2& slope) const`: The height and its slope (dh/dx, dh/dz) at (x, z) in one go: the slope comes from the waves' own derivatives at the point found for the height, not from four more height look-ups.
- `glm::vec3 normal(const glm::vec2& xz, float t) const`: Surface normal and the water's own velocity at (x, z).
- `glm::vec3 velocity(const glm::vec2& xz, float t) const`: (see normal)
- `void toGpu(std::vector<glm::vec4>& out) const`: Packed for engine/shaders/ocean.vert's push constants (7 vec4): out[0..3] = vec4(dir.x, dir.y, k = 2 pi / wavelength, amplitude) per wave, out[4] = Q per wave, out[5] = omega per wave, out[6] = phase per wave.
