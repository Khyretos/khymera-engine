#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace khy::ktx2 {

// KTX 2.0 (Khronos' GPU texture container), the subset the engine cooks
// and reads (ENG-F60): one 2D image with its mips, no layers, faces or
// supercompression. khy_texcook writes BC7 ones next to the PNGs and
// khy::Texture prefers them (docs/ASSETS.md "Compressed textures").

// The pixelFormat values the engine knows.
inline constexpr uint32_t kRgba8Unorm = 37;  // VK_FORMAT_R8G8B8A8_UNORM
inline constexpr uint32_t kRgba8Srgb = 43;   // VK_FORMAT_R8G8B8A8_SRGB
inline constexpr uint32_t kBc7Unorm = 145;   // VK_FORMAT_BC7_UNORM_BLOCK
inline constexpr uint32_t kBc7Srgb = 146;    // VK_FORMAT_BC7_SRGB_BLOCK
inline constexpr uint32_t kAstc4x4Unorm = 157; // VK_FORMAT_ASTC_4x4_UNORM_BLOCK (8 bits a texel)
inline constexpr uint32_t kAstc4x4Srgb = 158;  // VK_FORMAT_ASTC_4x4_SRGB_BLOCK
inline constexpr uint32_t kAstc6x6Unorm = 165; // VK_FORMAT_ASTC_6x6_UNORM_BLOCK (3.56 bits a texel)
inline constexpr uint32_t kAstc6x6Srgb = 166;  // VK_FORMAT_ASTC_6x6_SRGB_BLOCK

// A KTX 2 image: its format, size and levels.
struct Image {
    uint32_t pixelFormat = 0;
    uint32_t width = 0, height = 0;
    std::vector<std::vector<uint8_t>> levels; // level 0 (full size) first
};

// True when the bytes start like a KTX 2 file.
bool isKtx2(const uint8_t* bytes, size_t size);
// False (with `error`) when the bytes aren't a KTX2 file this subset
// reads, or a level is cut short.
[[nodiscard]] bool read(const uint8_t* bytes, size_t size, Image& out, std::string* error = nullptr);
// A complete file: header, level index, data format descriptor, then the
// levels smallest first, as the format wants.
std::vector<uint8_t> write(const Image& image);

// Bytes in one level of `format`: 16 per block for BC7 (4x4) and ASTC
// (4x4 or 6x6), 4 per texel for RGBA8; 0 for a format this subset doesn't know.
size_t levelSize(uint32_t pixelFormat, uint32_t width, uint32_t height);
bool isSrgb(uint32_t pixelFormat); // one of the sRGB formats this subset knows
bool isAstc(uint32_t pixelFormat); // ASTC 4x4 or 6x6
// ASTC's block width (= height here), 0 for other formats.
uint32_t astcBlock(uint32_t pixelFormat);

} // namespace khy::ktx2
