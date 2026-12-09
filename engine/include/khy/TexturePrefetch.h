#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Texture prefetch (CB start time, PC n121: models.load spent 1327 ms of its 1383 ms making the models' textures on the
// main thread). The textures a game loaded while it started last time are read and decoded on worker threads from the
// program's start, behind the logo, the way khy/ModelPrefetch.h does the models' parse. Texture::loadFile takes the
// decoded pixels instead of decoding again; making the GPU image (and its mips) stays where it was. Only the decode
// that the cooked twin and the texture cache would not have saved is used (cooked art never goes in the cache, so
// every start decoded it all again). A texture the list names but the start no longer asks for is dropped.
//
//   KHY_TEXTURE_PREFETCH=0   off (each texture decoded when asked, as before)
//   KHY_TEXTURE_PREFETCH=N   N worker threads (default: half the machine's, at least 1)
namespace texprefetch {

// The list's file for a game (next to the model prefetch list; empty when there is none or prefetch is off).
std::string listFile(const std::string& game);
// Starts the workers on the list in `file` (nothing when it is missing); records the start's textures from now.
// Returns how many were queued.
int start(const std::string& file);
// Writes the textures decoded since start() (in the order asked) to `file`, for the next start; drops the rest.
// Returns how many were written.
int finishStart(const std::string& file);

// Decodes `files` on workers now (those not already queued or decoded), for a caller that is about to load them one
// after another on the main thread (ScriptModule's breakable pictures behind the load screen, G474). Returns how many
// were queued; 0 when prefetch is off (KHY_TEXTURE_PREFETCH=0).
int queue(const std::vector<std::string>& files);

// The whole mip chain of a texture as khy::Texture uploads it (buildMipChainRgba8), made on the worker too.
struct Mips {
    std::vector<uint8_t> chain; // level 0 first, one after another
    uint32_t levels = 0;        // 0: none made
    bool srgb = true;           // colour averaged in linear light (a picture); false: data
};
// queue, and the workers also make each file's mip chain (`srgb`: as Texture::loadFile will ask for it), so the main
// thread only sends it to the GPU (G474c, the phone's load: 7 piece pictures added 4.9 s, decode and mips on the main
// thread). Breakables queue their pictures this way as they are made, while the rest of the scripts still load.
int queueWithMips(const std::vector<std::string>& files, bool srgb);

// Texture::loadFile's side: notes a decode for the next start's list (only while recording) and takes the prefetched
// file and pixels (RGBA8) for `path`, waiting while a worker is on it; false when it was not prefetched (or failed).
bool take(const std::string& path, std::vector<uint8_t>& bytes, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height);
// take, with the mip chain when a worker made it (mips->levels 0 when it did not, or when made for the other srgb).
bool take(const std::string& path, std::vector<uint8_t>& bytes, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height, Mips* mips);
// Notes a decode that take() did not serve, for the next start's list.
void note(const std::string& path);

} // namespace texprefetch
} // namespace khy
