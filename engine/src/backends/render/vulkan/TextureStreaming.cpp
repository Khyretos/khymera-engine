#include "kke/TextureStreaming.h"
#include "kke/Parse.h"

#include "kke/Application.h"
#include "Buffer.h"
#include "kke/CookedFile.h"
#include "kke/Log.h"
#include "VulkanRenderer.h"
#include "kke/Texture.h"
#include "VulkanCommandList.h"
#include "VulkanDevice.h"

#include <vk_mem_alloc.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <utility>

namespace kke {

namespace texstream {

uint32_t requestedResolution(uint32_t mask) {
    if (mask == 0) return 0;
    uint32_t bit = 1u << 31;
    while (!(mask & bit)) bit >>= 1;
    return bit;
}

// As model.frag (and Wicked's get_lod over a 65536-texel texture): the level a
// 65536-wide texture would be sampled at here, and the resolution under it.
uint32_t feedbackBit(const glm::vec2& dx, const glm::vec2& dy) {
    const glm::vec2 a = dx * 65536.0f, b = dy * 65536.0f;
    const float lod = 0.5f * std::log2(std::max(std::max(glm::dot(a, a), glm::dot(b, b)), 1e-12f));
    const uint32_t level = static_cast<uint32_t>(std::clamp(lod, 1.0f, 15.0f));
    return 65536u >> level;
}

size_t residentBytes(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels, uint32_t top) {
    size_t bytes = 0;
    for (uint32_t l = top; l < levels; ++l) bytes += ktx2::levelSize(pixelFormat, std::max(1u, width >> l), std::max(1u, height >> l));
    return bytes;
}

uint32_t tailTop(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels) {
    uint32_t top = 0;
    while (top + 1 < levels && residentBytes(pixelFormat, width, height, levels, top) > kTailBytes) ++top;
    return top;
}

Decision decide(uint32_t width, uint32_t height, uint32_t levels, uint32_t top, uint32_t tail, uint32_t requested, bool shortage,
                uint32_t unloadDelay, uint32_t unloadAfter) {
    Decision d{ top, unloadDelay };
    const uint32_t w = std::max(1u, width >> top), h = std::max(1u, height >> top);
    if (requested > 0 && requested >= std::min(w, h)) {
        // In: unloading stops at once; the level whose smaller side reaches what was asked.
        d.unloadDelay = 0;
        while (d.top > 0 && std::min(std::max(1u, width >> d.top), std::max(1u, height >> d.top)) < requested) --d.top;
        return d;
    }
    // Out: only once nothing has wanted this size for a while (sooner when short of memory), then fast.
    ++d.unloadDelay;
    if (d.unloadDelay < (shortage ? 4u : unloadAfter)) return d;
    while (d.top < tail && d.top + 1 < levels && std::max(1u, width >> d.top) > requested && std::max(1u, height >> d.top) > requested) ++d.top;
    return d;
}

} // namespace texstream

TextureStreamer::TextureStreamer(Application& app) : m_app(app) {
    VulkanDevice& device = app.device();
    m_supported = device.fragmentStores();
    const char* env = std::getenv("KKE_TEXTURE_STREAMING");
    if (env && std::strcmp(env, "0") == 0) m_supported = false;
    if (!m_supported) {
        log::get("Textures")->info("texture streaming off ({}): every texture loads whole",
                                   env ? "KKE_TEXTURE_STREAMING=0" : "this GPU's fragment shaders can't write buffers");
        return;
    }
    m_feedback = std::make_unique<Buffer>(device, kMaxSlots * sizeof(uint32_t),
                                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                          VMA_MEMORY_USAGE_GPU_ONLY);
    for (int i = 0; i < Renderer::kMaxFramesInFlight; ++i)
        m_readback.push_back(std::make_unique<Buffer>(device, kMaxSlots * sizeof(uint32_t), VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU));
    m_readbackFull.assign(m_readback.size(), false);
    if (const char* every = std::getenv("KKE_TEXTURE_STREAMING_LOG")) m_logEvery = static_cast<uint32_t>(std::max(0, kke::toInt(every)));
    m_thread = std::thread([this] { worker(); });
}

TextureStreamer::~TextureStreamer() {
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_quit = true;
    }
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

void TextureStreamer::setEnabled(bool on) {
    if (on == m_enabled) return;
    m_enabled = on;
    // Off: everything streamed loads whole (the textures stay streamable for when it is on again).
    if (!on)
        for (Id id = 1; id <= m_entries.size(); ++id) request(id, 0);
}

void TextureStreamer::setDetail(float detail) { m_detail = std::isfinite(detail) ? std::clamp(detail, 0.25f, 1.0f) : 1.0f; }

TextureStreamer::Id TextureStreamer::open(const std::string& path, bool srgb) {
    if (!enabled() || path.empty()) return 0;
    const std::string key = (srgb ? "c:" : "d:") + path;
    if (auto it = m_byKey.find(key); it != m_byKey.end()) return it->second;
    Id id = 0;
    VulkanDevice& device = m_app.device();
    const std::string source = Texture::ktx2Source(device, path, srgb);
    if (!source.empty()) {
        try {
            std::vector<uint8_t> bytes;
            ktx2::Image image;
            std::string why;
            if (cooked::readAssetFile(source, bytes, &why) && ktx2::read(bytes.data(), bytes.size(), image, &why) && ktx2::isSrgb(image.pixelFormat) == srgb) {
                Entry e;
                e.path = path;
                e.source = source;
                e.srgb = srgb;
                e.pixelFormat = image.pixelFormat;
                e.width = image.width;
                e.height = image.height;
                e.levels = static_cast<uint32_t>(image.levels.size());
                e.tail = texstream::tailTop(e.pixelFormat, e.width, e.height, e.levels);
                if (e.tail > 0) { // a texture that is all tail gains nothing
                    e.top = e.tail;
                    e.texture = std::make_unique<Texture>(device, image, e.top, srgb);
                    m_entries.push_back(std::move(e));
                    id = static_cast<Id>(m_entries.size());
                }
            }
        } catch (const std::exception& ex) {
            log::get("Textures")->warn("'{}' not streamed ({}): loaded whole", path, ex.what());
            id = 0;
        }
    }
    m_byKey[key] = id;
    return id;
}

const Texture* TextureStreamer::texture(Id id) const {
    return id > 0 && id <= m_entries.size() ? m_entries[id - 1].texture.get() : nullptr;
}

uint32_t TextureStreamer::feedbackSlot(std::span<const Id> ids) {
    std::vector<Id> streamed;
    for (Id id : ids)
        if (id > 0) streamed.push_back(id);
    if (streamed.empty() || m_slots.size() >= kMaxSlots) return 0;
    m_slots.push_back(std::move(streamed));
    return static_cast<uint32_t>(m_slots.size() - 1);
}

void TextureStreamer::pin(Id id) {
    if (id == 0 || id > m_entries.size()) return;
    if (m_entries[id - 1].pins++ == 0) request(id, 0);
}

void TextureStreamer::unpin(Id id) {
    if (id == 0 || id > m_entries.size()) return;
    Entry& e = m_entries[id - 1];
    if (e.pins > 0) --e.pins;
}

rhi::BufferRef TextureStreamer::feedback() const { return m_feedback ? rhi::VulkanCommandList::buffer(m_feedback->handle()) : rhi::BufferRef{}; }

void TextureStreamer::request(Id id, uint32_t top) {
    Entry& e = m_entries[id - 1];
    if (e.loading || top == e.top) return;
    e.loading = true;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        m_jobs.push_back({ id, e.source, top });
    }
    m_wake.notify_one();
}

