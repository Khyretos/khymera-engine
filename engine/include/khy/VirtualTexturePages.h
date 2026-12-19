#pragma once
// Virtual texturing's bookkeeping and settings, with no GPU in them (ENG-F09; the technique is explained in
// engine/src/backends/render/vulkan/VirtualTexture.h): the page layout, the page table, the page cache, the options and the
// numbers stats() reports. The terrain and the scripts use these; the class that owns the GPU memory stays in the render backend.

#include "khy/VirtualTextureSettings.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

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
    uint32_t pagesAt(uint32_t mip) const { return pages >> mip; } // pages per side at that mip
    size_t offsetOf(uint32_t mip) const;          // first feedback bit of a mip
    size_t totalPages() const;                    // every mip's pages
    // A page's feedback bit.
    size_t bitOf(uint32_t mip, uint32_t x, uint32_t y) const { return offsetOf(mip) + size_t(y) * pagesAt(mip) + x; }
    uint32_t texels() const { return pages * kPage; } // per side at mip 0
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
// The page of that mip under `uv` (clamped to the texture).
PageId pageFor(const Layout& layout, const glm::vec2& uv, uint32_t mip);

// A page table entry: an atlas slot and the mip of the page in it.
inline uint32_t entry(uint32_t slotX, uint32_t slotY, uint32_t mip) { return kValid | (mip << 16) | (slotY << 8) | slotX; }
inline uint32_t entryMip(uint32_t e) { return (e >> 16) & 15u; }  // an entry's mip
inline uint32_t entrySlotX(uint32_t e) { return e & 255u; }        // an entry's atlas slot, across
inline uint32_t entrySlotY(uint32_t e) { return (e >> 8) & 255u; } // and down

// The CPU side of the page table: every page of every mip points at the finest page
// in the cache that covers it (itself once it is there). map and unmap keep that
// true for the whole subtree below the page and note what changed per mip.
class PageTable {
public:
    explicit PageTable(const Layout& layout); // every entry empty, the whole table dirty (uploaded first)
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
    const std::vector<uint32_t>& level(uint32_t mip) const { return m_mips[mip]; } // a mip's whole table, row by row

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
    // One entry, its change noted in that mip's dirty rectangle.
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
    void release(uint32_t slot);                                                   // the slot is free again
    void touch(uint32_t slot, uint64_t frame) { m_slots[slot].lastWanted = frame; } // its page was wanted in this frame
    void pin(uint32_t slot) { m_slots[slot].pinned = true; }                        // never given up (the coarsest mip's page)
    // One atlas slot: its page, when it was last wanted, and whether it is used, pinned or out of date.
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
    // The KHY_VT_* overrides applied.
    VirtualTextureOptions withEnvironment() const;
    bool operator==(const VirtualTextureOptions&) const = default;
};

// The page cache's numbers: capacity, pages resident, wanted and missing.
struct VirtualTextureStats {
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

} // namespace khy
