#include "kke/modules/BigCrowdModule.h"
#include "Buffer.h"
#include "QueueWait.h"

#include "SubmitNow.h"
#include "kke/Application.h"
#include "kke/Log.h"
#include "kke/Picking.h"
#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "kke/ShadowMap.h"
#include "kke/Texture.h"
#include "kke/TextureMips.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"
#include "VulkanCommandList.h"
#include "VulkanGpuDevice.h"

#include <stb_image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <map>
#include <span>
#include <stdexcept>
#include <utility>

namespace kke {

struct BigCrowdModule::Layered {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
};

struct BigCrowdModule::VulkanSide {
    VkDevice m_device = VK_NULL_HANDLE;
    Layered m_albedo, m_cardNormal, m_cardUv;
    // Set 2 of the draws, made by hand (storage buffers and texture arrays).
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    std::unique_ptr<rhi::BindGroupLayout> m_setLayoutRhi;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    std::unique_ptr<Pipeline> m_meshPipeline, m_cardPipeline, m_shadowPipeline;
    VkDescriptorSetLayout m_emptySetLayout = VK_NULL_HANDLE; // sets 0 and 1 of the motion pipeline
    VkPipelineLayout m_motionLayout = VK_NULL_HANDLE;
    VkPipeline m_motionPipeline = VK_NULL_HANDLE;
    VkRenderPass m_motionPass = VK_NULL_HANDLE;
    // Compute: culling and the plane's simulation.
    VkDescriptorSetLayout m_cullSetLayout = VK_NULL_HANDLE, m_simSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_cullLayout = VK_NULL_HANDLE, m_simLayout = VK_NULL_HANDLE;
    VkPipeline m_cullPipeline = VK_NULL_HANDLE, m_simPipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_computePool = VK_NULL_HANDLE;
    VkDescriptorSet m_cullSet = VK_NULL_HANDLE, m_simSet = VK_NULL_HANDLE;
};

namespace {

constexpr uint32_t kSetBindings = 13;  // crowd_common.glsl: 0-6 images, 7-12 buffers
constexpr uint32_t kCullBindings = 10; // crowd_cull.comp
constexpr uint32_t kSimBindings = 8;   // crowd_sim.comp
constexpr uint32_t kMaxLayerSize = 1024;
constexpr uint32_t kMaxBodies = 255;
constexpr uint32_t kMaxDraws = (kMaxBodies + 1) * kCrowdLevels;
constexpr uint32_t kCommandStride = 20; // VkDrawIndexedIndirectCommand
constexpr uint32_t kLocalSize = 256;

struct DrawPush {
    glm::mat4 model{ 1.0f };
    glm::vec4 material{ 0.0f };
    glm::vec4 tint{ 1.0f };
    glm::vec4 keep{ 0.0f };
    glm::vec4 emissive{ 0.0f };
};
static_assert(sizeof(DrawPush) == 128, "model_main.glsl's push constants");
struct ShadowPush {
    glm::mat4 lightViewProj;
};
struct MotionPush {
    glm::mat4 current, previous;
    glm::vec4 jitter;
};
struct CullPush {
    uint32_t agentCount, bodyCount, passCount, capacity, drawCount, mode, levels, cards;
    glm::vec4 lod, range;
};
struct SimPush {
    uint32_t count, cellsX, cellsZ, cellCap, mode, frame, collide, scenario;
    glm::vec4 time, grid;
};
static_assert(sizeof(CullPush) <= 128 && sizeof(SimPush) <= 128, "push constants: 128 bytes are guaranteed");
struct GpuPass {
    glm::vec4 planes[6];
    glm::vec4 eye, flags;
};
struct GpuBody {
    glm::uvec4 info;
    glm::vec4 card, cardLay, cull;
};
struct GpuClip {
    glm::uvec4 frames;
    glm::vec4 time;
};
struct GpuSim {
    glm::vec4 move, state;
};
static_assert(sizeof(GpuPass) == 128 && sizeof(GpuBody) == 64 && sizeof(GpuClip) == 32 && sizeof(GpuSim) == 32, "crowd shaders' std430 structs");

uint32_t groups(uint32_t n) { return (n + kLocalSize - 1) / kLocalSize; }

uint32_t grow(uint32_t need, uint32_t have, uint32_t least) {
    if (need <= have) return have;
    return std::max(need + need / 4, least);
}

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst, VkAccessFlags dstAccess) {
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = srcAccess;
    mb.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &mb, 0, nullptr, 0, nullptr);
}

// splitmix64: the plane's people from its seed, the same on every machine.
uint64_t mix(uint64_t& state) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}
float unit(uint64_t& state) { return static_cast<float>(mix(state) >> 40) / 16777216.0f; }

// An RGBA8 image at w x h from one of any size (nearest texel; box steps for halves).
std::vector<uint8_t> resized(std::vector<uint8_t> px, uint32_t sw, uint32_t sh, uint32_t w, uint32_t h, bool srgb) {
    while (sw >= w * 2 && sh >= h * 2) {
        std::vector<uint8_t> half(size_t(sw / 2) * (sh / 2) * 4);
        if (srgb) downsampleRgba8Srgb(px.data(), sw, sh, half.data(), sw / 2, sh / 2);
        else downsampleRgba8Linear(px.data(), sw, sh, half.data(), sw / 2, sh / 2);
        px = std::move(half);
        sw /= 2;
        sh /= 2;
    }
    if (sw == w && sh == h) return px;
    std::vector<uint8_t> out(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const uint32_t sx = std::min(sw - 1, x * sw / w), sy = std::min(sh - 1, y * sh / h);
            std::memcpy(&out[(size_t(y) * w + x) * 4], &px[(size_t(sy) * sw + sx) * 4], 4);
        }
    return out;
}

} // namespace

BigCrowdModule::BigCrowdModule() : m_vk(std::make_unique<VulkanSide>()) {}

BigCrowdModule::~BigCrowdModule() { shutdown(); }

// ---------------------------------------------------------------- bodies

std::vector<std::string> BigCrowdModule::variantsOf(const std::string& albedo) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    if (albedo.empty()) return out;
    out.push_back(albedo);
    const fs::path path(albedo);
    const std::string stem = path.stem().string();
    // "<prefix>_NN_X": two digits and a capital letter at the end.
    const size_t n = stem.size();
    if (n < 5 || stem[n - 2] != '_' || stem[n - 5] != '_' || !std::isdigit(static_cast<unsigned char>(stem[n - 4])) ||
        !std::isdigit(static_cast<unsigned char>(stem[n - 3])) || !std::isupper(static_cast<unsigned char>(stem[n - 1])))
        return out;
    const std::string prefix = stem.substr(0, n - 4);
    std::error_code ec;
    std::vector<std::string> others;
    for (const fs::directory_entry& e : fs::directory_iterator(path.parent_path().empty() ? fs::path(".") : path.parent_path(), ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != path.extension()) continue;
        const std::string s = e.path().stem().string();
        if (s.size() != n || s.compare(0, prefix.size(), prefix) != 0 || s == stem) continue;
        if (s[n - 2] != '_' || !std::isdigit(static_cast<unsigned char>(s[n - 4])) || !std::isdigit(static_cast<unsigned char>(s[n - 3])) ||
            !std::isupper(static_cast<unsigned char>(s[n - 1])))
            continue;
        others.push_back(e.path().string());
    }
    std::sort(others.begin(), others.end());
    out.insert(out.end(), others.begin(), others.end());
    return out;
}

