#pragma once

// Texture streaming (ENG-F61), after Wicked Engine's (MIT, wiResourceManager.cpp
// UpdateStreamingResources and shaders/globals.hlsli write_mipmap_feedback,
// Copyright (c) Turanszki Janos): a model's textures start with only their small
// mips on the GPU. Its shader (model.frag) writes which resolution it wanted into
// a buffer, a bit per power of two, for each material. The CPU reads that a frame
// later and loads finer mips, or drops them once nothing has wanted them for a
// while (sooner when video memory runs short). Loading the file happens on a
// background thread; only the upload is on the frame.
//
// Differences from Wicked's: no bindless heap here, so a texture that changes is a
// new khy::Texture, and the materials that use it get a new set (ModelModule
// listens through onReplaced); streaming in goes straight to the wanted level
// instead of one level a pass; the player's settings (graphics.textureStreaming,
// textureDetail, textureMemory) say whether, how sharp and how much.
//
// Only KTX2 textures stream (khy_texcook twins and the texture cache's copies,
// docs/ASSETS.md): their mips are already made. Others load whole, as before.
//
//   KHY_TEXTURE_STREAMING=0      off: every texture loads whole
//   KHY_TEXTURE_STREAMING_LOG=N  logs stats() every N frames (resident against whole bytes)

#include "khy/Ktx2.h"

#include <glm/glm.hpp>
#include "khy/rhi/Device.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace khy {

class Application;
class Buffer;
class Texture;

namespace texstream {

// What a texture never goes below: its levels from here down fit in this
// (Wicked's 64 KB, the usual alignment of a texture in video memory).
inline constexpr size_t kTailBytes = size_t{64} * 1024;

// The largest power of two in a feedback mask (resolutions ORed together), 0 for none.
uint32_t requestedResolution(uint32_t mask);
// The bit model.frag writes for a pixel whose UV moves by dx and dy to the next
// pixel: the resolution that maps one texel onto it (2 .. 32768).
uint32_t feedbackBit(const glm::vec2& dx, const glm::vec2& dy);
// Bytes of the levels from `top` down of a texture of this format (its KTX2 file's pixel format) and size.
size_t residentBytes(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels, uint32_t top); // (see above)
// The smallest top level kept: the first whose levels down fit kTailBytes.
uint32_t tailTop(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels);

// One decision for one texture. `requested`: requestedResolution of what the
// screen wanted since the last one (0: not seen). Streaming in jumps to the level
// whose smaller side is the requested size; streaming out waits until nothing
// has wanted the current size for `unloadAfter` decisions (4 when memory runs
// short), then drops to the requested size or the tail.
struct Decision {
    uint32_t top = 0;
    uint32_t unloadDelay = 0;
};
// Decides which mip levels a texture should have, from how big it is on screen.
Decision decide(uint32_t width, uint32_t height, uint32_t levels, uint32_t top, uint32_t tail, uint32_t requested, bool shortage,
                uint32_t unloadDelay, uint32_t unloadAfter = 255);

} // namespace texstream

// Loads and drops the mip levels of textures as the camera needs them.
class TextureStreamer {
public:
    using Id = uint32_t; // 0: not streamed
    static constexpr uint32_t kMaxSlots = 16384; // feedback slots (materials); slot 0 means none

    explicit TextureStreamer(Application& app); // starts its loading thread
    ~TextureStreamer();                          // stops the thread (loads in flight are dropped)
    TextureStreamer(const TextureStreamer&) = delete;
    TextureStreamer& operator=(const TextureStreamer&) = delete;

    // Off (the player's setting, KHY_TEXTURE_STREAMING=0, or a GPU whose fragment
    // shaders can't write buffers): open() streams nothing. Turning it off loads
    // what is streamed whole.
    bool enabled() const { return m_enabled && m_supported; }
    // The GPU can write feedback and KHY_TEXTURE_STREAMING isn't 0 (the player may still turn it off).
    bool supported() const { return m_supported; }
    void setEnabled(bool on); // (see enabled)
    // 0.25 .. 1: the resolution the screen asks for, scaled (the player's "Texture
    // detail": 0.5 keeps every texture at half the size it would have).
    void setDetail(float detail);
    float detail() const { return m_detail; } // (see setDetail)
    // Bytes the streamed textures may hold (the player's textureMemory); 0: as much as
    // the GPU's video-memory budget allows (it counts as short past 80%).
    void setMemoryBudget(size_t bytes) { m_budget = bytes; }

