#pragma once

// The render backend's side of ThumbnailModule (implemented in engine/src/backends/render/vulkan/ThumbnailGpu.cpp): an
// offscreen tile laid out like the scene pass, read back to the CPU, and an atlas of finished pictures the tool UI shows.
// ThumbnailModule keeps the requests, the worker thread, the cache and the tone mapping, and never names the graphics API.

#include "khy/rhi/CommandList.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace khy {

class Application;
struct Lighting;

class ThumbnailGpu {
public:
    // Where one picture goes in the atlas (its top left corner, in pixels).
    struct TileCopy {
        int32_t x = 0, y = 0;
    };

    // A `tile` px scene-like target, a `atlas` px atlas, read back space for `renders` tiles and upload space for `uploads`
    // tiles in each of `frames` frame slots. `light`: the studio light the tiles are drawn with (the thumbnail camera's view).
    // nullptr when the GPU can't (G939): `why` then says what is missing (thumbnailsUnavailableWhy) or what failed.
    static std::unique_ptr<ThumbnailGpu> make(Application& app, uint32_t tile, uint32_t atlas, uint32_t renders, uint32_t uploads,
                                              uint32_t frames, const Lighting& light, std::string* why = nullptr);
    virtual ~ThumbnailGpu() = default;

    // The atlas as the tool UI draws it (gui::image), and the lighting a tile is drawn with.
    virtual uint64_t atlasTexture() const = 0;
    virtual rhi::BindGroup lightingGroup() const = 0;

    // Frame slot `frame`'s rendered tiles as the GPU wrote them (half-float RGBA, `tiles` of them, one after another).
    // Call once the slot's fence passed (a frame slot comes round again), or after waitIdle().
    virtual void readBack(uint32_t frame, uint16_t* out, size_t tiles) = 0;
    // Copies finished sRGB pictures (`tile` x `tile` x 4 bytes each, one after another) into their places in the atlas.
    virtual void uploadTiles(rhi::CommandList& list, uint32_t frame, const uint8_t* rgba, const TileCopy* places, size_t count) = 0;
    // Draws one tile with `draw` (viewport and scissor set, the pass open) and copies it to frame slot `frame`'s read back
    // space at `index`.
    virtual void renderTile(rhi::CommandList& list, uint32_t frame, uint32_t index, const std::function<void(rhi::CommandList&)>& draw) = 0;
    // After the frame's uploads and renders: the read back is visible to the CPU, and the atlas ready for the tool UI.
    virtual void endFrame(rhi::CommandList& list, bool rendered) = 0;
    // Waits until the GPU has finished everything (before reading back the last frames at shutdown).
    virtual void waitIdle() = 0;
};

} // namespace khy