int BigCrowdModule::addBody(CrowdBodyBake bake, std::vector<std::string> variants) {
    if (m_bodies.size() >= kMaxBodies || bake.bones == 0 || bake.bones > 255 || bake.vertices.empty()) return -1;
    if (variants.empty()) variants = variantsOf(bake.albedo);
    if (variants.empty()) variants.push_back(""); // white
    if (variants.size() > 255) variants.resize(255);
    BodyEntry e;
    e.bake = std::move(bake);
    e.variants = std::move(variants);
    for (const std::string& v : e.variants) {
        auto it = std::find(m_layerPaths.begin(), m_layerPaths.end(), v);
        if (it == m_layerPaths.end()) {
            if (m_layerPaths.size() >= 255) { // the shader's 8 bits: share the first
                e.layers.push_back(0);
                continue;
            }
            m_layerPaths.push_back(v);
            it = m_layerPaths.end() - 1;
        }
        e.layers.push_back(static_cast<uint32_t>(it - m_layerPaths.begin()));
    }
    m_bodies.push_back(std::move(e));
    m_bodiesDirty = true;
    return static_cast<int>(m_bodies.size() - 1);
}

std::vector<uint32_t> BigCrowdModule::variantCounts() const {
    std::vector<uint32_t> out;
    out.reserve(m_bodies.size());
    for (const BodyEntry& b : m_bodies) out.push_back(static_cast<uint32_t>(b.layers.size()));
    return out;
}

void BigCrowdModule::clearBodies() {
    stop();
    if (m_vk->m_device) waitDeviceIdle(m_vk->m_device);
    destroyBodies();
    m_bodies.clear();
    m_layerPaths.clear();
    m_bodiesDirty = false;
}

void BigCrowdModule::destroyLayered(Layered& l) {
    if (!m_vk->m_device) return;
    if (l.sampler) vkDestroySampler(m_vk->m_device, l.sampler, nullptr);
    if (l.view) vkDestroyImageView(m_vk->m_device, l.view, nullptr);
    if (l.image) vmaDestroyImage(m_app->device().allocator(), l.image, l.alloc);
    l = Layered{};
}

BigCrowdModule::Layered BigCrowdModule::makeLayered(const std::vector<std::vector<uint8_t>>& layers, uint32_t w, uint32_t h, bool srgb, bool mips,
                                                    bool nearest) {
    VulkanDevice& device = m_app->device();
    const uint32_t count = static_cast<uint32_t>(layers.size());
    // Every layer's chain one after another.
    std::vector<uint8_t> all;
    uint32_t levels = 1;
    std::vector<std::vector<VkDeviceSize>> offsets(count);
    for (uint32_t i = 0; i < count; ++i) {
        std::vector<uint8_t> chain;
        if (mips) levels = buildMipChainRgba8(layers[i].data(), w, h, srgb, chain);
        else chain = layers[i];
        VkDeviceSize at = all.size();
        uint32_t lw = w, lh = h;
        for (uint32_t l = 0; l < levels; ++l) {
            offsets[i].push_back(at);
            at += VkDeviceSize(lw) * lh * 4;
            lw = std::max(1u, lw / 2);
            lh = std::max(1u, lh / 2);
        }
        all.insert(all.end(), chain.begin(), chain.end());
    }
    Layered out;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = { w, h, 1 };
    ii.mipLevels = levels;
    ii.arrayLayers = count;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    VK_CHECK(vmaCreateImage(device.allocator(), &ii, &ai, &out.image, &out.alloc, nullptr));
    Buffer staging(device, std::max<VkDeviceSize>(all.size(), 4), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
    staging.upload(all.data(), all.size());
    std::vector<VkBufferImageCopy> copies;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t lw = w, lh = h;
        for (uint32_t l = 0; l < levels; ++l) {
            VkBufferImageCopy c{};
            c.bufferOffset = offsets[i][l];
            c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, l, i, 1 };
            c.imageExtent = { lw, lh, 1 };
            copies.push_back(c);
            lw = std::max(1u, lw / 2);
            lh = std::max(1u, lh / 2);
        }
    }
    submitNow(device, [&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.image = out.image;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, count };
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        vkCmdCopyBufferToImage(cmd, staging.handle(), out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(copies.size()), copies.data());
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    });
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = out.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vi.format = ii.format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, count };
    VK_CHECK(vkCreateImageView(m_vk->m_device, &vi, nullptr, &out.view));
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.mipmapMode = nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
    const VkSamplerAddressMode mode = nearest ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.addressModeU = si.addressModeV = si.addressModeW = mode;
    si.maxLod = static_cast<float>(levels);
    VK_CHECK(vkCreateSampler(m_vk->m_device, &si, nullptr, &out.sampler));
    return out;
}

void BigCrowdModule::destroyBodies() {
    m_vertices.reset();
    m_indices.reset();
    m_palette.reset();
    m_bodyTable.reset();
    m_clipTable.reset();
    m_drawTable.reset();
    destroyLayered(m_vk->m_albedo);
    destroyLayered(m_vk->m_cardNormal);
    destroyLayered(m_vk->m_cardUv);
    m_setsStale = true;
}

