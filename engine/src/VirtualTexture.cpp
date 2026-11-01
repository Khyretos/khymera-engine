#include "kke/VirtualTexture.h"

#include "kke/Application.h"
#include "kke/Buffer.h"
#include "kke/Log.h"
#include "kke/Renderer.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace kke {

namespace vt {

uint32_t Layout::mips() const { return uint32_t(std::countr_zero(pages)) + 1; }

size_t Layout::offsetOf(uint32_t mip) const {
    size_t offset = 0;
    for (uint32_t m = 0; m < mip; ++m) offset += size_t(pagesAt(m)) * pagesAt(m);
    return offset;
}

size_t Layout::totalPages() const { return offsetOf(mips()); }

uint32_t pagesFor(float metres, float texelsPerMetre) {
    if (!(metres > 0.0f) || !(texelsPerMetre > 0.0f)) return 1;
    const double pages = std::ceil(double(metres) * double(texelsPerMetre) / double(kPage));
    if (pages >= double(kMaxPages)) return kMaxPages;
    return std::bit_ceil(std::max(1u, uint32_t(pages)));
}

// As terrain_vt.frag's vtLod: the mip whose texels are about a pixel apart here.
float lodFor(const Layout& layout, const glm::vec2& dx, const glm::vec2& dy, float bias) {
    const float n = float(layout.texels());
    const glm::vec2 a = dx * n, b = dy * n;
    const float lod = 0.5f * std::log2(std::max(std::max(glm::dot(a, a), glm::dot(b, b)), 1e-12f)) + bias;
    return std::clamp(lod, 0.0f, float(layout.mips() - 1));
}

PageId pageFor(const Layout& layout, const glm::vec2& uv, uint32_t mip) {
    const uint32_t n = layout.pagesAt(mip);
    const auto clampTo = [n](float v) { return uint32_t(std::clamp(int(std::floor(v * float(n))), 0, int(n) - 1)); };
    return { mip, clampTo(uv.x), clampTo(uv.y) };
}

PageTable::PageTable(const Layout& layout) : m_layout(layout) {
    for (uint32_t m = 0; m < layout.mips(); ++m) m_mips.emplace_back(size_t(layout.pagesAt(m)) * layout.pagesAt(m), 0u);
    m_dirty.resize(layout.mips());
    for (uint32_t m = 0; m < layout.mips(); ++m) m_dirty[m] = { 0, 0, layout.pagesAt(m) - 1, layout.pagesAt(m) - 1 };
}

bool PageTable::resident(const PageId& p) const {
    const uint32_t e = at(p.mip, p.x, p.y);
    return (e & kValid) && entryMip(e) == p.mip;
}

void PageTable::set(uint32_t mip, uint32_t x, uint32_t y, uint32_t e) {
    m_mips[mip][size_t(y) * m_layout.pagesAt(mip) + x] = e;
    Dirty& d = m_dirty[mip];
    d.x0 = std::min(d.x0, x);
    d.y0 = std::min(d.y0, y);
    d.x1 = std::max(d.x1, x);
    d.y1 = std::max(d.y1, y);
}

// Walks down from (mip, x, y). An entry already pointing at a page finer than `stop`
// (or no page: never, the top stays) belongs to that page, and so does everything
// under it: the walk ends there. Mapping takes over entries that pointed coarser
// than `stop`; unmapping hands back the ones that pointed at `stop` itself.
void PageTable::fill(uint32_t mip, uint32_t x, uint32_t y, uint32_t e, uint32_t stop, bool mapping) {
    const uint32_t cur = at(mip, x, y);
    const bool valid = (cur & kValid) != 0;
    if (valid && entryMip(cur) < stop) return;
    if (mapping ? (!valid || entryMip(cur) > stop) : (valid && entryMip(cur) == stop)) set(mip, x, y, e);
    if (mip == 0) return;
    for (uint32_t dy = 0; dy < 2; ++dy)
        for (uint32_t dx = 0; dx < 2; ++dx) fill(mip - 1, x * 2 + dx, y * 2 + dy, e, stop, mapping);
}

void PageTable::map(const PageId& p, uint32_t slotX, uint32_t slotY) {
    const uint32_t e = entry(slotX, slotY, p.mip);
    set(p.mip, p.x, p.y, e);
    if (p.mip == 0) return;
    for (uint32_t dy = 0; dy < 2; ++dy)
        for (uint32_t dx = 0; dx < 2; ++dx) fill(p.mip - 1, p.x * 2 + dx, p.y * 2 + dy, e, p.mip, true);
}

void PageTable::unmap(const PageId& p) {
    if (!resident(p)) return;
    // The parent's entry is already the finest page above: it covers this one's area now.
    const uint32_t back = p.mip + 1 < m_layout.mips() ? at(p.mip + 1, p.x / 2, p.y / 2) : 0u;
    set(p.mip, p.x, p.y, back);
    if (p.mip == 0) return;
    for (uint32_t dy = 0; dy < 2; ++dy)
        for (uint32_t dx = 0; dx < 2; ++dx) fill(p.mip - 1, p.x * 2 + dx, p.y * 2 + dy, back, p.mip, false);
}

void PageTable::clearDirty() {
    for (Dirty& d : m_dirty) d = {};
}

PageCache::PageCache(uint32_t slotsPerSide, const Layout& layout) : m_side(std::clamp(slotsPerSide, 1u, 255u)), m_layout(layout) {
    m_slots.resize(size_t(m_side) * m_side);
    m_where.assign(layout.totalPages(), 0u);
}

uint32_t PageCache::find(const PageId& p) const {
    const uint32_t w = m_where[m_layout.bitOf(p.mip, p.x, p.y)];
    return w ? w - 1 : ~0u;
}

bool PageCache::acquire(const PageId& p, uint64_t notSince, uint32_t& slot, PageId& evicted, bool& wasEvicted) {
    wasEvicted = false;
    if (m_used < capacity()) {
        for (uint32_t i = 0; i < capacity(); ++i)
            if (!m_slots[i].used) {
                slot = i;
                break;
            }
    } else {
        uint32_t best = ~0u;
        for (uint32_t i = 0; i < capacity(); ++i) {
            const Slot& s = m_slots[i];
            if (s.pinned || s.lastWanted > notSince) continue;
            // Least recently wanted first; between equals the finer page (cheaper to lose).
            if (best == ~0u || s.lastWanted < m_slots[best].lastWanted ||
                (s.lastWanted == m_slots[best].lastWanted && s.page.mip < m_slots[best].page.mip))
                best = i;
        }
        if (best == ~0u) return false;
        slot = best;
        evicted = m_slots[best].page;
        wasEvicted = true;
        m_where[m_layout.bitOf(evicted.mip, evicted.x, evicted.y)] = 0;
        --m_used;
    }
    Slot& s = m_slots[slot];
    s = Slot{};
    s.page = p;
    s.used = true;
    m_where[m_layout.bitOf(p.mip, p.x, p.y)] = slot + 1;
    ++m_used;
    return true;
}

void PageCache::release(uint32_t slot) {
    Slot& s = m_slots[slot];
    if (!s.used) return;
    m_where[m_layout.bitOf(s.page.mip, s.page.x, s.page.y)] = 0;
    s = Slot{};
    --m_used;
}

BakeJob bakeJob(const Layout& layout, const PageId& p, uint32_t slotX, uint32_t slotY) {
    BakeJob j;
    const float x0 = float(slotX * kSlot), y0 = float(slotY * kSlot);
    j.atlasRect = glm::vec4(x0, y0, x0 + float(kSlot), y0 + float(kSlot));
    const double perTexel = double(1u << p.mip) / double(layout.texels()); // uv per texel of this mip
    j.uvRect = glm::vec4(float((double(p.x) * kPage - kBorder) * perTexel), float((double(p.y) * kPage - kBorder) * perTexel),
                         float(double(kSlot) * perTexel), float(double(kSlot) * perTexel));
    return j;
}

} // namespace vt

