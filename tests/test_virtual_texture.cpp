// Virtual texturing's bookkeeping (ENG-F09, khy/VirtualTexturePages.h): the page
// pyramid's shape, which page a pixel wants, the page table's stand-ins and the
// page cache's choice of what to give up. The GPU side runs in the engine
// (docs/TERRAIN.md "Virtual texture").
#include "khy/VirtualTexturePages.h"

#include <gtest/gtest.h>

#include <cstdlib>

using namespace khy;

namespace {
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const char* value) {
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    if (!*value) unsetenv(name);
    else setenv(name, value, 1);
#endif
}
} // namespace
using namespace khy::vt;

TEST(VirtualTexture, ThePyramidHalvesDownToOnePage) {
    const Layout l{ 8 };
    EXPECT_EQ(l.mips(), 4u); // 8, 4, 2, 1
    EXPECT_EQ(l.offsetOf(0), 0u);
    EXPECT_EQ(l.offsetOf(1), 64u);
    EXPECT_EQ(l.offsetOf(2), 80u);
    EXPECT_EQ(l.offsetOf(3), 84u);
    EXPECT_EQ(l.totalPages(), 85u);
    EXPECT_EQ(l.bitOf(1, 3, 2), 64u + 2 * 4 + 3);
    EXPECT_EQ(l.texels(), 8u * kPage);
    EXPECT_EQ(Layout{ 1 }.mips(), 1u);
}

TEST(VirtualTexture, PagesCoverTheGroundAtTheAskedSharpness) {
    // 512 m at 64 texels a metre: 32768 texels, 256 pages.
    EXPECT_EQ(pagesFor(512.0f, 64.0f), 256u);
    // Rounded up to a power of two.
    EXPECT_EQ(pagesFor(600.0f, 64.0f), 512u);
    // Capped, and never nothing.
    EXPECT_EQ(pagesFor(100000.0f, 64.0f), kMaxPages);
    EXPECT_EQ(pagesFor(1.0f, 1.0f), 1u);
    EXPECT_EQ(pagesFor(0.0f, 64.0f), 1u);
}