// The shared buffers and textures from every body: rare (load time), so it waits for the GPU.
void BigCrowdModule::buildBodies() {
    if (!m_supported) return;
    VulkanDevice& device = m_app->device();
    waitDeviceIdle(m_vk->m_device);
    destroyBodies();
    m_bodiesDirty = false;
    if (m_bodies.empty()) return;

    std::vector<CrowdVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<glm::vec4> palette;
    std::vector<GpuBody> bodies;
    std::vector<GpuClip> clips;
    m_allCards = true;
    for (uint32_t b = 0; b < m_bodies.size(); ++b) {
        BodyEntry& e = m_bodies[b];
        const CrowdBodyBake& k = e.bake;
        e.vertexBase = static_cast<uint32_t>(vertices.size());
        e.indexBase = static_cast<uint32_t>(indices.size());
        e.paletteBase = static_cast<uint32_t>(palette.size());
        vertices.insert(vertices.end(), k.vertices.begin(), k.vertices.end());
        indices.insert(indices.end(), k.indices.begin(), k.indices.end());
        palette.insert(palette.end(), k.palette.begin(), k.palette.end());
        GpuBody g{};
        g.info = glm::uvec4(e.paletteBase, k.bones, b * kCrowdActions, static_cast<uint32_t>(e.layers.size()));
        g.card = glm::vec4(k.cardCentre, k.cardRadius);
        g.cardLay = glm::vec4(static_cast<float>(k.cardViews), static_cast<float>(k.cardSize), static_cast<float>(k.cardPoses), k.height);
        g.cull = glm::vec4(k.radius, 0.0f, 0.0f, 0.0f);
        bodies.push_back(g);
        if (k.cardViews <= 1 || k.cardNormal.empty()) m_allCards = false;
        // A clip the body lacks plays its idle (or walk, or whatever it has).
        int fallback = -1;
        for (int a : { int(CrowdAction::Idle), int(CrowdAction::Walk) })
            if (fallback < 0 && k.clips[static_cast<size_t>(a)].frames > 0) fallback = a;
        for (size_t a = 0; a < kCrowdActions && fallback < 0; ++a)
            if (k.clips[a].frames > 0) fallback = static_cast<int>(a);
        for (size_t a = 0; a < kCrowdActions; ++a) {
            const CrowdClipBake& c = k.clips[a].frames > 0 || fallback < 0 ? k.clips[a] : k.clips[static_cast<size_t>(fallback)];
            GpuClip gc{};
            gc.frames = glm::uvec4(c.firstFrame, std::max(1u, c.frames), c.cardPose, c.cardPoses);
            gc.time = glm::vec4(c.fps, c.duration, c.speed, c.loop ? 1.0f : 0.0f);
            clips.push_back(gc);
        }
    }
    // The card's quad: corners 0-3 (crowd_card.vert makes them from gl_VertexIndex).
    m_cardQuadFirst = static_cast<uint32_t>(indices.size());
    for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) indices.push_back(i);

    // The draws, level after level (so one multi-draw covers a range of levels): x body * 4 + level.
    const uint32_t bodyCount = static_cast<uint32_t>(m_bodies.size());
    std::vector<glm::uvec4> draws;
    for (uint32_t level = 0; level < kCrowdLevels; ++level)
        for (uint32_t b = 0; b < bodyCount; ++b) {
            const BodyEntry& e = m_bodies[b];
            if (level < kCrowdMeshLevels) {
                const CrowdBodyBake::Range& r = e.bake.levels[level];
                draws.emplace_back(b * kCrowdLevels + level, r.count, e.indexBase + r.first, e.vertexBase);
            } else {
                draws.emplace_back(b * kCrowdLevels + level, m_allCards ? 6u : 0u, m_cardQuadFirst, 0u);
            }
        }

    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    auto make = [&](const void* data, size_t bytes, VkBufferUsageFlags usage) {
        return std::make_unique<Buffer>(Buffer::createDeviceLocal(device, data, std::max<size_t>(bytes, 16), usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT));
    };
    m_vertices = make(vertices.data(), vertices.size() * sizeof(CrowdVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    m_indices = make(indices.data(), indices.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    m_palette = make(palette.data(), palette.size() * sizeof(glm::vec4), storage);
    m_bodyTable = make(bodies.data(), bodies.size() * sizeof(GpuBody), storage);
    m_clipTable = make(clips.data(), clips.size() * sizeof(GpuClip), storage);
    m_drawTable = make(draws.data(), draws.size() * sizeof(glm::uvec4), storage);

    // Colour layers: every file once, at one size (the largest, at most kMaxLayerSize).
    std::vector<std::vector<uint8_t>> images(m_layerPaths.size());
    std::vector<glm::uvec2> sizes(m_layerPaths.size(), glm::uvec2(1));
    uint32_t w = 1, h = 1;
    for (size_t i = 0; i < m_layerPaths.size(); ++i) {
        if (m_layerPaths[i].empty()) continue;
        int iw = 0, ih = 0, n = 0;
        stbi_uc* px = stbi_load(m_layerPaths[i].c_str(), &iw, &ih, &n, 4);
        if (!px) {
            log::get(name())->warn("can't read {}: that layer is white", m_layerPaths[i]);
            continue;
        }
        images[i].assign(px, px + size_t(iw) * static_cast<size_t>(ih) * 4);
        stbi_image_free(px);
        sizes[i] = glm::uvec2(static_cast<uint32_t>(iw), static_cast<uint32_t>(ih));
        w = std::max(w, sizes[i].x);
        h = std::max(h, sizes[i].y);
    }
    while (w > kMaxLayerSize || h > kMaxLayerSize) {
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    for (size_t i = 0; i < images.size(); ++i) {
        if (images[i].empty()) images[i].assign(size_t(w) * h * 4, 255);
        else images[i] = resized(std::move(images[i]), sizes[i].x, sizes[i].y, w, h, true);
    }
    m_vk->m_albedo = makeLayered(images, w, h, true, true, false);

    // Cards: one layer per body, at the largest body's size. Each body's card is stretched to fill its
    // layer and read back by its own layout (GpuBody::cardLay: views, poses), so a body with fewer poses
    // (an animal that never sits: 9 instead of 10) only repeats texels, never loses any (task 133d: at
    // the first body's size a wider card was squeezed, and the town warned about the deer and moose).
    std::vector<std::vector<uint8_t>> normals, uvs;
    uint32_t cw = 1u, ch = 1u;
    if (m_allCards)
        for (const BodyEntry& e : m_bodies) {
            cw = std::max(cw, static_cast<uint32_t>(e.bake.cardWidth()));
            ch = std::max(ch, static_cast<uint32_t>(e.bake.cardHeight()));
        }
    for (const BodyEntry& e : m_bodies) {
        const CrowdBodyBake& k = e.bake;
        if (!m_allCards) {
            normals.emplace_back(4, 0);
            uvs.emplace_back(4, 0);
            continue;
        }
        const uint32_t kw = static_cast<uint32_t>(k.cardWidth()), kh = static_cast<uint32_t>(k.cardHeight());
        // Packed values: resampled by the nearest texel only.
        auto nearest = [&](const std::vector<uint8_t>& src) {
            if (kw == cw && kh == ch) return src;
            std::vector<uint8_t> out(size_t(cw) * ch * 4);
            for (uint32_t y = 0; y < ch; ++y)
                for (uint32_t x = 0; x < cw; ++x)
                    std::memcpy(&out[(size_t(y) * cw + x) * 4], &src[(size_t(y * kh / ch) * kw + x * kw / cw) * 4], 4);
            return out;
        };
        normals.push_back(nearest(k.cardNormal));
        uvs.push_back(nearest(k.cardUv));
    }
    m_vk->m_cardNormal = makeLayered(normals, cw, ch, false, false, true);
    m_vk->m_cardUv = makeLayered(uvs, cw, ch, false, false, true);
    m_setsStale = true;
    size_t tris = 0;
    for (const BodyEntry& e : m_bodies) tris += e.bake.triangleCount(0);
    log::get(name())->info("{} bodies ({} triangles at full detail), {} colour layers of {}x{}, cards {}", m_bodies.size(), tris, m_layerPaths.size(), w,
                           h, m_allCards ? "on" : "off (a body has none)");
}

// ---------------------------------------------------------------- set up

void BigCrowdModule::init(Application& app) {
    m_app = &app;
    m_vk->m_device = app.device().device();
    if (app.glTier() || !app.device().drawIndirectFirstInstance()) {
        log::get(name())->warn("big crowds need Vulkan with drawIndirectFirstInstance: off");
        return;
    }
    // Set 2: images for the fragment shaders, buffers for the vertex shaders.
    std::array<VkDescriptorSetLayoutBinding, kSetBindings> b{};
    for (uint32_t i = 0; i < kSetBindings; ++i) {
        const bool image = i < 7;
        b[i] = { i, image ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                 static_cast<VkShaderStageFlags>(image ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT), nullptr };
    }
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = kSetBindings;
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(m_vk->m_device, &li, nullptr, &m_vk->m_setLayout));
    m_vk->m_setLayoutRhi = rhi::VulkanBindGroupLayout::borrowed(m_vk->m_setLayout);
    VkDescriptorSetLayoutCreateInfo empty{};
    empty.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    VK_CHECK(vkCreateDescriptorSetLayout(m_vk->m_device, &empty, nullptr, &m_vk->m_emptySetLayout));
    const std::array<VkDescriptorPoolSize, 2> sizes{ { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7 }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6 } } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 1;
    pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pi.pPoolSizes = sizes.data();
    VK_CHECK(vkCreateDescriptorPool(m_vk->m_device, &pi, nullptr, &m_vk->m_pool));
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_vk->m_pool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &m_vk->m_setLayout;
    VK_CHECK(vkAllocateDescriptorSets(m_vk->m_device, &ai, &m_vk->m_set));
    // A normal map that says "none" (alpha 0: model_main.glsl keeps the vertex normal).
    const uint8_t flat[4] = { 128, 128, 255, 0 };
    m_flatNormal = std::make_unique<Texture>(app.device(), flat, 1, 1, Texture::LinearData{});
    try {
        createPipelines();
        createCompute();
    } catch (const std::exception& e) {
        // A game whose shader list lacks the crowd's: everything else still runs.
        log::get(name())->warn("no crowd shaders ({}): big crowds off", e.what());
        return;
    }
    for (Frame& f : m_frames) f.readback = std::make_unique<Buffer>(app.device(), 16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU);
    app.renderer().setExtraObjectMotionWriter(this, [this](const Renderer::ObjectMotionPass& pass) { recordMotion(pass); });
    m_supported = true;
    m_ready = true;
    if (m_bodiesDirty) buildBodies();
}

void BigCrowdModule::createPipelines() {
    Application& app = *m_app;
    PipelineConfig mesh;
    mesh.cullMode = rhi::CullMode::Back;
    mesh.frontFace = rhi::FrontFace::CounterClockwise; // as ModelModule's (BUG-040)
    mesh.customVertexBindings = { { 0, sizeof(CrowdVertex), false } };
    mesh.customVertexAttributes = {
        { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(CrowdVertex, position)) },
        { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(CrowdVertex, normal)) },
        { 2, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(CrowdVertex, uv)) },
        { 3, 0, rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(CrowdVertex, joints)) },
        { 4, 0, rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(CrowdVertex, weights)) },
    };
    mesh.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(DrawPush) };
    mesh.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_vk->m_setLayoutRhi.get(), &app.materialTextureLayout() };
    m_vk->m_meshPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/crowd.vert.spv", "shaders/crowd.frag.spv", mesh);

    PipelineConfig card = mesh;
    card.useVertexInput = false;
    card.customVertexBindings.clear();
    card.customVertexAttributes.clear();
    card.cullMode = rhi::CullMode::None;
    m_vk->m_cardPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/crowd_card.vert.spv", "shaders/crowd_card.frag.spv", card);

    PipelineConfig shadow = ShadowMap::casterConfig();
    shadow.customVertexBindings = mesh.customVertexBindings;
    shadow.customVertexAttributes = mesh.customVertexAttributes;
    shadow.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPush) };
    shadow.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_vk->m_setLayoutRhi.get() };
    m_vk->m_shadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/crowd_shadow.vert.spv", "shaders/shadow.frag.spv", shadow);
}