// The streaming thread: reads each file and hands the parsed image back to the frame.
void TextureStreamer::worker() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> hold(m_lock);
            m_wake.wait(hold, [this] { return m_quit || !m_jobs.empty(); });
            if (m_quit) return;
            job = std::move(m_jobs.front());
            m_jobs.pop_front();
        }
        Done done{ job.id, job.top, std::make_unique<ktx2::Image>() };
        std::vector<uint8_t> bytes;
        if (!cooked::readAssetFile(job.source, bytes, nullptr) || !ktx2::read(bytes.data(), bytes.size(), *done.image, nullptr)) done.image.reset();
        const std::lock_guard<std::mutex> hold(m_lock);
        m_done.push_back(std::move(done));
    }
}

// Finished loads become textures (the upload is the only part on the frame, at most
// 32 MB of them a frame); the old one waits out the frames that may still draw it.
void TextureStreamer::finishLoads() {
    std::vector<Done> done;
    {
        const std::lock_guard<std::mutex> hold(m_lock);
        done.swap(m_done);
    }
    size_t uploaded = 0;
    for (size_t i = 0; i < done.size(); ++i) {
        Done& d = done[i];
        if (uploaded > size_t{32} * 1024u * 1024u) { // the rest next frame
            const std::lock_guard<std::mutex> hold(m_lock);
            for (size_t j = i; j < done.size(); ++j) m_done.push_back(std::move(done[j]));
            break;
        }
        Entry& e = m_entries[d.id - 1];
        e.loading = false;
        if (!d.image || static_cast<uint32_t>(d.image->levels.size()) != e.levels) {
            log::get("Textures")->warn("streaming '{}': '{}' could not be read again", e.path, e.source);
            continue;
        }
        try {
            auto texture = std::make_unique<Texture>(m_app.device(), *d.image, d.top, e.srgb);
            uploaded += texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, d.top);
            if (e.texture) m_app.renderer().retire(std::move(e.texture));
            e.texture = std::move(texture);
            e.top = d.top;
            ++m_swaps;
            for (const auto& listener : onReplaced) if (listener) listener(d.id);
        } catch (const std::exception& ex) {
            log::get("Textures")->warn("streaming '{}' failed: {}", e.path, ex.what());
        }
    }
}

