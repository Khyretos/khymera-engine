#pragma once

#include "VulkanCommandList.h"
#include "kke/rhi/Device.h"

#include "kke/VirtualTextureSettings.h"

// Virtual texturing (ENG-F09), after Sean Barrett's sparse virtual textures (the
// technique) and Wicked Engine's terrain virtual texture (MIT, wiTerrain.cpp,
// Copyright (c) Turanszki Janos): one huge texture, far too big to keep, cut into
// 128 px pages. Only the pages the screen needs live on the GPU, in a fixed atlas
// (the page cache). A small page table says, for every page of every mip, where in
// the atlas it is, or which coarser page stands in until it arrives. The shader
// that samples it also writes which pages it wanted into a bit per page (the same
// feedback idea as texture streaming, ENG-F61); the CPU reads that two frames later,
// makes the missing pages and forgets the ones nobody looked at for a while.
//
// Pages here are made on the GPU by the owner (kke::TerrainLook bakes the blended
// terrain layers into them), so a far field costs one lookup instead of every
// layer. The owner draws into the atlas inside renderPass() when bake() is called.
//
// Differences from Wicked's: no sparse (tiled) resources, which many GPUs and
// lavapipe lack; a plain atlas and an indirection texture instead. When the cache is
// too small for what the screen wants, the whole texture asks for a coarser mip
// (mipBias) instead of thrashing.
//
// Ways to make it cheaper, each an option (VirtualTextureOptions) so they can be
// compared side by side:
//  - atlasMips: every slot also gets a half-size copy (a second atlas mip), so the
//    hardware does trilinear inside one page: one table read and one atlas read a
//    pixel instead of two of each. 25% more memory per page.
//  - compressed: pages are made in a small scratch target, packed to BC3 (BC1
//    colour + BC4 roughness, after J.M.P. van Waveren's "Real-Time DXT
//    Compression", id Software 2006) by a compute shader and copied into a BC3
//    atlas: a quarter of the memory per page, so four times the pages for the
//    same cache, and a quarter of the bytes read per sample. Needs BC3 support.
//  - feedbackSide 4 or 8: one pixel in 16 or in 64 writes which page it wanted.
//
//   KKE_VIRTUAL_TEXTURE=0       off: owners draw the old way
//   KKE_VIRTUAL_TEXTURE=1       on for the terrain even where the game didn't ask (comparisons)
//   KKE_VIRTUAL_TEXTURE_LOG=N   logs stats() every N frames
//   KKE_VT_MIPS=0|1, KKE_VT_COMPRESS=0|1, KKE_VT_FEEDBACK=4|8   override the options (benchmarks)