void BigCrowdModule::createCompute() {
    auto make = [&](uint32_t bindings, uint32_t push, const char* shader, VkDescriptorSetLayout& setLayout, VkPipelineLayout& layout, VkPipeline& pipe) {
        std::vector<VkDescriptorSetLayoutBinding> b(bindings);
        for (uint32_t i = 0; i < bindings; ++i) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = bindings;
        li.pBindings = b.data();
        VK_CHECK(vkCreateDescriptorSetLayout(m_vk->m_device, &li, nullptr, &setLayout));
        VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, push };
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        VK_CHECK(vkCreatePipelineLayout(m_vk->m_device, &pl, nullptr, &layout));
        VkShaderModule comp = loadShaderModule(m_app->device(), shader);
        VkComputePipelineCreateInfo cp{};
        cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = comp;
        cp.stage.pName = "main";
        cp.layout = layout;
        VK_CHECK(pipelinecache::createCompute(m_vk->m_device, &cp, &pipe));
        vkDestroyShaderModule(m_vk->m_device, comp, nullptr);
    };
    make(kCullBindings, sizeof(CullPush), "shaders/crowd_cull.comp.spv", m_vk->m_cullSetLayout, m_vk->m_cullLayout, m_vk->m_cullPipeline);
    make(kSimBindings, sizeof(SimPush), "shaders/crowd_sim.comp.spv", m_vk->m_simSetLayout, m_vk->m_simLayout, m_vk->m_simPipeline);
    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kCullBindings + kSimBindings };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 2;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &size;
    VK_CHECK(vkCreateDescriptorPool(m_vk->m_device, &pi, nullptr, &m_vk->m_computePool));
    const std::array<VkDescriptorSetLayout, 2> layouts{ m_vk->m_cullSetLayout, m_vk->m_simSetLayout };
    std::array<VkDescriptorSet, 2> sets{};
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_vk->m_computePool;
    ai.descriptorSetCount = 2;
    ai.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(m_vk->m_device, &ai, sets.data()));
    m_vk->m_cullSet = sets[0];
    m_vk->m_simSet = sets[1];
}

void BigCrowdModule::shutdown() {
    if (!m_vk->m_device) return;
    waitDeviceIdle(m_vk->m_device);
    if (m_app && m_supported) m_app->renderer().setExtraObjectMotionWriter(this, {});
    destroyBodies();
    m_agents.reset();
    m_prevAgents.reset();
    m_visible.reset();
    m_counts.reset();
    m_cursors.reset();
    m_commands.reset();
    m_statsBuffer.reset();
    m_passBuffer.reset();
    m_groupFirstBuffer.reset();
    m_sims.reset();
    m_obstacles.reset();
    m_obstacleCells.reset();
    m_cellCounts.reset();
    m_cellItems.reset();
    for (Frame& f : m_frames) f = Frame{};
    m_vk->m_meshPipeline.reset();
    m_vk->m_cardPipeline.reset();
    m_vk->m_shadowPipeline.reset();
    m_flatNormal.reset();
    m_vk->m_setLayoutRhi.reset();
    if (m_vk->m_motionPipeline) vkDestroyPipeline(m_vk->m_device, m_vk->m_motionPipeline, nullptr);
    if (m_vk->m_motionLayout) vkDestroyPipelineLayout(m_vk->m_device, m_vk->m_motionLayout, nullptr);
    if (m_vk->m_cullPipeline) vkDestroyPipeline(m_vk->m_device, m_vk->m_cullPipeline, nullptr);
    if (m_vk->m_simPipeline) vkDestroyPipeline(m_vk->m_device, m_vk->m_simPipeline, nullptr);
    if (m_vk->m_cullLayout) vkDestroyPipelineLayout(m_vk->m_device, m_vk->m_cullLayout, nullptr);
    if (m_vk->m_simLayout) vkDestroyPipelineLayout(m_vk->m_device, m_vk->m_simLayout, nullptr);
    if (m_vk->m_computePool) vkDestroyDescriptorPool(m_vk->m_device, m_vk->m_computePool, nullptr);
    if (m_vk->m_pool) vkDestroyDescriptorPool(m_vk->m_device, m_vk->m_pool, nullptr);
    for (VkDescriptorSetLayout l : { m_vk->m_setLayout, m_vk->m_emptySetLayout, m_vk->m_cullSetLayout, m_vk->m_simSetLayout })
        if (l) vkDestroyDescriptorSetLayout(m_vk->m_device, l, nullptr);
    m_vk->m_motionPipeline = m_vk->m_cullPipeline = m_vk->m_simPipeline = VK_NULL_HANDLE;
    m_vk->m_motionLayout = m_vk->m_cullLayout = m_vk->m_simLayout = VK_NULL_HANDLE;
    m_vk->m_computePool = m_vk->m_pool = VK_NULL_HANDLE;
    m_vk->m_setLayout = m_vk->m_emptySetLayout = m_vk->m_cullSetLayout = m_vk->m_simSetLayout = VK_NULL_HANDLE;
    m_capacity = m_passCapacity = m_visibleCapacity = 0;
    m_supported = m_ready = false;
    m_vk->m_device = VK_NULL_HANDLE;
}

// ---------------------------------------------------------------- people

void BigCrowdModule::stop() {
    m_count = 0;
    m_plane = false;
    m_uploadPending = false;
    m_upload.clear();
    m_culled = false;
}

void BigCrowdModule::setPeople(const std::vector<CrowdAgentGpu>& people) {
    m_plane = false;
    const uint32_t bodies = static_cast<uint32_t>(m_bodies.size());
    if (bodies == 0) {
        m_count = 0;
        return;
    }
    m_upload.resize(people.size());
    m_perBody.assign(bodies, 0);
    for (size_t i = 0; i < people.size(); ++i) {
        CrowdAgentGpu a = people[i];
        uint32_t body = a.look & 255u;
        if (body >= bodies) body = 0;
        const std::vector<uint32_t>& layers = m_bodies[body].layers;
        const uint32_t layer = layers.empty() ? 0u : layers[((a.look >> 8) & 255u) % layers.size()];
        a.look = (a.look & 0xFFFF0000u) | body | (layer << 8);
        m_upload[i] = a;
        ++m_perBody[body];
    }
    m_count = static_cast<uint32_t>(people.size());
    m_uploadPending = m_count > 0;
}

