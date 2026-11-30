#pragma once

// The texture cache (docs/OPTIMIZATION.md #49, docs/ASSETS.md "Compressed
// textures"): every image khy::Texture decodes is cooked to BC7 KTX2 once,
// in the background, and kept under the user's cache folder, keyed by the
// image's bytes. The next start reads the cooked file instead of decoding the
// PNG/JPG and building its mips: a 2048x2048 map goes from ~85 ms to ~2 ms,
// and it takes a quarter of the VRAM. Works for pack art, the engine's own
// assets and images inside .glb files alike; a khy_texcook twin next to the
// file still wins.
//
//   KHY_TEXTURE_CACHE=0       off
//   KHY_TEXTURE_CACHE=<dir>   that folder instead of
//                             <user cache>/khymera-engine/textures

#include <cstdint>
#include <string>
#include <vector>

namespace khy::texcache {

// The cache folder, "" when the cache is off or the platform has none.
std::string folder();

// The cached file for an image with these source bytes, used as colour (sRGB) or as data.
std::string pathFor(const std::string& folder, uint64_t sourceHash, bool srgb);

// Cooks `rgba` to BC7 KTX2 at `path` on the cache's background thread (one
// core, so a game's frames keep theirs). Written to a temporary name and
// renamed, so a crash or quit mid-cook leaves no half file. Returns false
// (and drops the job) when the queue already holds too much: the image is
// then cooked on a later start.
bool cookLater(const std::string& path, std::vector<uint8_t> rgba, uint32_t width, uint32_t height, bool srgb);

// Cooks everything queued, then returns (tests, tools).
void finish();

// Jobs queued or running.
size_t pending();

} // namespace khy::texcache
