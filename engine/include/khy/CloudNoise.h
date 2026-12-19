#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// The noise the volumetric clouds are cut from (the living sky, engine/shaders/lighting_ubo.glsl
// cloudVolumeDensity). Two tileable 3D textures, the layout of Andrew Schneider's
// "Real-time volumetric cloudscapes" (GPU Pro 7, Guerrilla's Nubis) as written by
// diharaw/volumetric-clouds (MIT, Dihara Wijetunga; src/shader/noise.glsl and the
// shape/detail noise compute shaders), ported to C++ so the engine makes them once
// on the CPU instead of in a compute pass:
//   shape  (RGBA8, kCloudShapeSize^3): r = Perlin-Worley (billowy Perlin dilated by
//          Worley), g, b, a = Worley FBM at 4, 8 and 16 cells per tile. The big
//          shapes, and the weather map (where clouds are) as a slow slice of it.
//   detail (RGBA8, kCloudDetailSize^3): r, g, b = Worley FBM at 8, 16, 32 cells,
//          a = 1. Erodes the edges: wisps underneath, billows on top.
// Both wrap at every face: uvw and uvw + 1 give the same value.
inline constexpr int kCloudShapeSize = 128;
inline constexpr int kCloudDetailSize = 32;

glm::vec4 cloudShapeNoiseAt(const glm::vec3& uvw);  // 0..1 each
glm::vec4 cloudDetailNoiseAt(const glm::vec3& uvw); // 0..1 each, a = 1

// size^3 texels, RGBA8, x fastest; made on every hardware thread.
std::vector<uint8_t> makeCloudShapeNoise(int size = kCloudShapeSize);
std::vector<uint8_t> makeCloudDetailNoise(int size = kCloudDetailSize); // (as makeCloudShapeNoise)

} // namespace khy