void BigCrowdModule::uploadNow(Buffer& to, const void* data, uint64_t bytes) {
    Buffer staging(m_app->device(), bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
    staging.upload(data, bytes);
    submitNow(m_app->device(), [&](VkCommandBuffer cmd) {
        const VkBufferCopy region{ 0, 0, bytes };
        vkCmdCopyBuffer(cmd, staging.handle(), to.handle(), 1, &region);
    });
}

namespace {
// Plane::obstacles are (x, z, radius).
bool insideObstacle(const std::vector<glm::vec3>& obstacles, glm::vec2 p, float margin) {
    for (const glm::vec3& o : obstacles)
        if (glm::length(p - glm::vec2(o.x, o.y)) < o.z + margin) return true;
    return false;
}
glm::vec2 outsideObstacles(const std::vector<glm::vec3>& obstacles, glm::vec2 p, float margin) {
    for (const glm::vec3& o : obstacles) {
        const glm::vec2 d = p - glm::vec2(o.x, o.y);
        const float len = glm::length(d);
        if (len >= o.z + margin) continue;
        p = glm::vec2(o.x, o.y) + (len > 1e-4f ? d / len : glm::vec2(1.0f, 0.0f)) * (o.z + margin);
    }
    return p;
}
} // namespace

void BigCrowdModule::startPlane(const Plane& plane) {
    if (!m_supported) return;
    if (m_bodiesDirty) buildBodies();
    if (m_bodies.empty() || plane.count == 0) {
        stop();
        return;
    }
    m_planeSettings = plane;
    const uint32_t count = plane.count;
    m_planeSide = std::sqrt(static_cast<float>(count) / std::max(plane.density, 0.001f));
    const float halfSide = m_planeSide * 0.5f;
    m_cell = std::max(0.5f, plane.personalSpace * 2.0f);
    m_cellsX = m_cellsZ = std::max(1u, static_cast<uint32_t>(std::ceil(m_planeSide / m_cell)));
    // Up to the densest a crowd gets: four people a square metre.
    m_cellCap = std::clamp(static_cast<uint32_t>(std::ceil(m_cell * m_cell * 4.0f)), 4u, 16u);

    uint64_t rng = plane.seed * 0x2545F4914F6CDD1Dull + 1;
    std::vector<CrowdAgentGpu> agents(count);
    std::vector<GpuSim> sims(count);
    const uint32_t bodies = static_cast<uint32_t>(m_bodies.size());
    m_perBody.assign(bodies, 0);
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t body = static_cast<uint32_t>(mix(rng) % bodies);
        const BodyEntry& e = m_bodies[body];
        const uint32_t layer = e.layers[mix(rng) % e.layers.size()];
        const bool runner = unit(rng) < plane.runners;
        const float speed = runner ? 3.0f + unit(rng) * 0.8f : 1.05f * (0.8f + unit(rng) * 0.4f); // as CrowdTownSettings::walkSpeed
        const uint32_t group = plane.scenario == 1 ? (i & 1u) : 0u;
        glm::vec2 pos{ (unit(rng) * 2.0f - 1.0f) * halfSide, (unit(rng) * 2.0f - 1.0f) * halfSide };
        glm::vec2 goal{ (unit(rng) * 2.0f - 1.0f) * halfSide * 0.95f, (unit(rng) * 2.0f - 1.0f) * halfSide * 0.95f };
        // Not inside a thing standing there: a few more tries, then pushed to its edge.
        for (int tries = 0; tries < 8 && insideObstacle(plane.obstacles, pos, 0.5f); ++tries)
            pos = { (unit(rng) * 2.0f - 1.0f) * halfSide, (unit(rng) * 2.0f - 1.0f) * halfSide };
        pos = outsideObstacles(plane.obstacles, pos, 0.5f);
        if (plane.scenario == 1) {
            // Two crowds, each starting on its side and heading for the other's.
            const float side = group == 0 ? -1.0f : 1.0f;
            pos.x = side * (0.2f + unit(rng) * 0.75f) * halfSide;
            goal = { -side * halfSide * 0.9f, pos.y + (unit(rng) - 0.5f) * 20.0f };
        }
        const CrowdAction action = runner ? CrowdAction::Run : CrowdAction::Walk;
        const CrowdClipBake& clip = e.bake.clips[static_cast<size_t>(action)];
        CrowdAgentGpu& a = agents[i];
        a.posYaw = glm::vec4(pos.x, plane.groundY, pos.y, std::atan2(goal.x - pos.x, goal.y - pos.y));
        a.look = crowdPackLook(body, 0, action, action, 1.0f) | (layer << 8);
        a.spare = unit(rng);
        a.phase = a.spare * std::max(clip.duration, 0.001f);
        a.fromPhase = a.phase;
        // The seed's 23 random bits in a float of [1, 2): never a NaN or a denormal a GPU might change.
        const uint32_t bits = (static_cast<uint32_t>(mix(rng)) & 0x007FFFFFu) | 0x3F800000u;
        float seed = 0.0f;
        std::memcpy(&seed, &bits, 4);
        sims[i].move = glm::vec4(0.0f, 0.0f, goal.x, goal.y);
        sims[i].state = glm::vec4(speed, 0.0f, static_cast<float>(group), seed);
        ++m_perBody[body];
    }
    waitDeviceIdle(m_vk->m_device);
    ensurePeopleBuffers(count, std::max(m_passCapacity, 1u + ShadowMap::kCascades));
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const uint32_t cells = m_cellsX * m_cellsZ;
    m_sims = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(count) * sizeof(GpuSim), storage, VMA_MEMORY_USAGE_GPU_ONLY);
    m_cellCounts = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(cells) * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
    m_cellItems = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(cells) * m_cellCap * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
    // The things standing in the crowd, and per cell the one whose edge is nearest (within 3 m of it).
    {
        std::vector<glm::vec4> obstacles;
        obstacles.reserve(plane.obstacles.size());
        for (const glm::vec3& o : plane.obstacles) obstacles.emplace_back(o.x, o.y, std::max(o.z, 0.1f), 0.0f);
        if (obstacles.empty()) obstacles.emplace_back(0.0f, 0.0f, 0.0f, 0.0f); // a buffer can't be empty
        std::vector<uint32_t> owner(cells, 0u);
        std::vector<float> nearest(plane.obstacles.empty() ? 0 : cells, 1e9f);
        constexpr float kReach = 3.0f;
        for (size_t k = 0; k < plane.obstacles.size(); ++k) {
            const glm::vec2 c(plane.obstacles[k].x, plane.obstacles[k].y);
            const float r = plane.obstacles[k].z;
            const int x0 = std::max(0, static_cast<int>(std::floor((c.x - r - kReach + halfSide) / m_cell)));
            const int x1 = std::min(static_cast<int>(m_cellsX) - 1, static_cast<int>(std::floor((c.x + r + kReach + halfSide) / m_cell)));
            const int z0 = std::max(0, static_cast<int>(std::floor((c.y - r - kReach + halfSide) / m_cell)));
            const int z1 = std::min(static_cast<int>(m_cellsZ) - 1, static_cast<int>(std::floor((c.y + r + kReach + halfSide) / m_cell)));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) {
                    const glm::vec2 mid((static_cast<float>(x) + 0.5f) * m_cell - halfSide, (static_cast<float>(z) + 0.5f) * m_cell - halfSide);
                    const float edge = glm::length(mid - c) - r;
                    const size_t cell = static_cast<size_t>(z) * m_cellsX + static_cast<size_t>(x);
                    if (edge > kReach + m_cell || edge >= nearest[cell]) continue;
                    nearest[cell] = edge;
                    owner[cell] = static_cast<uint32_t>(k) + 1u;
                }
        }
        m_obstacles = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(obstacles.size()) * sizeof(glm::vec4), storage, VMA_MEMORY_USAGE_GPU_ONLY);
        m_obstacleCells = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(cells) * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        uploadNow(*m_obstacles, obstacles.data(), obstacles.size() * sizeof(glm::vec4));
        uploadNow(*m_obstacleCells, owner.data(), owner.size() * 4);
    }
    uploadNow(*m_agents, agents.data(), agents.size() * sizeof(CrowdAgentGpu));
    uploadNow(*m_sims, sims.data(), sims.size() * sizeof(GpuSim));
    m_count = count;
    m_plane = true;
    m_uploadPending = false;
    m_simFrame = 0;
    m_setsStale = true;
    log::get(name())->info("plane: {} people on {:.0f} x {:.0f} m, collision {}, {} cells of {:.1f} m, {} thing(s) standing in it", count,
                           m_planeSide, m_planeSide, plane.collide ? "on" : "off", cells, m_cell, plane.obstacles.size());
}