size_t TextureStreamer::residentBytes() const {
    size_t bytes = 0;
    for (const Entry& e : m_entries) bytes += texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, e.top);
    return bytes;
}

// Short of memory: past the player's budget, or past 80% of the GPU's own (Wicked's threshold).
bool TextureStreamer::shortOfMemory() const {
    if (m_budget > 0) return residentBytes() > m_budget;
    VmaBudget budgets[VK_MAX_MEMORY_HEAPS] = {};
    vmaGetHeapBudgets(m_app.device().allocator(), budgets);
    const VkPhysicalDeviceMemoryProperties* props = nullptr;
    vmaGetMemoryProperties(m_app.device().allocator(), &props);
    for (uint32_t h = 0; props && h < props->memoryHeapCount; ++h)
        if ((props->memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && budgets[h].budget > 0 &&
            static_cast<double>(budgets[h].usage) > 0.8 * static_cast<double>(budgets[h].budget))
            return true;
    return false;
}

void TextureStreamer::frame(rhi::CommandList& list) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    if (!m_feedback) return;
    const uint32_t f = m_app.renderer().currentFrameIndex() % static_cast<uint32_t>(m_readback.size());
    // 1. What the frame that last used this slot wanted (its fence has passed).
    if (m_readbackFull[f] && m_slots.size() > 1) {
        std::vector<uint32_t> masks(m_slots.size());
        m_readback[f]->download(masks.data(), masks.size() * sizeof(uint32_t));
        for (size_t s = 1; s < masks.size(); ++s)
            if (masks[s])
                for (Id id : m_slots[s]) m_entries[id - 1].mask |= masks[s];
    }
    // 2. This frame's feedback: last frame's copied out, then cleared for this one.
    VkMemoryBarrier toCopy{};
    toCopy.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    toCopy.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    toCopy.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &toCopy, 0, nullptr, 0, nullptr);
    const VkBufferCopy region{ 0, 0, m_slots.size() * sizeof(uint32_t) };
    vkCmdCopyBuffer(cmd, m_feedback->handle(), m_readback[f]->handle(), 1, &region);
    VkMemoryBarrier copied{};
    copied.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    copied.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    copied.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &copied, 0, nullptr, 0, nullptr);
    vkCmdFillBuffer(cmd, m_feedback->handle(), 0, VK_WHOLE_SIZE, 0);
    VkMemoryBarrier cleared{};
    cleared.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    cleared.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    cleared.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &cleared, 0, nullptr, 0, nullptr);
    m_readbackFull[f] = true;
    // 3. Finished loads in.
    finishLoads();
    if (m_logEvery > 0 && ++m_frames % m_logEvery == 0) {
        const Stats s = stats();
        log::get("Textures")->info("streaming: {} textures, {:.2f} of {:.2f} MB on the GPU, {} loading, {} swaps", s.textures,
                                   static_cast<double>(s.residentBytes) / 1048576.0, static_cast<double>(s.fullBytes) / 1048576.0, s.loading, s.swaps);
    }
    // 4. Decisions.
    if (!m_enabled) return;
    const bool shortage = shortOfMemory();
    const size_t budget = m_budget;
    size_t resident = budget > 0 ? residentBytes() : 0;
    for (Id id = 1; id <= m_entries.size(); ++id) {
        Entry& e = m_entries[id - 1];
        uint32_t requested = texstream::requestedResolution(e.mask);
        e.mask = 0;
        if (e.loading) continue;
        if (e.pins > 0) {
            request(id, 0);
            continue;
        }
        // The player's detail: 0.5 asks for half (a power of two still), of what the texture has at most: up
        // close the screen asks for more than that, and half of more would still be all of it.
        if (requested > 0 && m_detail < 1.0f) {
            requested = std::min(requested, texstream::requestedResolution(std::max(e.width, e.height)));
            requested = std::max(1u, texstream::requestedResolution(static_cast<uint32_t>(static_cast<float>(requested) * m_detail)));
        }
        const texstream::Decision d = texstream::decide(e.width, e.height, e.levels, e.top, e.tail, requested, shortage, e.unloadDelay);
        e.unloadDelay = d.unloadDelay;
        if (d.top == e.top) continue;
        if (d.top < e.top && budget > 0) { // in: only while the player's budget has room
            const size_t more = texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, d.top) -
                                texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, e.top);
            if (resident + more > budget) continue;
            resident += more;
        }
        request(id, d.top);
    }
}

TextureStreamer::Stats TextureStreamer::stats() const {
    Stats s;
    s.textures = static_cast<uint32_t>(m_entries.size());
    for (const Entry& e : m_entries) {
        if (e.loading) ++s.loading;
        s.residentBytes += texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, e.top);
        s.fullBytes += texstream::residentBytes(e.pixelFormat, e.width, e.height, e.levels, 0);
    }
    s.swaps = m_swaps;
    return s;
}

} // namespace kke