namespace {

VkImageView makeView(VkDevice device, VkImage image, VkFormat format, uint32_t levels) {
    VkImageViewCreateInfo v{};
    v.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    v.image = image;
    v.viewType = VK_IMAGE_VIEW_TYPE_2D;
    v.format = format;
    v.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1 };
    VkImageView view = VK_NULL_HANDLE;
    VK_CHECK(vkCreateImageView(device, &v, nullptr, &view));
    return view;
}

VkSampler makeSampler(VkDevice device, bool linear, float maxLod) {
    VkSamplerCreateInfo s{};
    s.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    s.magFilter = s.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    s.maxLod = maxLod;
    VkSampler sampler = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSampler(device, &s, nullptr, &sampler));
    return sampler;
}

void imageBarrier(VkCommandBuffer cmd, VkImage image, uint32_t levels, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                  VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1 };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

} // namespace

bool VirtualTexture::supported(Application& app) {
    if (app.glTier() || !app.device().fragmentStores()) return false;
    const char* env = std::getenv("KKE_VIRTUAL_TEXTURE");
    return !(env && std::strcmp(env, "0") == 0);
}

VirtualTexture::VirtualTexture(Application& app, uint32_t pages, size_t cacheBytes, bool srgb) : m_app(app), m_srgb(srgb) {
    VulkanDevice& device = app.device();
    m_device = device.device();
    m_layout.pages = std::clamp(std::bit_ceil(std::max(1u, pages)), 1u, vt::kMaxPages);
    // The atlas: a square of slots about cacheBytes big, within what the GPU allows and 255 slots a side.
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(device.physicalDevice(), &props);
    const uint32_t maxSide = std::min({ props.limits.maxImageDimension2D, 255u * vt::kSlot, 16384u });
    const double side = std::sqrt(double(std::max<size_t>(cacheBytes, size_t(vt::kSlot) * vt::kSlot * 4 * 4)) / 4.0);
    const uint32_t slots = std::max(2u, std::min(uint32_t(side) / vt::kSlot, maxSide / vt::kSlot));
    m_atlasSize = slots * vt::kSlot;
    m_table = std::make_unique<vt::PageTable>(m_layout);
    m_cache = std::make_unique<vt::PageCache>(slots, m_layout);

    VmaAllocationCreateInfo gpuOnly{};
    gpuOnly.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    const VkFormat atlasFormat = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = atlasFormat;
    ii.extent = { m_atlasSize, m_atlasSize, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(vmaCreateImage(device.allocator(), &ii, &gpuOnly, &m_atlas, &m_atlasMem, nullptr));
    m_atlasView = makeView(m_device, m_atlas, atlasFormat, 1);
    m_atlasSampler = makeSampler(m_device, true, 0.0f);

    ii.format = VK_FORMAT_R32_UINT;
    ii.extent = { m_layout.pages, m_layout.pages, 1 };
    ii.mipLevels = m_layout.mips();
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VK_CHECK(vmaCreateImage(device.allocator(), &ii, &gpuOnly, &m_tableImage, &m_tableMem, nullptr));
    m_tableView = makeView(m_device, m_tableImage, VK_FORMAT_R32_UINT, m_layout.mips());
    m_tableSampler = makeSampler(m_device, false, float(m_layout.mips()));

    // The pass pages are made in: keeps what is there, ready to be sampled after.
    VkAttachmentDescription att{ 0, atlasFormat, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE,
                                 VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkAttachmentReference ref{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;
    VkSubpassDependency deps[2]{};
    // Earlier frames' sampling ends before a slot is drawn over.
    deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0,
                VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0 };
    deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };
    VkRenderPassCreateInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp.attachmentCount = 1;
    rp.pAttachments = &att;
    rp.subpassCount = 1;
    rp.pSubpasses = &sub;
    rp.dependencyCount = 2;
    rp.pDependencies = deps;
    VK_CHECK(vkCreateRenderPass(m_device, &rp, nullptr, &m_pass));
    VkFramebufferCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass = m_pass;
    fi.attachmentCount = 1;
    fi.pAttachments = &m_atlasView;
    fi.width = fi.height = m_atlasSize;
    fi.layers = 1;
    VK_CHECK(vkCreateFramebuffer(m_device, &fi, nullptr, &m_framebuffer));

    m_feedbackWords = (m_layout.totalPages() + 31) / 32;
    const VkDeviceSize feedbackBytes = m_feedbackWords * sizeof(uint32_t);
    m_feedback = std::make_unique<Buffer>(device, feedbackBytes,
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          VMA_MEMORY_USAGE_GPU_ONLY);
    const VkDeviceSize tableBytes = m_layout.totalPages() * sizeof(uint32_t);
    for (int i = 0; i < Renderer::kMaxFramesInFlight; ++i) {
        m_readback.push_back(std::make_unique<Buffer>(device, feedbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU));
        m_staging.push_back(std::make_unique<Buffer>(device, tableBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY));
    }
    m_readbackFull.assign(m_readback.size(), false);
    m_wantedBits.assign(m_feedbackWords, 0u);
    if (const char* every = std::getenv("KKE_VIRTUAL_TEXTURE_LOG")) m_logEvery = uint32_t(std::max(0, std::atoi(every)));
    log::get("Textures")->info("virtual texture: {} texels a side ({} mips), a {} px atlas holding {} pages ({:.1f} MB)", m_layout.texels(),
                               m_layout.mips(), m_atlasSize, m_cache->capacity(), double(m_atlasSize) * m_atlasSize * 4.0 / 1048576.0);
}

VirtualTexture::~VirtualTexture() {
    // The owner retires this object until the frames in flight are done with it.
    vkDestroyFramebuffer(m_device, m_framebuffer, nullptr);
    vkDestroyRenderPass(m_device, m_pass, nullptr);
    vkDestroySampler(m_device, m_atlasSampler, nullptr);
    vkDestroySampler(m_device, m_tableSampler, nullptr);
    vkDestroyImageView(m_device, m_atlasView, nullptr);
    vkDestroyImageView(m_device, m_tableView, nullptr);
    VmaAllocator allocator = m_app.device().allocator();
    vmaDestroyImage(allocator, m_atlas, m_atlasMem);
    vmaDestroyImage(allocator, m_tableImage, m_tableMem);
}

VkBuffer VirtualTexture::feedbackBuffer() const { return m_feedback->handle(); }

void VirtualTexture::invalidate(const glm::vec2& uvMin, const glm::vec2& uvMax) {
    const double texels = double(m_layout.texels());
    for (uint32_t i = 0; i < m_cache->capacity(); ++i) {
        vt::PageCache::Slot& s = m_cache->slot(i);
        if (!s.used) continue;
        const double perTexel = double(1u << s.page.mip) / texels;
        const double u0 = (double(s.page.x) * vt::kPage - vt::kBorder) * perTexel, v0 = (double(s.page.y) * vt::kPage - vt::kBorder) * perTexel;
        const double size = double(vt::kSlot) * perTexel;
        if (u0 > uvMax.x || v0 > uvMax.y || u0 + size < uvMin.x || v0 + size < uvMin.y) continue;
        s.stale = true;
    }
}

void VirtualTexture::invalidateAll() {
    for (uint32_t i = 0; i < m_cache->capacity(); ++i)
        if (m_cache->slot(i).used) m_cache->slot(i).stale = true;
}

// What the screen wanted two frames ago, with each page's coarser ancestors (they
// stand in while it is made, and trilinear reads the next one up).
void VirtualTexture::readFeedback(uint32_t f) {
    std::vector<uint32_t> words(m_feedbackWords);
    m_readback[f]->download(words.data(), words.size() * sizeof(uint32_t));
    std::fill(m_wantedBits.begin(), m_wantedBits.end(), 0u);
    m_wantedList.clear();
    const auto want = [this](const vt::PageId& p) {
        const size_t bit = m_layout.bitOf(p.mip, p.x, p.y);
        if (m_wantedBits[bit / 32] & (1u << (bit % 32))) return false;
        m_wantedBits[bit / 32] |= 1u << (bit % 32);
        m_wantedList.push_back(p);
        return true;
    };
    const uint32_t mips = m_layout.mips();
    for (uint32_t m = 0; m < mips; ++m) {
        const size_t first = m_layout.offsetOf(m), count = size_t(m_layout.pagesAt(m)) * m_layout.pagesAt(m);
        for (size_t w = first / 32; w <= (first + count - 1) / 32; ++w) {
            uint32_t bits = words[w];
            while (bits) {
                const uint32_t b = uint32_t(std::countr_zero(bits));
                bits &= bits - 1;
                const size_t bit = w * 32 + b;
                if (bit < first || bit >= first + count) continue;
                const uint32_t local = uint32_t(bit - first), n = m_layout.pagesAt(m);
                vt::PageId p{ m, local % n, local / n };
                while (want(p) && p.mip + 1 < mips) p = { p.mip + 1, p.x / 2, p.y / 2 };
            }
        }
    }
}

void VirtualTexture::schedule(std::vector<vt::PageId>& jobs) {
    const uint32_t top = m_layout.mips() - 1;
    // The top page always: everything falls back to it.
    if (!m_table->resident({ top, 0, 0 })) jobs.push_back({ top, 0, 0 });
    std::vector<vt::PageId> missing, stale;
    for (const vt::PageId& p : m_wantedList) {
        const uint32_t slot = m_cache->find(p);
        if (slot == ~0u) {
            if (p.mip != top) missing.push_back(p);
            continue;
        }
        m_cache->touch(slot, m_frame);
        if (m_cache->slot(slot).stale) stale.push_back(p);
    }
    m_missing = uint32_t(missing.size());
    // Coarse first: they stand in for the most screen.
    const auto coarseFirst = [](const vt::PageId& a, const vt::PageId& b) { return a.mip > b.mip; };
    std::stable_sort(missing.begin(), missing.end(), coarseFirst);
    std::stable_sort(stale.begin(), stale.end(), coarseFirst);
    for (const vt::PageId& p : missing) {
        if (jobs.size() >= bakesPerFrame) break;
        jobs.push_back(p);
    }
    for (const vt::PageId& p : stale) {
        if (jobs.size() >= bakesPerFrame) break;
        jobs.push_back(p);
    }
}

void VirtualTexture::uploadTable(VkCommandBuffer cmd) {
    const uint32_t f = m_app.renderer().currentFrameIndex() % uint32_t(m_staging.size());
    std::vector<VkBufferImageCopy> regions;
    const std::vector<vt::PageTable::Dirty>& dirty = m_table->dirty();
    for (uint32_t m = 0; m < m_layout.mips(); ++m) {
        const vt::PageTable::Dirty& d = dirty[m];
        if (d.empty()) continue;
        const uint32_t n = m_layout.pagesAt(m);
        const size_t base = m_layout.offsetOf(m);
        const std::vector<uint32_t>& level = m_table->level(m);
        for (uint32_t y = d.y0; y <= d.y1; ++y)
            m_staging[f]->uploadAt((base + size_t(y) * n + d.x0) * sizeof(uint32_t), &level[size_t(y) * n + d.x0], (d.x1 - d.x0 + 1) * sizeof(uint32_t));
        VkBufferImageCopy r{};
        r.bufferOffset = (base + size_t(d.y0) * n + d.x0) * sizeof(uint32_t);
        r.bufferRowLength = n;
        r.bufferImageHeight = 0;
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 };
        r.imageOffset = { int32_t(d.x0), int32_t(d.y0), 0 };
        r.imageExtent = { d.x1 - d.x0 + 1, d.y1 - d.y0 + 1, 1 };
        regions.push_back(r);
    }
    m_table->clearDirty();
    if (regions.empty()) return;
    imageBarrier(cmd, m_tableImage, m_layout.mips(), m_ready ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                 VK_PIPELINE_STAGE_TRANSFER_BIT);
    vkCmdCopyBufferToImage(cmd, m_staging[f]->handle(), m_tableImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(regions.size()), regions.data());
    imageBarrier(cmd, m_tableImage, m_layout.mips(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

void VirtualTexture::frame(VkCommandBuffer cmd) {
    ++m_frame;
    const uint32_t f = m_app.renderer().currentFrameIndex() % uint32_t(m_readback.size());
    if (!m_ready) {
        // A mid grey until the first pages arrive.
        imageBarrier(cmd, m_atlas, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        const VkClearColorValue grey{ { 0.5f, 0.5f, 0.5f, 0.8f } };
        const VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cmd, m_atlas, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &grey, 1, &all);
        imageBarrier(cmd, m_atlas, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    }
    // 1. What the frame that last used this slot wanted (its fence has passed).
    if (m_readbackFull[f]) readFeedback(f);

    // 2. Make what is missing, coarse first; the least recently wanted pages make room.
    std::vector<vt::PageId> pages;
    if (bake) schedule(pages);
    std::vector<vt::BakeJob> jobs;
    bool pressure = false;
    for (const vt::PageId& p : pages) {
        uint32_t slot = m_cache->find(p);
        if (slot != ~0u) {
            m_cache->slot(slot).stale = false; // made again in place
        } else {
            vt::PageId gone;
            bool wasEvicted = false;
            // Pages wanted in the last 8 reads stay: one pixel in 16 writes each frame, so a
            // sliver of a page may miss a read or two while it is still on screen.
            if (!m_cache->acquire(p, m_frame > 8 ? m_frame - 8 : 0, slot, gone, wasEvicted)) {
                pressure = true;
                continue;
            }
            if (wasEvicted) {
                m_table->unmap(gone);
                ++m_evicted;
            }
            m_cache->touch(slot, m_frame);
            if (p.mip == m_layout.mips() - 1) m_cache->pin(slot);
            m_table->map(p, slot % m_cache->slotsPerSide(), slot / m_cache->slotsPerSide());
        }
        jobs.push_back(vt::bakeJob(m_layout, p, slot % m_cache->slotsPerSide(), slot / m_cache->slotsPerSide()));
    }
    if (!jobs.empty()) {
        VkRenderPassBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        bi.renderPass = m_pass;
        bi.framebuffer = m_framebuffer;
        bi.renderArea = { { 0, 0 }, { m_atlasSize, m_atlasSize } };
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{ 0.0f, 0.0f, float(m_atlasSize), float(m_atlasSize), 0.0f, 1.0f };
        const VkRect2D sc{ { 0, 0 }, { m_atlasSize, m_atlasSize } };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        bake(cmd, jobs);
        vkCmdEndRenderPass(cmd);
    }
    m_bakedLastFrame = uint32_t(jobs.size());
    m_baked += jobs.size();

    // 3. The page table's changes.
    uploadTable(cmd);

    // 4. This frame's feedback: last frame's copied out, then cleared for this one.
    VkMemoryBarrier toCopy{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &toCopy, 0, nullptr, 0, nullptr);
    if (m_ready) {
        const VkBufferCopy region{ 0, 0, m_feedbackWords * sizeof(uint32_t) };
        vkCmdCopyBuffer(cmd, m_feedback->handle(), m_readback[f]->handle(), 1, &region);
        VkMemoryBarrier copied{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &copied, 0, nullptr, 0, nullptr);
        m_readbackFull[f] = true;
    }
    vkCmdFillBuffer(cmd, m_feedback->handle(), 0, VK_WHOLE_SIZE, 0);
    VkMemoryBarrier cleared{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &cleared, 0, nullptr, 0, nullptr);
    m_ready = true;

    // 5. Too small a cache for what the screen wants: ask for coarser mips, and back once it calms down.
    if (pressure) {
        m_calmFrames = 0;
        if (++m_pressureFrames >= 8 && m_bias < 4) {
            ++m_bias;
            m_pressureFrames = 0;
        }
    } else {
        m_pressureFrames = 0;
        if (m_bias > 0 && m_wantedList.size() * 5 < m_cache->capacity() && ++m_calmFrames >= 120) {
            --m_bias;
            m_calmFrames = 0;
        }
    }
    if (m_logEvery > 0 && m_frame % m_logEvery == 0) {
        const Stats s = stats();
        log::get("Textures")->info("virtual texture: {} of {} pages, {} wanted, {} missing, {} made ({} this frame), {} evicted, mip bias {}", s.resident,
                                   s.capacity, s.wanted, s.missing, s.baked, s.bakedLastFrame, s.evicted, s.mipBias);
    }
}

VirtualTexture::Stats VirtualTexture::stats() const {
    Stats s;
    s.capacity = m_cache->capacity();
    s.resident = m_cache->used();
    s.wanted = uint32_t(m_wantedList.size());
    s.missing = m_missing;
    s.bakedLastFrame = m_bakedLastFrame;
    s.baked = m_baked;
    s.evicted = m_evicted;
    s.mipBias = m_bias;
    s.atlasBytes = size_t(m_atlasSize) * m_atlasSize * 4;
    s.tableBytes = m_layout.totalPages() * sizeof(uint32_t);
    s.texels = m_layout.texels();
    return s;
}

} // namespace kke
