#pragma once

#include "khy/Ktx2.h"

#include <cstdint>
#include <vector>

namespace khy {

// BC7 block compression (ENG-F60), with bc7enc (MIT / public domain,
// third_party/bc7enc): 8 bits a texel instead of RGBA8's 32, sampled by the
// GPU as it is, colour and alpha alike. Cooked offline by khy_texcook;
// the decoder is the fallback on a GPU without BC formats.

// One RGBA8 level -> its BC7 blocks (ktx2::levelSize bytes). Edge blocks
// of a size that isn't a multiple of 4 repeat the last row and column.
// `perceptual` weighs the error for colour (sRGB) rather than data.
// threads 0 = every core.
std::vector<uint8_t> encodeBc7(const uint8_t* rgba, uint32_t width, uint32_t height, bool perceptual, unsigned threads = 0);
// BC7 blocks of one level -> RGBA8 (width * height * 4 bytes).
void decodeBc7(const uint8_t* blocks, uint32_t width, uint32_t height, uint8_t* rgba);

// An image as khy::Texture would make it (buildMipChainRgba8: the same
// mips and cutout fix), every level BC7: what khy_texcook writes.
ktx2::Image cookBc7(const uint8_t* rgba, uint32_t width, uint32_t height, bool srgb, unsigned threads = 0);
// ASTC (ENG-F60), with Arm's astc-encoder (Apache-2.0, third_party/astcenc):
// the format phones sample natively (and most lack BC7). `block` 4 (4x4,
// 8 bits a texel, near BC7's quality) or 6 (6x6, 3.56 bits: half the size,
// softer). Same layout rules as encodeBc7. `quality` 0..100 (astcenc's
// presets: 10 fast, 60 thorough).
std::vector<uint8_t> encodeAstc(const uint8_t* rgba, uint32_t width, uint32_t height, uint32_t block, bool srgb, float quality = 60.0f,
                                unsigned threads = 0);
// ASTC blocks back to RGBA8 pixels (`block` 4 or 6), for a GPU that cannot sample ASTC, and tests.
void decodeAstc(const uint8_t* blocks, uint32_t width, uint32_t height, uint32_t block, bool srgb, uint8_t* rgba);
// What khy_texcook --astc writes: the same mips as cookBc7, every level ASTC.
ktx2::Image cookAstc(const uint8_t* rgba, uint32_t width, uint32_t height, bool srgb, uint32_t block = 4, float quality = 60.0f, unsigned threads = 0);

// Every level of a BC7, ASTC or RGBA8 image as one RGBA8 chain, level 0
// first (the upload khy::Texture makes when the GPU can't sample the format).
std::vector<uint8_t> toRgba8Chain(const ktx2::Image& image);

} // namespace khy