#include <volk.h>
#include <vk_mem_alloc.h>

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace kke {

class Application;
class VulkanDevice;
class Buffer;

namespace vt {

inline constexpr uint32_t kPage = 128;  // texels a page shows per side
inline constexpr uint32_t kBorder = 4;  // texels repeated around it, for filtering
inline constexpr uint32_t kSlot = kPage + 2 * kBorder; // a page's square in the atlas
inline constexpr uint32_t kMaxPages = 1024;            // pages per side at mip 0 (131072 texels)
inline constexpr uint32_t kValid = 1u << 31;

// The shape of one virtual texture: `pages` per side at mip 0 (a power of two),
// halving each mip down to one.
struct Layout {
    uint32_t pages = 1;
    uint32_t mips() const;                        // log2(pages) + 1
    uint32_t pagesAt(uint32_t mip) const { return pages >> mip; }
    size_t offsetOf(uint32_t mip) const;          // first feedback bit of a mip
    size_t totalPages() const;                    // every mip's pages
    size_t bitOf(uint32_t mip, uint32_t x, uint32_t y) const { return offsetOf(mip) + size_t(y) * pagesAt(mip) + x; }
    uint32_t texels() const { return pages * kPage; }
};

// Pages per side for `metres` across at `texelsPerMetre`: the power of two that
// reaches it, at most kMaxPages.
uint32_t pagesFor(float metres, float texelsPerMetre);

// A page: which mip and where.
struct PageId {
    uint32_t mip = 0, x = 0, y = 0;
    bool operator==(const PageId&) const = default;
};

// What the shader wants at a pixel (terrain_vt.frag's vtLod and its feedback):
// `uv` in 0..1 over the whole texture, `dx`/`dy` how it moves to the next pixel.
float lodFor(const Layout& layout, const glm::vec2& dx, const glm::vec2& dy, float bias);
PageId pageFor(const Layout& layout, const glm::vec2& uv, uint32_t mip);

// A page table entry: an atlas slot and the mip of the page in it.
inline uint32_t entry(uint32_t slotX, uint32_t slotY, uint32_t mip) { return kValid | (mip << 16) | (slotY << 8) | slotX; }
inline uint32_t entryMip(uint32_t e) { return (e >> 16) & 15u; }
inline uint32_t entrySlotX(uint32_t e) { return e & 255u; }
inline uint32_t entrySlotY(uint32_t e) { return (e >> 8) & 255u; }

// The CPU side of the page table: every page of every mip points at the finest page
// in the cache that covers it (itself once it is there). map and unmap keep that
// true for the whole subtree below the page and note what changed per mip.
class PageTable {
public:
    explicit PageTable(const Layout& layout);
    // How the pages are laid out.
    const Layout& layout() const { return m_layout; }
    // What is stored at a mip and page.
    uint32_t at(uint32_t mip, uint32_t x, uint32_t y) const { return m_mips[mip][size_t(y) * m_layout.pagesAt(mip) + x]; }
    // True when the page is in memory.
    bool resident(const PageId& p) const;
    // The page now sits in this slot.
    void map(const PageId& p, uint32_t slotX, uint32_t slotY);
    // The page left the cache: its area falls back to the next coarser page there.
    void unmap(const PageId& p);
    const std::vector<uint32_t>& level(uint32_t mip) const { return m_mips[mip]; }

    // The rectangle of the table that changed.
    struct Dirty {
        uint32_t x0 = ~0u, y0 = ~0u, x1 = 0, y1 = 0; // inclusive
        // True when nothing changed.
        bool empty() const { return x0 > x1; }
    };
    // The changed rectangles to upload.
    const std::vector<Dirty>& dirty() const { return m_dirty; }
    // Forgets what changed.
    void clearDirty();

private:
    void set(uint32_t mip, uint32_t x, uint32_t y, uint32_t e);
    // Sets every entry under (mip, x, y) that `replace` accepts to `e`, stopping at pages finer than `stop`.
    void fill(uint32_t mip, uint32_t x, uint32_t y, uint32_t e, uint32_t stop, bool mapping);
    Layout m_layout;
    std::vector<std::vector<uint32_t>> m_mips;
    std::vector<Dirty> m_dirty;
};

// Which slots hold which page, and which to give up first: the one wanted least recently.
class PageCache {
public:
    PageCache(uint32_t slotsPerSide, const Layout& layout);
    // How many pages the cache holds.
    uint32_t capacity() const { return m_side * m_side; }
    // How many pages fit along a side of the atlas.
    uint32_t slotsPerSide() const { return m_side; }
    // How many are in use.
    uint32_t used() const { return m_used; }
    // A slot for `p`: a free one, else the least recently wanted page's, if it wasn't
    // wanted since `notSince` and isn't pinned. Returns false when every page is still in use.
    // `evicted` gets the page that left (valid only when `wasEvicted`).
    bool acquire(const PageId& p, uint64_t notSince, uint32_t& slot, PageId& evicted, bool& wasEvicted);
    void release(uint32_t slot);
    void touch(uint32_t slot, uint64_t frame) { m_slots[slot].lastWanted = frame; }
    void pin(uint32_t slot) { m_slots[slot].pinned = true; }
    struct Slot {
        PageId page;
        uint64_t lastWanted = 0;
        bool used = false, pinned = false, stale = false;
    };
    // A cache slot by number.
    Slot& slot(uint32_t i) { return m_slots[i]; }
    // A cache slot by number (read only).
    const Slot& slot(uint32_t i) const { return m_slots[i]; }
    // The slot holding `p`, or ~0u.
    uint32_t find(const PageId& p) const;

private:
    uint32_t m_side;
    Layout m_layout;
    std::vector<Slot> m_slots;
    std::vector<uint32_t> m_where; // feedback bit -> slot + 1 (0: not resident)
    uint32_t m_used = 0;
};

// One page to make: where it goes in the atlas and which part of the texture it
// shows, border included (uv0 .. uv0 + uvSize, 0..1 over the texture; it may run
// past the edges by the border).
struct BakeJob {
    glm::vec4 atlasRect; // x0, y0, x1, y1 in atlas pixels
    glm::vec4 uvRect;    // u0, v0, size u, size v
};
// What to draw to fill one page of the cache.
BakeJob bakeJob(const Layout& layout, const PageId& p, uint32_t slotX, uint32_t slotY);

} // namespace vt

// Options: mips in the atlas, compression and how fine the feedback is.
struct VirtualTextureOptions {
    bool atlasMips = true;     // hardware trilinear inside a page
    bool compressed = false;   // BC3 pages (where the GPU has BC)
    uint32_t feedbackSide = 4; // one pixel in side x side writes feedback: 4 or 8
    // The KKE_VT_* overrides applied.
    VirtualTextureOptions withEnvironment() const;
    bool operator==(const VirtualTextureOptions&) const = default;
};

// A texture too big to keep whole: pages are loaded as they are seen.
class VirtualTexture {
public:
    // `pages` per side at mip 0, an atlas of about `cacheBytes` (colour when `srgb`).
    VirtualTexture(Application& app, uint32_t pages, size_t cacheBytes, bool srgb = true, const VirtualTextureOptions& options = {});
    ~VirtualTexture();
    VirtualTexture(const VirtualTexture&) = delete;
    VirtualTexture& operator=(const VirtualTexture&) = delete;

    // The GPU can do it (fragment shaders write buffers) and KKE_VIRTUAL_TEXTURE isn't 0.
    static bool supported(Application& app);

    // How the pages are laid out.
    const vt::Layout& layout() const { return m_layout; }
    uint32_t atlasSize() const { return m_atlasSize; } // pixels a side
    // The options in use (compressed falls back to off where the GPU lacks BC3).
    const VirtualTextureOptions& options() const { return m_options; }
    // The pass bake() draws in: one RGBA8 attachment, the atlas (or, compressed, the
    // scratch target the pages are packed from).
    VkRenderPass renderPass() const { return m_pass; }
    rhi::RenderPassRef pass() const { return { rhi::VulkanCommandList::toHandle(m_pass) }; }
    // Pixels a side of what bake() draws into (BakeJob::atlasRect is in these).
    uint32_t bakeTargetSize() const { return m_targetSize; }
    // Called inside renderPass() with this frame's pages (at most bakesPerFrame).
    std::function<void(rhi::CommandList&, std::span<const vt::BakeJob>)> bake;
    uint32_t bakesPerFrame = 24;
    // Packed into the shader's vt.w: frame number (16 bits), feedback side shift, atlas mips.
    float shaderFlags() const;

    // For the shader: the atlas (linear, clamped), the page table (usampler2D, nearest,
    // one level per mip) and the feedback buffer (one bit per page of every mip).
    VkImageView atlasView() const { return m_atlasView; }
    VkSampler atlasSampler() const { return m_atlasSampler; }
    VkImageView tableView() const { return m_tableView; }
    // The atlas and the page table as bindings see them.
    rhi::TextureRef atlas() const { return { rhi::VulkanCommandList::toHandle(m_atlasView), rhi::VulkanCommandList::toHandle(atlasSampler()), false }; }
    rhi::TextureRef table() const { return { rhi::VulkanCommandList::toHandle(m_tableView), rhi::VulkanCommandList::toHandle(tableSampler()), false }; }
    VkSampler tableSampler() const { return m_tableSampler; }
    VkBuffer feedbackBuffer() const;
    rhi::BufferRef feedback() const { return rhi::VulkanCommandList::buffer(feedbackBuffer()); }
    size_t feedbackBytes() const { return m_feedbackWords * sizeof(uint32_t); }
    // Added to the mip the shader picks: > 0 when the cache can't hold what is wanted.
    float mipBias() const { return float(m_bias); }
    uint32_t frameIndex() const { return uint32_t(m_frame); }
    // The first frame() made the atlas and table usable.
    bool ready() const { return m_ready; }

    // This part of the texture changed (0..1 uv, inclusive): its pages are made again
    // when next wanted, the old ones showing until then.
    void invalidate(const glm::vec2& uvMin, const glm::vec2& uvMax);
    void invalidateAll();

    // Once a frame before the 3D pass (Application's frame compute).
    void frame(VkCommandBuffer cmd);
    void frame(rhi::CommandList& list) { frame(rhi::VulkanCommandList::vk(list)); }

    // The cache's numbers: capacity, pages resident, wanted and missing.
    struct Stats {
        uint32_t capacity = 0;   // pages the atlas holds
        uint32_t resident = 0;   // pages in it now
        uint32_t wanted = 0;     // pages the last read feedback asked for
        uint32_t missing = 0;    // of those, not there yet (coarser ones show)
        uint32_t bakedLastFrame = 0;
        uint64_t baked = 0;      // pages made so far
        uint64_t evicted = 0;
        int mipBias = 0;
        size_t atlasBytes = 0, tableBytes = 0;
        uint32_t texels = 0;     // per side at mip 0
    };
    // The current numbers.
    Stats stats() const;

private:
    void schedule(std::vector<vt::PageId>& jobs);
    void uploadTable(VkCommandBuffer cmd);
    void readFeedback(uint32_t f);
    void makeCompressor(VulkanDevice& device);
    void mipAndPack(VkCommandBuffer cmd, std::span<const uint32_t> slots);

    Application& m_app;
    VkDevice m_device = VK_NULL_HANDLE;
    vt::Layout m_layout;
    std::unique_ptr<vt::PageTable> m_table;
    std::unique_ptr<vt::PageCache> m_cache;
    uint32_t m_atlasSize = 0;
    [[maybe_unused]] bool m_srgb = true; // unused in the web build (no virtual texturing there)
    VirtualTextureOptions m_options;
    uint32_t m_levels = 1;     // atlas mips: 1, or 2 with atlasMips
    uint32_t m_targetSize = 0; // what the bake draws into, pixels a side
    uint32_t m_scratchSide = 0; // compressed: scratch slots a side

    VkImage m_atlas = VK_NULL_HANDLE;
    VmaAllocation m_atlasMem = nullptr;
    VkImageView m_atlasView = VK_NULL_HANDLE;
    VkImageView m_atlasDraw = VK_NULL_HANDLE; // mip 0 only, for the bake pass (uncompressed)
    VkSampler m_atlasSampler = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    VkRenderPass m_pass = VK_NULL_HANDLE;
    // Compressed: the scratch target (sRGB to draw, UNORM to read), the BC blocks the
    // compute shader writes (RGBA32UI, one texel per 4x4 block, a level per atlas mip)
    // and that shader.
    VkImage m_scratch = VK_NULL_HANDLE;
    VmaAllocation m_scratchMem = nullptr;
    VkImageView m_scratchDraw = VK_NULL_HANDLE, m_scratchRead = VK_NULL_HANDLE;
    VkImage m_blocks = VK_NULL_HANDLE;
    VmaAllocation m_blocksMem = nullptr;
    VkImageView m_blockViews[2]{};
    VkDescriptorSetLayout m_packSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_packPool = VK_NULL_HANDLE;
    VkDescriptorSet m_packSets[2]{};
    VkPipelineLayout m_packLayout = VK_NULL_HANDLE;
    VkPipeline m_packPipeline = VK_NULL_HANDLE;
    VkSampler m_packSampler = VK_NULL_HANDLE;
    VkImage m_tableImage = VK_NULL_HANDLE;
    VmaAllocation m_tableMem = nullptr;
    VkImageView m_tableView = VK_NULL_HANDLE;
    VkSampler m_tableSampler = VK_NULL_HANDLE;

    size_t m_feedbackWords = 0;
    std::unique_ptr<Buffer> m_feedback;
    std::vector<std::unique_ptr<Buffer>> m_readback, m_staging; // one per frame in flight
    std::vector<bool> m_readbackFull;

    std::vector<uint32_t> m_wantedBits;   // last read feedback (with every wanted page's ancestors)
    std::vector<vt::PageId> m_wantedList;
    bool m_ready = false;
    [[maybe_unused]] bool m_allStale = false; // unused in the web build
    uint64_t m_frame = 0;
    int m_bias = 0, m_pressureFrames = 0, m_calmFrames = 0;
    uint32_t m_bakedLastFrame = 0, m_missing = 0;
    uint64_t m_baked = 0, m_evicted = 0;
    uint32_t m_logEvery = 0;
};

} // namespace kke