TEST(VirtualTexture, APixelAsksForTheMipWhoseTexelsItCovers) {
    const Layout l{ 64 }; // 8192 texels, 7 mips
    const float texel = 1.0f / float(l.texels());
    EXPECT_FLOAT_EQ(lodFor(l, { texel, 0 }, { 0, texel }, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(lodFor(l, { 4 * texel, 0 }, { 0, 4 * texel }, 0.0f), 2.0f);
    // The steeper direction decides (ground seen at a grazing angle).
    EXPECT_FLOAT_EQ(lodFor(l, { texel, 0 }, { 0, 8 * texel }, 0.0f), 3.0f);
    // The cache's bias asks for coarser pages; very close or far stays in range.
    EXPECT_FLOAT_EQ(lodFor(l, { texel, 0 }, { 0, texel }, 1.0f), 1.0f);
    EXPECT_FLOAT_EQ(lodFor(l, { texel / 8, 0 }, { 0, 0 }, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(lodFor(l, { 1.0f, 0 }, { 0, 1.0f }, 0.0f), 6.0f);
    // The page under a point, clamped at the far edge.
    EXPECT_EQ(pageFor(l, { 0.5f, 0.25f }, 0), (PageId{ 0, 32, 16 }));
    EXPECT_EQ(pageFor(l, { 1.0f, 1.0f }, 1), (PageId{ 1, 31, 31 }));
    EXPECT_EQ(pageFor(l, { 0.99f, 0.0f }, 6), (PageId{ 6, 0, 0 }));
}

TEST(VirtualTexture, MissingPagesShowTheFinestOneAboveThem) {
    const Layout l{ 8 };
    PageTable t(l);
    EXPECT_FALSE(t.at(0, 5, 5) & kValid); // nothing yet
    t.map({ 3, 0, 0 }, 1, 2);             // the top page
    for (uint32_t m = 0; m < 4; ++m) {
        const uint32_t e = t.at(m, 0, 0);
        EXPECT_TRUE(e & kValid);
        EXPECT_EQ(entryMip(e), 3u);
        EXPECT_EQ(entrySlotX(e), 1u);
        EXPECT_EQ(entrySlotY(e), 2u);
    }
    EXPECT_EQ(entryMip(t.at(0, 7, 7)), 3u);
    // A mip 1 page in the corner takes over only its own 2x2 of mip 0.
    t.map({ 1, 0, 0 }, 3, 3);
    EXPECT_EQ(entryMip(t.at(0, 0, 0)), 1u);
    EXPECT_EQ(entryMip(t.at(0, 1, 1)), 1u);
    EXPECT_EQ(entryMip(t.at(0, 2, 0)), 3u);
    EXPECT_EQ(entryMip(t.at(2, 0, 0)), 3u); // coarser mips don't change
    EXPECT_TRUE(t.resident({ 1, 0, 0 }));
    EXPECT_FALSE(t.resident({ 2, 0, 0 }));
    // A finer page under it, then the mip 2 page above both: the finer ones keep their own.
    t.map({ 0, 1, 1 }, 4, 4);
    t.map({ 2, 0, 0 }, 5, 5);
    EXPECT_EQ(entryMip(t.at(0, 1, 1)), 0u);
    EXPECT_EQ(entryMip(t.at(0, 0, 0)), 1u);
    EXPECT_EQ(entryMip(t.at(0, 3, 3)), 2u);
    EXPECT_EQ(entryMip(t.at(1, 1, 1)), 2u);
    // The mip 1 page leaves: its area falls back to mip 2, except the mip 0 page still in.
    t.unmap({ 1, 0, 0 });
    EXPECT_EQ(entryMip(t.at(1, 0, 0)), 2u);
    EXPECT_EQ(entryMip(t.at(0, 0, 0)), 2u);
    EXPECT_EQ(entrySlotX(t.at(0, 0, 0)), 5u);
    EXPECT_EQ(entryMip(t.at(0, 1, 1)), 0u);
    // Then mip 2 leaves too: back to the top page.
    t.unmap({ 2, 0, 0 });
    EXPECT_EQ(entryMip(t.at(0, 0, 0)), 3u);
    EXPECT_EQ(entryMip(t.at(0, 1, 1)), 0u);
    EXPECT_EQ(entryMip(t.at(0, 3, 3)), 3u);
}

TEST(VirtualTexture, OnlyChangedEntriesAreSentAgain) {
    const Layout l{ 8 };
    PageTable t(l);
    // New: every level is sent whole.
    EXPECT_FALSE(t.dirty()[0].empty());
    EXPECT_EQ(t.dirty()[0].x1, 7u);
    t.map({ 3, 0, 0 }, 0, 0);
    t.clearDirty();
    for (const PageTable::Dirty& d : t.dirty()) EXPECT_TRUE(d.empty());
    t.map({ 1, 2, 3 }, 1, 1);
    EXPECT_TRUE(t.dirty()[3].empty());
    EXPECT_TRUE(t.dirty()[2].empty());
    const PageTable::Dirty& m1 = t.dirty()[1];
    EXPECT_EQ(m1.x0, 2u);
    EXPECT_EQ(m1.y0, 3u);
    EXPECT_EQ(m1.x1, 2u);
    const PageTable::Dirty& m0 = t.dirty()[0];
    EXPECT_EQ(m0.x0, 4u);
    EXPECT_EQ(m0.y0, 6u);
    EXPECT_EQ(m0.x1, 5u);
    EXPECT_EQ(m0.y1, 7u);
}

TEST(VirtualTexture, TheCacheGivesUpTheLeastRecentlyWantedPage) {
    const Layout l{ 8 };
    PageCache c(2, l); // four slots
    EXPECT_EQ(c.capacity(), 4u);
    uint32_t slot = 0;
    PageId gone;
    bool evicted = false;
    ASSERT_TRUE(c.acquire({ 3, 0, 0 }, 0, slot, gone, evicted));
    c.pin(slot);
    c.touch(slot, 1);
    for (uint32_t i = 0; i < 3; ++i) {
        ASSERT_TRUE(c.acquire({ 0, i, 0 }, 0, slot, gone, evicted));
        EXPECT_FALSE(evicted);
        c.touch(slot, 10 + i);
    }
    EXPECT_EQ(c.used(), 4u);
    EXPECT_EQ(c.find({ 0, 1, 0 }), c.find({ 0, 1, 0 }));
    EXPECT_NE(c.find({ 0, 1, 0 }), ~0u);
    EXPECT_EQ(c.find({ 0, 5, 5 }), ~0u);
    // Full: everything was wanted after frame 5, so nothing goes.
    EXPECT_FALSE(c.acquire({ 0, 7, 7 }, 5, slot, gone, evicted));
    // Up to frame 11 may go: the page wanted at 10 is the oldest, the pinned top page never goes.
    ASSERT_TRUE(c.acquire({ 0, 7, 7 }, 11, slot, gone, evicted));
    EXPECT_TRUE(evicted);
    EXPECT_EQ(gone, (PageId{ 0, 0, 0 }));
    EXPECT_EQ(c.find({ 0, 0, 0 }), ~0u);
    EXPECT_EQ(c.find({ 0, 7, 7 }), slot);
    EXPECT_NE(c.find({ 3, 0, 0 }), ~0u);
    c.release(slot);
    EXPECT_EQ(c.used(), 3u);
    EXPECT_EQ(c.find({ 0, 7, 7 }), ~0u);
}

TEST(VirtualTexture, APageIsMadeWithItsBorder) {
    const Layout l{ 4 }; // 512 texels
    const BakeJob j = bakeJob(l, { 0, 1, 2 }, 3, 1);
    EXPECT_FLOAT_EQ(j.atlasRect.x, float(3 * kSlot));
    EXPECT_FLOAT_EQ(j.atlasRect.y, float(kSlot));
    EXPECT_FLOAT_EQ(j.atlasRect.z - j.atlasRect.x, float(kSlot));
    // Texels 124 .. 260 of 512 across, 252 .. 388 down.
    EXPECT_FLOAT_EQ(j.uvRect.x, 124.0f / 512.0f);
    EXPECT_FLOAT_EQ(j.uvRect.y, 252.0f / 512.0f);
    EXPECT_FLOAT_EQ(j.uvRect.z, 136.0f / 512.0f);
    // A coarser page covers twice the ground per texel.
    const BakeJob top = bakeJob(l, { 2, 0, 0 }, 0, 0);
    EXPECT_FLOAT_EQ(top.uvRect.x, -16.0f / 512.0f);
    EXPECT_FLOAT_EQ(top.uvRect.z, 544.0f / 512.0f);
}

TEST(VirtualTexture, TheCheaperWaysCanBeSwitchedForAComparison) {
    // Benchmarks switch each option from outside the game.
    setEnv("KHY_VT_MIPS", "");
    setEnv("KHY_VT_COMPRESS", "");
    setEnv("KHY_VT_FEEDBACK", "");
    VirtualTextureOptions o;
    EXPECT_EQ(o.withEnvironment(), o);
    setEnv("KHY_VT_MIPS", "0");
    setEnv("KHY_VT_COMPRESS", "1");
    setEnv("KHY_VT_FEEDBACK", "8");
    const VirtualTextureOptions e = o.withEnvironment();
    EXPECT_FALSE(e.atlasMips);
    EXPECT_TRUE(e.compressed);
    EXPECT_EQ(e.feedbackSide, 8u);
    // Anything but 8 is one pixel in 16.
    setEnv("KHY_VT_FEEDBACK", "5");
    EXPECT_EQ(o.withEnvironment().feedbackSide, 4u);
    setEnv("KHY_VT_MIPS", "");
    setEnv("KHY_VT_COMPRESS", "");
    setEnv("KHY_VT_FEEDBACK", "");
}