// Growing is rare: it waits for the GPU and makes the buffers anew.
void BigCrowdModule::ensurePeopleBuffers(uint32_t count, uint32_t passes) {
    VulkanDevice& device = m_app->device();
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags dst = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    const bool agents = count > m_capacity || !m_agents;
    const bool passBuffers = passes > m_passCapacity || !m_counts;
    const uint64_t visibleNeed = uint64_t(std::max(count, m_capacity)) * std::max(passes, m_passCapacity);
    const bool visible = agents || passBuffers || visibleNeed > m_visibleCapacity;
    if (!agents && !passBuffers && !visible) return;
    waitDeviceIdle(m_vk->m_device);
    if (agents) {
        m_capacity = grow(count, m_capacity, 1024);
        m_agents = std::make_unique<Buffer>(device, VkDeviceSize(m_capacity) * sizeof(CrowdAgentGpu),
                                            storage | dst | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_GPU_ONLY);
        m_prevAgents = std::make_unique<Buffer>(device, VkDeviceSize(m_capacity) * sizeof(CrowdAgentGpu), storage | dst, VMA_MEMORY_USAGE_GPU_ONLY);
    }
    if (passBuffers) {
        m_passCapacity = std::max(passes, m_passCapacity);
        const VkDeviceSize counts = VkDeviceSize(m_passCapacity) * kMaxDraws * 4;
        m_counts = std::make_unique<Buffer>(device, counts, storage | dst, VMA_MEMORY_USAGE_GPU_ONLY);
        m_cursors = std::make_unique<Buffer>(device, counts, storage | dst, VMA_MEMORY_USAGE_GPU_ONLY);
        m_commands = std::make_unique<Buffer>(device, VkDeviceSize(m_passCapacity) * kMaxDraws * kCommandStride,
                                              storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, VMA_MEMORY_USAGE_GPU_ONLY);
        m_passBuffer = std::make_unique<Buffer>(device, VkDeviceSize(m_passCapacity) * sizeof(GpuPass), storage | dst, VMA_MEMORY_USAGE_GPU_ONLY);
        m_groupFirstBuffer = std::make_unique<Buffer>(device, VkDeviceSize(kMaxBodies + 1) * 4, storage | dst, VMA_MEMORY_USAGE_GPU_ONLY);
        m_statsBuffer = std::make_unique<Buffer>(device, 16, storage | dst | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_GPU_ONLY);
    }
    if (visible) {
        const uint64_t need = uint64_t(m_capacity) * m_passCapacity;
        m_visibleCapacity = static_cast<uint32_t>(std::min<uint64_t>(need, 0xFFFFFFFFull));
        m_visible = std::make_unique<Buffer>(device, VkDeviceSize(m_visibleCapacity) * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
    }
    m_setsStale = true;
}

void BigCrowdModule::writeSets() {
    if (!m_agents || !m_vertices || !m_counts) return;
    auto bufferInfo = [](const std::unique_ptr<Buffer>& b) { return VkDescriptorBufferInfo{ b->handle(), 0, VK_WHOLE_SIZE }; };
    // Draws: set 2.
    const Texture& white = m_app->defaultWhiteTexture();
    const std::array<VkDescriptorImageInfo, 7> images{ {
        { m_vk->m_albedo.sampler, m_vk->m_albedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { rhi::VulkanTexture::sampler(m_flatNormal->gpu()), rhi::VulkanTexture::view(m_flatNormal->gpu()), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { rhi::VulkanTexture::sampler(white.gpu()), rhi::VulkanTexture::view(white.gpu()), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { rhi::VulkanTexture::sampler(white.gpu()), rhi::VulkanTexture::view(white.gpu()), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { rhi::VulkanTexture::sampler(white.gpu()), rhi::VulkanTexture::view(white.gpu()), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_vk->m_cardNormal.sampler, m_vk->m_cardNormal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { m_vk->m_cardUv.sampler, m_vk->m_cardUv.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
    } };
    const std::array<VkDescriptorBufferInfo, 6> buffers{ { bufferInfo(m_agents), bufferInfo(m_prevAgents), bufferInfo(m_visible), bufferInfo(m_palette),
                                                           bufferInfo(m_bodyTable), bufferInfo(m_clipTable) } };
    std::array<VkWriteDescriptorSet, kSetBindings> w{};
    for (uint32_t i = 0; i < kSetBindings; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = m_vk->m_set;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        if (i < 7) {
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w[i].pImageInfo = &images[i];
        } else {
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[i].pBufferInfo = &buffers[i - 7];
        }
    }
    vkUpdateDescriptorSets(m_vk->m_device, kSetBindings, w.data(), 0, nullptr);
    // Culling.
    const std::array<VkDescriptorBufferInfo, kCullBindings> cull{ { bufferInfo(m_agents), bufferInfo(m_bodyTable), bufferInfo(m_passBuffer),
                                                                    bufferInfo(m_counts), bufferInfo(m_cursors), bufferInfo(m_visible),
                                                                    bufferInfo(m_drawTable), bufferInfo(m_commands), bufferInfo(m_groupFirstBuffer),
                                                                    bufferInfo(m_statsBuffer) } };
    std::array<VkWriteDescriptorSet, kCullBindings> cw{};
    for (uint32_t i = 0; i < kCullBindings; ++i) {
        cw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        cw[i].dstSet = m_vk->m_cullSet;
        cw[i].dstBinding = i;
        cw[i].descriptorCount = 1;
        cw[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        cw[i].pBufferInfo = &cull[i];
    }
    vkUpdateDescriptorSets(m_vk->m_device, kCullBindings, cw.data(), 0, nullptr);
    // The plane's simulation.
    if (m_sims) {
        const std::array<VkDescriptorBufferInfo, kSimBindings> sim{ { bufferInfo(m_agents), bufferInfo(m_prevAgents), bufferInfo(m_sims),
                                                                      bufferInfo(m_cellCounts), bufferInfo(m_cellItems), bufferInfo(m_clipTable),
                                                                      bufferInfo(m_obstacles), bufferInfo(m_obstacleCells) } };
        std::array<VkWriteDescriptorSet, kSimBindings> sw{};
        for (uint32_t i = 0; i < kSimBindings; ++i) {
            sw[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            sw[i].dstSet = m_vk->m_simSet;
            sw[i].dstBinding = i;
            sw[i].descriptorCount = 1;
            sw[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            sw[i].pBufferInfo = &sim[i];
        }
        vkUpdateDescriptorSets(m_vk->m_device, kSimBindings, sw.data(), 0, nullptr);
    }
    m_setsStale = false;
}

// ---------------------------------------------------------------- every frame

void BigCrowdModule::update(const UpdateContext& ctx) {
    m_simDt += ctx.dt;
    m_simTime += static_cast<double>(ctx.dt);
    m_stats.people = m_count;
    m_stats.gpuMoved = m_plane;
}

uint32_t BigCrowdModule::passCount() const { return m_app->frameViews().count * (1 + ShadowMap::kCascades); }

void BigCrowdModule::recordSim(rhi::CommandList& list) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    const Plane& p = m_planeSettings;
    SimPush pc{};
    pc.count = m_count;
    pc.cellsX = m_cellsX;
    pc.cellsZ = m_cellsZ;
    pc.cellCap = m_cellCap;
    pc.frame = m_simFrame++;
    pc.collide = p.collide ? 1u : 0u;
    pc.scenario = static_cast<uint32_t>(std::max(0, p.scenario));
    // At most a 20th of a second a step (a hitch doesn't throw people through each other).
    pc.time = glm::vec4(std::min(m_simDt, 0.05f), static_cast<float>(std::fmod(m_simTime, 3600.0)), m_planeSide * 0.5f, p.groundY);
    pc.grid = glm::vec4(m_cell, p.personalSpace, p.avoidance, p.stopChance);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_vk->m_simPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_vk->m_simLayout, 0, 1, &m_vk->m_simSet, 0, nullptr);
    auto step = [&](uint32_t mode, uint32_t n) {
        pc.mode = mode;
        vkCmdPushConstants(cmd, m_vk->m_simLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, groups(n), 1, 1);
        barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    };
    step(0, m_cellsX * m_cellsZ); // empty the grid
    step(1, m_count);             // everyone into their cell (last frame's places)
    step(2, m_count);             // move
}

void BigCrowdModule::recordCull(rhi::CommandList& list, uint32_t passes) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    const uint32_t bodies = static_cast<uint32_t>(m_bodies.size());
    const uint32_t drawCount = bodies * kCrowdLevels;
    CullPush pc{};
    pc.agentCount = m_count;
    pc.bodyCount = bodies;
    pc.passCount = passes;
    pc.capacity = m_capacity;
    pc.drawCount = drawCount;
    pc.levels = m_settings.levels ? 1u : 0u;
    pc.cards = m_settings.cards && m_allCards ? 1u : 0u;
    pc.lod = glm::vec4(m_settings.lodSizes, std::max(0.01f, m_settings.lodBias));
    pc.range = glm::vec4(m_settings.drawDistance, m_settings.shadows > 0 ? m_settings.shadowDistance : -1.0f, 0.0f, 0.0f);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_vk->m_cullPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_vk->m_cullLayout, 0, 1, &m_vk->m_cullSet, 0, nullptr);
    for (uint32_t mode : { 1u, 2u }) {
        pc.mode = mode;
        vkCmdPushConstants(cmd, m_vk->m_cullLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, groups(m_count), passes, 1);
        barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    pc.mode = 3;
    vkCmdPushConstants(cmd, m_vk->m_cullLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, groups(drawCount), passes, 1);
}

void BigCrowdModule::computeEveryFrame(const ComputeContext& ctx) {
    rhi::CommandList& list = *ctx.list;
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    m_culled = false;
    m_stats.drawCalls = m_drawCallsThisFrame;
    m_drawCallsThisFrame = 0;
    const float dt = m_simDt;
    m_simDt = 0.0f; // paused: no time passes for the plane
    if (!m_ready || !m_settings.show) return;
    if (m_bodiesDirty) buildBodies();
    const Application::FrameViews& fv = m_app->frameViews();
    if (m_bodies.empty() || m_count == 0 || fv.count == 0) return;
    const uint32_t passes = passCount();
    ensurePeopleBuffers(m_count, passes);
    if (m_setsStale) writeSets();
    if (m_setsStale) return;
    const uint32_t slot = m_app->frameSlot() % Renderer::kMaxFramesInFlight;
    Frame& f = m_frames[slot];
    // This slot's last stats are back (Renderer::beginFrame waited for its fence).
    if (f.readbackPending) {
        std::array<uint32_t, 4> s{};
        f.readback->download(s.data(), sizeof(s));
        m_stats.triangles = 0;
        for (uint32_t l = 0; l < kCrowdLevels; ++l) m_stats.drawn[l] = s[l];
        // Triangles: each level's people times the bodies' average at that level.
        for (uint32_t l = 0; l < kCrowdMeshLevels; ++l) {
            uint64_t sum = 0;
            for (const BodyEntry& e : m_bodies) sum += e.bake.triangleCount(static_cast<int>(l));
            m_stats.triangles += uint64_t(s[l]) * sum / m_bodies.size();
        }
        m_stats.triangles += uint64_t(s[3]) * 2;
        f.readbackPending = false;
    }

    // Last frame's draws are done with the shared buffers before they're
    // written again, and last frame's writes (its copies and compute) land
    // before this frame's: a write after a write needs the memory made
    // available, not just the order (sync validation's WRITE_AFTER_WRITE).
    barrier(cmd, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    const VkDeviceSize agentBytes = VkDeviceSize(m_count) * sizeof(CrowdAgentGpu);
    const VkBufferCopy whole{ 0, 0, agentBytes };
    // Last frame's people (motion vectors; the plane's step reads them).
    vkCmdCopyBuffer(cmd, m_agents->handle(), m_prevAgents->handle(), 1, &whole);
    if (m_uploadPending && !m_plane) {
        barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        if (!f.staging || f.stagingCapacity < m_count) {
            if (f.staging) m_app->retire(std::move(f.staging));
            f.stagingCapacity = grow(m_count, f.stagingCapacity, 1024);
            f.staging = std::make_unique<Buffer>(m_app->device(), VkDeviceSize(f.stagingCapacity) * sizeof(CrowdAgentGpu), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                                 VMA_MEMORY_USAGE_CPU_TO_GPU);
        }
        f.staging->upload(m_upload.data(), agentBytes);
        vkCmdCopyBuffer(cmd, f.staging->handle(), m_agents->handle(), 1, &whole);
        m_uploadPending = false;
    }
    // The passes: each view, then its cascades (pass = view * (1 + cascades) + 0, or 1 + cascade).
    std::vector<GpuPass> gp;
    gp.reserve(passes);
    const int shadowMax = std::clamp(m_settings.shadows, 1, kCrowdMeshLevels) - 1;
    for (uint32_t v = 0; v < fv.count; ++v) {
        const glm::vec4 eye(fv.eye[v], std::fabs(fv.proj[v][1][1]));
        auto add = [&](const glm::mat4& viewProj, bool shadow) {
            GpuPass p{};
            const Frustum fr = Frustum::fromViewProj(viewProj);
            for (int i = 0; i < 6; ++i) p.planes[i] = fr.planes[i];
            p.eye = eye;
            p.flags = glm::vec4(shadow ? 1.0f : 0.0f, static_cast<float>(shadowMax), static_cast<float>(v), 0.0f);
            gp.push_back(p);
        };
        add(fv.viewProj[v], false);
        for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) add(fv.cascades[v][c], true);
    }
    vkCmdUpdateBuffer(cmd, m_passBuffer->handle(), 0, gp.size() * sizeof(GpuPass), gp.data());
    // Each body's people start after the bodies before them (the same in every pass).
    std::vector<uint32_t> groupFirst(m_bodies.size(), 0);
    for (size_t b = 1; b < m_bodies.size(); ++b) groupFirst[b] = groupFirst[b - 1] + (b - 1 < m_perBody.size() ? m_perBody[b - 1] : 0u);
    vkCmdUpdateBuffer(cmd, m_groupFirstBuffer->handle(), 0, groupFirst.size() * 4, groupFirst.data());
    const VkDeviceSize countBytes = VkDeviceSize(passes) * m_bodies.size() * kCrowdLevels * 4;
    vkCmdFillBuffer(cmd, m_counts->handle(), 0, countBytes, 0);
    vkCmdFillBuffer(cmd, m_cursors->handle(), 0, countBytes, 0);
    vkCmdFillBuffer(cmd, m_statsBuffer->handle(), 0, 16, 0);
    barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

    if (m_plane) {
        m_simDt = dt;
        recordSim(list);
        m_simDt = 0.0f;
    }
    recordCull(list, passes);
    // The first view's people per level, read back when this slot comes round again.
    barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT |
                                                                                      VK_PIPELINE_STAGE_VERTEX_SHADER_BIT,
            VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_SHADER_READ_BIT);
    const VkBufferCopy stats{ 0, 0, 16 };
    vkCmdCopyBuffer(cmd, m_statsBuffer->handle(), f.readback->handle(), 1, &stats);
    f.readbackPending = true;
    m_culled = true;
}

void BigCrowdModule::drawLevels(rhi::CommandList& list, uint32_t pass, int firstLevel, int lastLevel) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    const uint32_t bodies = static_cast<uint32_t>(m_bodies.size());
    const uint32_t drawCount = bodies * kCrowdLevels;
    const uint32_t first = static_cast<uint32_t>(firstLevel) * bodies;
    const uint32_t n = static_cast<uint32_t>(lastLevel - firstLevel + 1) * bodies;
    const VkDeviceSize offset = (VkDeviceSize(pass) * drawCount + first) * kCommandStride;
    if (m_app->device().multiDrawIndirect()) {
        vkCmdDrawIndexedIndirect(cmd, m_commands->handle(), offset, n, kCommandStride);
        ++m_drawCallsThisFrame;
        return;
    }
    for (uint32_t i = 0; i < n; ++i) vkCmdDrawIndexedIndirect(cmd, m_commands->handle(), offset + VkDeviceSize(i) * kCommandStride, 1, kCommandStride);
    m_drawCallsThisFrame += n;
}

void BigCrowdModule::render(const RenderContext& ctx) {
    if (!m_culled || !ctx.list) return;
    rhi::CommandList& list = *ctx.list;
    const uint32_t pass = ctx.viewIndex * (1 + ShadowMap::kCascades);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, rhi::VulkanCommandList::group(m_vk->m_set), ctx.defaultMaterialGroup };
    DrawPush pc;
    pc.material = glm::vec4(0.0f, std::clamp(m_settings.roughness, 0.04f, 1.0f), 0.0f, 0.0f);
    pc.keep = glm::vec4(0.0f, 2.0f, 1.0f, 0.0f); // z: a character (no snow on people)
    const rhi::BufferRef indices = rhi::VulkanCommandList::buffer(m_indices->handle());
    m_vk->m_meshPipeline->bind(list);
    list.bindGroups(*m_vk->m_meshPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
    list.pushConstants(*m_vk->m_meshPipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
    list.bindVertexBuffer(0, rhi::VulkanCommandList::buffer(m_vertices->handle()), 0);
    list.bindIndexBuffer(indices, 0, rhi::IndexType::U32);
    drawLevels(*ctx.list, pass, 0, kCrowdMeshLevels - 1);
    if (m_settings.cards && m_allCards && m_settings.levels) {
        m_vk->m_cardPipeline->bind(list);
        list.bindGroups(*m_vk->m_cardPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
        list.pushConstants(*m_vk->m_cardPipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
        list.bindIndexBuffer(indices, 0, rhi::IndexType::U32);
        drawLevels(*ctx.list, pass, kCrowdCardLevel, kCrowdCardLevel);
    }
}

void BigCrowdModule::renderShadow(const ShadowRenderContext& ctx) {
    if (!m_culled || !ctx.list || m_settings.shadows <= 0 || ctx.cascade >= static_cast<uint32_t>(ShadowMap::kCascades)) return;
    const bool point = ctx.pointLight >= 0;
    if (point && !m_settings.pointShadows) return;
    rhi::CommandList& list = *ctx.list;
    // A point light's face: the people the first view draws at its nearest level (the GPU culled no
    // list for the face itself); the faces' own view clips the rest. A cascade: its own list.
    const uint32_t pass = point ? 0u : ctx.viewIndex * (1 + ShadowMap::kCascades) + 1 + ctx.cascade;
    const ShadowPush pc{ ctx.lightViewProj };
    m_vk->m_shadowPipeline->bind(list);
    const rhi::BindGroup set = rhi::VulkanCommandList::group(m_vk->m_set);
    list.bindGroups(*m_vk->m_shadowPipeline, 2, { &set, 1 });
    list.pushConstants(*m_vk->m_shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
    list.bindVertexBuffer(0, rhi::VulkanCommandList::buffer(m_vertices->handle()), 0);
    list.bindIndexBuffer(rhi::VulkanCommandList::buffer(m_indices->handle()), 0, rhi::IndexType::U32);
    drawLevels(*ctx.list, pass, 0, point ? 0 : std::clamp(m_settings.shadows, 1, kCrowdMeshLevels) - 1);
}

// Motion vectors for FSR: every person's own movement and pose, the first view's mesh levels.
void BigCrowdModule::recordMotion(const Renderer::ObjectMotionPass& pass) {
    if (!m_culled || !m_settings.motionVectors) return;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_app->device().physicalDevice(), &props);
    if (props.limits.maxPushConstantsSize < sizeof(MotionPush)) return; // such GPUs keep the camera's motion
    if (!m_vk->m_motionPipeline || m_vk->m_motionPass != rhi::VulkanCommandList::fromHandle<VkRenderPass>(pass.pass.handle)) {
        if (m_vk->m_motionPipeline) vkDestroyPipeline(m_vk->m_device, m_vk->m_motionPipeline, nullptr);
        if (!m_vk->m_motionLayout) {
            const VkPushConstantRange range{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MotionPush) };
            const std::array<VkDescriptorSetLayout, 3> layouts{ m_vk->m_emptySetLayout, m_vk->m_emptySetLayout, m_vk->m_setLayout };
            VkPipelineLayoutCreateInfo pl{};
            pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            pl.setLayoutCount = static_cast<uint32_t>(layouts.size());
            pl.pSetLayouts = layouts.data();
            pl.pushConstantRangeCount = 1;
            pl.pPushConstantRanges = &range;
            VK_CHECK(vkCreatePipelineLayout(m_vk->m_device, &pl, nullptr, &m_vk->m_motionLayout));
        }
        VkShaderModule vs = loadShaderModule(m_app->device(), "shaders/crowd_motion.vert.spv");
        VkShaderModule fs = loadShaderModule(m_app->device(), "shaders/motion_objects.frag.spv");
        std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";
        const VkVertexInputBindingDescription binding{ 0, sizeof(CrowdVertex), VK_VERTEX_INPUT_RATE_VERTEX };
        const std::array<VkVertexInputAttributeDescription, 5> attrs{ {
            { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(CrowdVertex, position)) },
            { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(CrowdVertex, normal)) },
            { 2, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<uint32_t>(offsetof(CrowdVertex, uv)) },
            { 3, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<uint32_t>(offsetof(CrowdVertex, joints)) },
            { 4, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<uint32_t>(offsetof(CrowdVertex, weights)) },
        } };
        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
        vi.pVertexAttributeDescriptions = attrs.data();
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps{};
        vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE; // only where this person is what the scene shows
        ds.depthWriteEnable = VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &blend;
        const std::array<VkDynamicState, 2> dyn{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{};
        dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dy.dynamicStateCount = static_cast<uint32_t>(dyn.size());
        dy.pDynamicStates = dyn.data();
        VkGraphicsPipelineCreateInfo gi{};
        gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gi.stageCount = static_cast<uint32_t>(stages.size());
        gi.pStages = stages.data();
        gi.pVertexInputState = &vi;
        gi.pInputAssemblyState = &ia;
        gi.pViewportState = &vps;
        gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms;
        gi.pDepthStencilState = &ds;
        gi.pColorBlendState = &cb;
        gi.pDynamicState = &dy;
        gi.layout = m_vk->m_motionLayout;
        gi.renderPass = rhi::VulkanCommandList::fromHandle<VkRenderPass>(pass.pass.handle);
        VK_CHECK(pipelinecache::createGraphics(m_vk->m_device, &gi, &m_vk->m_motionPipeline));
        vkDestroyShaderModule(m_vk->m_device, vs, nullptr);
        vkDestroyShaderModule(m_vk->m_device, fs, nullptr);
        m_vk->m_motionPass = rhi::VulkanCommandList::fromHandle<VkRenderPass>(pass.pass.handle);
    }
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(*pass.list);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_vk->m_motionPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_vk->m_motionLayout, 2, 1, &m_vk->m_set, 0, nullptr);
    const MotionPush push{ pass.jitteredViewProj, pass.previousViewProj, glm::vec4(pass.jitterNdc, 0.0f, 0.0f) };
    vkCmdPushConstants(cmd, m_vk->m_motionLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    const auto vb = m_vertices->handle();
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &zero);
    vkCmdBindIndexBuffer(cmd, m_indices->handle(), 0, VK_INDEX_TYPE_UINT32);
    drawLevels(*pass.list, 0, 0, kCrowdMeshLevels - 1);
}

} // namespace kke