    // A streamed texture for `path` (colour when `srgb`), with only its small levels
    // loaded; 0 when it doesn't stream (off, no KTX2 copy, already small).
    Id open(const std::string& path, bool srgb);
    const Texture* texture(Id id) const; // its texture now (it changes as levels come and go; see onReplaced)
    // A feedback slot for a material that samples these textures with one UV set;
    // its number goes in model.frag's keep.w. 0 when none of them stream.
    uint32_t feedbackSlot(std::span<const Id> ids);
    // Keep these at full size whatever the screen says (an impostor bake, a
    // thumbnail), until unpin; loads them now.
    void pin(Id id);
    void unpin(Id id); // one pin less: the screen decides again once none is left

    // Called with each texture after it changes (its Texture is new): rebuild what binds it.
    std::vector<std::function<void(Id)>> onReplaced;

    // Once a frame before the 3D pass (Application's frame compute): reads the
    // feedback of the frame that last used this slot, decides, starts loads and
    // swaps in finished ones.
    void frame(rhi::CommandList& list);
    // The buffer model.frag writes (set 0, binding 20); a null ref when off.
    rhi::BufferRef feedback() const;

    // Counts of textures, loads and memory.
    struct Stats {
        uint32_t textures = 0;  // streamed
        uint32_t loading = 0;   // loads queued or running
        size_t residentBytes = 0; // on the GPU now
        size_t fullBytes = 0;   // were every one whole
        uint32_t swaps = 0;     // textures replaced so far
    };
    // The counts.
    Stats stats() const;

private:
    // One streamed texture: its file, size, the levels it has and wants.
    struct Entry {
        std::string path, source;
        bool srgb = true;
        uint32_t pixelFormat = 0, width = 0, height = 0, levels = 0;
        uint32_t tail = 0, top = 0, unloadDelay = 0;
        uint32_t mask = 0;     // feedback since the last decision
        uint32_t pins = 0;
        bool loading = false;
        std::unique_ptr<Texture> texture;
    };
    // A load for the thread: a texture from its top level down.
    struct Job {
        Id id = 0;
        std::string source;
        uint32_t top = 0;
    };
    // A finished load, waiting for frame() to upload it.
    struct Done {
        Id id = 0;
        uint32_t top = 0;
        std::unique_ptr<ktx2::Image> image; // null: the load failed
    };
    void worker();                      // the loading thread: reads each job's levels from the KTX2 file
    void request(Id id, uint32_t top);  // queues a load at that top level (not while one is running for it)
    void finishLoads();                 // uploads the finished loads and swaps the textures in
    bool shortOfMemory() const;         // past the budget, or past 80% of the GPU's own
    size_t residentBytes() const;       // what the streamed textures hold on the GPU now

    Application& m_app;
    bool m_supported = false, m_enabled = true;
    float m_detail = 1.0f;
    size_t m_budget = 0;
    std::vector<Entry> m_entries;
    std::unordered_map<std::string, Id> m_byKey;
    std::vector<std::vector<Id>> m_slots{ 1 }; // slot -> its textures
    std::unique_ptr<Buffer> m_feedback;
    std::vector<std::unique_ptr<Buffer>> m_readback; // one per frame in flight
    std::vector<bool> m_readbackFull;
    uint32_t m_swaps = 0;
    uint32_t m_logEvery = 0, m_frames = 0;

    std::mutex m_lock;
    std::condition_variable m_wake;
    std::deque<Job> m_jobs;
    std::vector<Done> m_done;
    bool m_quit = false;
    std::thread m_thread;
};

} // namespace khy
