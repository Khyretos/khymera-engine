#pragma once

#include <volk.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// The swapchain's colour formats (ENG-G17). Tests: tests/test_color_formats.cpp.

// True for the *_SRGB formats, where the GPU encodes the colour written to
// them; a UNORM swapchain needs the shaders to write sRGB-encoded values.
bool formatEncodesSrgb(VkFormat format);

// The surface format the swapchain uses: a 10-bit one (A2B10G10R10 or
// A2R10G10B10, sRGB colour space) when offered and allowed, which leaves
// no visible steps in dark gradients; else 8-bit BGRA or RGBA sRGB; else
// whatever the surface offers first (a 30-bit X display offers only
// A2R10G10B10). KHY_SWAPCHAIN_8BIT=1 sets allowTenBit to false.
VkSurfaceFormatKHR chooseSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& offered, bool allowTenBit);

// Whether a screenshot of a swapchain in this format can be turned into
// RGBA8 by captureToRgba8.
bool capturableFormat(VkFormat format);
// A screenshot copied from a swapchain image (4 bytes a pixel, top row
// first) -> RGBA8 with alpha 255. The bytes keep the image's encoding.
void captureToRgba8(const uint8_t* src, size_t pixels, VkFormat format, uint8_t* rgba);
// Whether the format keeps more than 8 bits a channel (the 10-bit ones).
bool deepCaptureFormat(VkFormat format);
// A screenshot of a 10-bit swapchain -> RGB16 (0..65535, 3 values a pixel), keeping all ten bits:
// an 8-bit copy of a dark night shows the steps (rings round the lamps' pools) the screen doesn't
// (task 133e). Nothing is written for other formats.
void captureToRgb16(const uint8_t* src, size_t pixels, VkFormat format, uint16_t* rgb);

} // namespace khy
