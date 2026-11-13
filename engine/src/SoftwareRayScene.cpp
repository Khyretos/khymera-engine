#include "SoftwareRayScene.h"
#include "kke/QueueWait.h"

#include "SubmitNow.h"
#include "kke/Profiler.h"
#include "kke/PipelineCache.h"
#include "kke/ShaderUtils.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace kke {

namespace {

// sw_rays.glsl's SwInstance.
struct SwInstance {
    glm::vec4 toObject[3]; // world to object, row by row
    glm::uvec4 info;       // kind (0 CWBVH, 1 refitted), first node, first triangle / prim, vertex stride
    glm::uvec4 addr;       // refitted: vertex and index addresses, low and high halves
    glm::vec4 range;       // x: highest point along the sun direction
};
static_assert(sizeof(SwInstance) == 96, "matches shaders/sw_rays.glsl's SwInstance");

// sw_refit.comp's Record.
struct RefitRecord {
    glm::uvec4 info; // first node, first prim, vertex stride
    glm::uvec4 addr; // vertices, indices
};
static_assert(sizeof(RefitRecord) == 32, "matches shaders/sw_refit.comp's Record");

// sw_gather.comp's push constants.
struct GatherPush {
    uint32_t vertices[2], indices[2], positions[2], outIndices[2];
    uint32_t stride, vertexCount, indexCount;
};
static_assert(sizeof(GatherPush) == 44, "matches shaders/sw_gather.comp's Push");

void split(VkDeviceAddress a, uint32_t out[2]) {
    out[0] = static_cast<uint32_t>(a & 0xffffffffu);
    out[1] = static_cast<uint32_t>(a >> 32);
}

constexpr VkBufferUsageFlags kShared = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
constexpr VkDeviceSize kNodeBytes = 16, kTriBytes = 16, kDynNodeBytes = 32, kPrimBytes = 4; // per unit of each shared buffer

void computeBarrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst, VkAccessFlags dstAccess) {
    VkMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &b, 0, nullptr, 0, nullptr);
}

} // namespace

SoftwareRayScene::SoftwareRayScene(VulkanDevice& device) : m_device(device) {
    VkDevice dev = device.device();
    std::array<VkDescriptorSetLayoutBinding, 4> b{};
    for (uint32_t i = 0; i < 4; ++i) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_refitSetLayout));
    VkPushConstantRange refitRange{ VK_SHADER_STAGE_COMPUTE_BIT, 0, 2 * sizeof(uint32_t) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_refitSetLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &refitRange;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_refitLayout));
    VkPushConstantRange gatherRange{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(GatherPush) };
    pl.setLayoutCount = 0;
    pl.pSetLayouts = nullptr;
    pl.pPushConstantRanges = &gatherRange;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_gatherLayout));
    m_refitPipeline = computePipeline("shaders/sw_refit.comp.spv", m_refitLayout);
    m_gatherPipeline = computePipeline("shaders/sw_gather.comp.spv", m_gatherLayout);

    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 * RayScene::kSlots };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = RayScene::kSlots;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &size;
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_pool));
    for (Slot& slot : m_slots) {
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = m_pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &m_refitSetLayout;
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &slot.refitSet));
        // An empty scene until the first build: no instances, a grid of no cells.
        ensureHostBuffer(slot.instances, sizeof(SwInstance));
        const std::array<uint32_t, 16> header{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x3F800000u /* cell 1 m */, 0, 0, 0 };
        ensureHostBuffer(slot.grid, sizeof(header));
        slot.grid->upload(header.data(), sizeof(header));
        ensureHostBuffer(slot.work, 16);
        ensureHostBuffer(slot.records, sizeof(RefitRecord));
    }
    pack(VK_NULL_HANDLE); // the shared buffers, empty
}

SoftwareRayScene::~SoftwareRayScene() {
    VkDevice dev = m_device.device();
    KKE_PROFILE_SCOPE("ray scene: GPU wait");
    waitDeviceIdle(dev);
    if (m_refitPipeline) vkDestroyPipeline(dev, m_refitPipeline, nullptr);
    if (m_gatherPipeline) vkDestroyPipeline(dev, m_gatherPipeline, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_refitLayout) vkDestroyPipelineLayout(dev, m_refitLayout, nullptr);
    if (m_gatherLayout) vkDestroyPipelineLayout(dev, m_gatherLayout, nullptr);
    if (m_refitSetLayout) vkDestroyDescriptorSetLayout(dev, m_refitSetLayout, nullptr);
}

VkPipeline SoftwareRayScene::computePipeline(const char* shader, VkPipelineLayout layout) {
    VkShaderModule comp = loadShaderModule(m_device, shader);
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = layout;
    VkPipeline p = VK_NULL_HANDLE;
    VK_CHECK(pipelinecache::createCompute(m_device.device(), &cp, &p));
    vkDestroyShaderModule(m_device.device(), comp, nullptr);
    return p;
}

void SoftwareRayScene::ensureHostBuffer(std::unique_ptr<Buffer>& buffer, VkDeviceSize bytes) {
    bytes = std::max<VkDeviceSize>(bytes, 16);
    if (buffer && buffer->size() >= bytes) return;
    // Growth only: a frame in flight may still read the old one.
    if (buffer) retire(std::move(buffer));
    buffer = std::make_unique<Buffer>(m_device, bytes + bytes / 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
}

RayScene::Geometry SoftwareRayScene::addTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices) {
    Geo g;
    g.cw = buildCompressedBvh(positions, indices);
    g.empty = g.cw.nodes.empty();
    g.nodeCount = static_cast<uint32_t>(g.cw.nodes.size());
    g.triCount = static_cast<uint32_t>(g.cw.tris.size());
    g.lo = g.cw.lo;
    g.hi = g.cw.hi;
    g.exactBounds = true;
    m_dirty = m_dirty || !g.empty;
    m_geometries.push_back(std::move(g));
    return static_cast<Geometry>(m_geometries.size() - 1);
}

void SoftwareRayScene::retire(std::unique_ptr<Buffer> buffer) {
    if (buffer) m_retired.emplace_back(m_builds, std::move(buffer));
}

RayScene::Geometry SoftwareRayScene::addDynamic(VkDeviceAddress vertices, uint32_t stride, uint32_t vertexCount, VkDeviceAddress indices,
                                                uint32_t indexCount, const std::vector<glm::vec3>* cpuPositions,
                                                const std::vector<uint32_t>* cpuIndices) {
    Geo g;
    g.dynamic = true;
    g.vertices = vertices;
    g.indices = indices;
    g.stride = stride;
    g.empty = !vertices || !indices || vertexCount == 0 || indexCount < 3;
    if (!g.empty && cpuPositions && cpuIndices && cpuPositions->size() >= vertexCount && cpuIndices->size() >= indexCount) {
        // The caller's copy of the same triangles: no readback, nothing waits.
        const std::vector<glm::vec3> positions(cpuPositions->begin(), cpuPositions->begin() + vertexCount);
        std::vector<uint32_t> idx(cpuIndices->begin(), cpuIndices->begin() + indexCount);
        for (uint32_t& i : idx) i = std::min(i, vertexCount - 1); // as the refit reads them: never past the vertices
        RefitBvh bvh = buildRefitBvh(positions, idx);
        g.empty = bvh.nodes.empty();
        g.nodeCount = static_cast<uint32_t>(bvh.nodes.size() / 2);
        g.triCount = static_cast<uint32_t>(bvh.prims.size());
        g.dynNodes = std::move(bvh.nodes);
        g.prims = std::move(bvh.prims);
        g.order = std::move(bvh.order);
        g.levels = std::move(bvh.levels);
        g.lo = bvh.lo;
        g.hi = bvh.hi;
    } else if (!g.empty) {
        // The vertices as they are now, read back once to build the tree (load time, or when a mesh's buffer changes).
        const VkDeviceSize positionBytes = VkDeviceSize(vertexCount) * sizeof(glm::vec4), indexBytes = VkDeviceSize(indexCount) * sizeof(uint32_t);
        Buffer out(m_device, positionBytes + indexBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                   VMA_MEMORY_USAGE_GPU_TO_CPU);
        GatherPush pc{};
        split(vertices, pc.vertices);
        split(indices, pc.indices);
        split(out.deviceAddress(), pc.positions);
        split(out.deviceAddress() + positionBytes, pc.outIndices);
        pc.stride = stride;
        pc.vertexCount = vertexCount;
        pc.indexCount = indexCount;
        KKE_PROFILE_SCOPE("ray scene: GPU wait");
        submitNow(m_device, [&](VkCommandBuffer cmd) {
            computeBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                           VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                           VK_ACCESS_SHADER_READ_BIT);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_gatherPipeline);
            vkCmdPushConstants(cmd, m_gatherLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
            vkCmdDispatch(cmd, (std::max(vertexCount, indexCount) + 63) / 64, 1, 1);
            computeBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
        });
        std::vector<glm::vec4> p4(vertexCount);
        std::vector<uint32_t> idx(indexCount);
        out.downloadAt(0, p4.data(), positionBytes);
        out.downloadAt(positionBytes, idx.data(), indexBytes);
        std::vector<glm::vec3> positions(p4.begin(), p4.end());
        for (uint32_t& i : idx) i = std::min(i, vertexCount - 1); // as the refit reads them: never past the vertices
        RefitBvh bvh = buildRefitBvh(positions, idx);
        g.empty = bvh.nodes.empty();
        g.nodeCount = static_cast<uint32_t>(bvh.nodes.size() / 2);
        g.triCount = static_cast<uint32_t>(bvh.prims.size());
        g.dynNodes = std::move(bvh.nodes);
        g.prims = std::move(bvh.prims);
        g.order = std::move(bvh.order);
        g.levels = std::move(bvh.levels);
        g.lo = bvh.lo;
        g.hi = bvh.hi;
    }
    m_dirty = m_dirty || !g.empty;
    m_geometries.push_back(std::move(g));
    return static_cast<Geometry>(m_geometries.size() - 1);
}

void SoftwareRayScene::refit(Geometry geometry, VkDeviceAddress vertices) {
    if (geometry >= m_geometries.size()) return;
    Geo& g = m_geometries[geometry];
    if (!g.alive || !g.dynamic || g.empty || !vertices) return;
    g.vertices = vertices;
    g.refitWanted = true;
}

void SoftwareRayScene::remove(Geometry geometry) {
    if (geometry >= m_geometries.size() || !m_geometries[geometry].alive) return;
    Geo& g = m_geometries[geometry];
    g.alive = false;
    if (g.packed)
        m_deadBytes += g.dynamic ? g.nodeCount * kDynNodeBytes + g.triCount * kPrimBytes : g.nodeCount * kNodeBytes + g.triCount * kTriBytes;
    const bool dynamic = g.dynamic;
    g = Geo{};
    g.alive = false;
    g.dynamic = dynamic;
    g.empty = true;
    // Packed again when that much is dead (or with the next geometry that comes).
    if (m_deadBytes > VkDeviceSize{16} * 1024u * 1024u) m_dirty = true;
}

void SoftwareRayScene::setBounds(Geometry geometry, const glm::vec3& lo, const glm::vec3& hi) {
    if (geometry >= m_geometries.size()) return;
    m_geometries[geometry].lo = lo;
    m_geometries[geometry].hi = hi;
    m_geometries[geometry].exactBounds = true;
}

void SoftwareRayScene::add(Geometry geometry, const glm::mat4& transform) {
    if (geometry >= m_geometries.size() || !m_geometries[geometry].alive || m_geometries[geometry].empty) return;
    m_instances.push_back({ geometry, transform });
}

void SoftwareRayScene::setSunGrid(const glm::vec3& towardsSun, const glm::vec3& centre, float radius) {
    m_sun = towardsSun;
    m_centre = centre;
    m_radius = radius;
}

void SoftwareRayScene::pack(VkCommandBuffer frameCmd) {
    // New buffers, written by the frame's commands; frames in flight keep reading the old ones (retired).
    // Four shared buffers; per buffer the pieces the GPU has (copied from
    // the old buffer) and those it hasn't (from a staging buffer).
    struct Target {
        VkDeviceSize unit;
        std::unique_ptr<Buffer>* buffer;
        std::vector<unsigned char> staging;
        std::vector<VkBufferCopy> fromOld, fromStaging;
        VkDeviceSize size = 0;
    };
    std::array<Target, 4> t{ { { kNodeBytes, &m_nodes, {}, {}, {}, 0 },
                               { kTriBytes, &m_tris, {}, {}, {}, 0 },
                               { kDynNodeBytes, &m_dynNodes, {}, {}, {}, 0 },
                               { kPrimBytes, &m_dynPrims, {}, {}, {}, 0 } } };
    auto place = [](Target& target, bool packed, uint32_t& base, uint32_t count, const void* data) {
        const VkDeviceSize bytes = VkDeviceSize(count) * target.unit;
        if (packed) {
            target.fromOld.push_back({ base * target.unit, target.size, bytes });
        } else {
            target.fromStaging.push_back({ target.staging.size(), target.size, bytes });
            const auto* p = static_cast<const unsigned char*>(data);
            target.staging.insert(target.staging.end(), p, p + bytes);
        }
        base = static_cast<uint32_t>(target.size / target.unit);
        target.size += bytes;
    };
    for (Geo& g : m_geometries) {
        if (!g.alive || g.empty) continue;
        if (g.dynamic) {
            place(t[2], g.packed, g.nodeBase, g.nodeCount, g.dynNodes.data());
            place(t[3], g.packed, g.triBase, g.triCount, g.prims.data());
        } else {
            place(t[0], g.packed, g.nodeBase, g.nodeCount, g.cw.nodes.data());
            place(t[1], g.packed, g.triBase, g.triCount, g.cw.tris.data());
        }
    }
    std::array<std::unique_ptr<Buffer>, 4> fresh, staging;
    for (size_t i = 0; i < t.size(); ++i) {
        fresh[i] = std::make_unique<Buffer>(m_device, std::max<VkDeviceSize>(t[i].size, 16), kShared, VMA_MEMORY_USAGE_GPU_ONLY);
        if (!t[i].staging.empty()) {
            staging[i] = std::make_unique<Buffer>(m_device, t[i].staging.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
            staging[i]->upload(t[i].staging.data(), t[i].staging.size());
        }
    }
    auto copy = [&](VkCommandBuffer cmd) {
        for (size_t i = 0; i < t.size(); ++i) {
            if (!t[i].fromOld.empty() && *t[i].buffer)
                vkCmdCopyBuffer(cmd, (*t[i].buffer)->handle(), fresh[i]->handle(), static_cast<uint32_t>(t[i].fromOld.size()), t[i].fromOld.data());
            if (!t[i].fromStaging.empty())
                vkCmdCopyBuffer(cmd, staging[i]->handle(), fresh[i]->handle(), static_cast<uint32_t>(t[i].fromStaging.size()),
                                t[i].fromStaging.data());
        }
    };
    if (frameCmd) {
        // The old buffers were last written by the refits of an earlier frame; the copies come before
        // this frame's refits and rays read the new ones.
        VkMemoryBarrier before{};
        before.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        before.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT;
        before.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(frameCmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1,
                             &before, 0, nullptr, 0, nullptr);
        copy(frameCmd);
        VkMemoryBarrier after{};
        after.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        after.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        after.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(frameCmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 1, &after, 0, nullptr, 0, nullptr);
        for (size_t i = 0; i < t.size(); ++i) {
            retire(std::move(*t[i].buffer));
            retire(std::move(staging[i]));
        }
    } else {
        submitNow(m_device, copy);
    }
    for (size_t i = 0; i < t.size(); ++i) *t[i].buffer = std::move(fresh[i]);
    // On the GPU now: the CPU copies go (the refit order stays, it's read every frame).
    for (Geo& g : m_geometries) {
        if (!g.alive || g.empty) continue;
        g.packed = true;
        g.cw = CompressedBvh{};
        g.dynNodes = {};
        g.prims = {};
    }
    m_deadBytes = 0;
    m_dirty = false;
}

void SoftwareRayScene::recordRefits(VkCommandBuffer cmd, Slot& slot) {
    std::vector<RefitRecord> records;
    std::vector<Geo*> wanted;
    size_t depth = 0;
    for (Geo& g : m_geometries) {
        if (!g.refitWanted) continue;
        g.refitWanted = false;
        if (!g.alive || g.empty || !g.packed || g.levels.size() < 2) continue;
        RefitRecord r;
        r.info = glm::uvec4(g.nodeBase, g.triBase, g.stride, 0u);
        r.addr = glm::uvec4(static_cast<uint32_t>(g.vertices & 0xffffffffu), static_cast<uint32_t>(g.vertices >> 32),
                            static_cast<uint32_t>(g.indices & 0xffffffffu), static_cast<uint32_t>(g.indices >> 32));
        records.push_back(r);
        wanted.push_back(&g);
        depth = std::max(depth, g.levels.size() - 1);
    }
    if (wanted.empty()) return;
    // Work items by depth, the deepest first: (node in the shared buffer, record).
    std::vector<glm::uvec2> work;
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    for (size_t d = depth; d-- > 0;) {
        const uint32_t first = static_cast<uint32_t>(work.size());
        for (size_t r = 0; r < wanted.size(); ++r) {
            const Geo& g = *wanted[r];
            if (d + 1 >= g.levels.size()) continue;
            for (uint32_t i = g.levels[d]; i < g.levels[d + 1]; ++i) work.push_back({ g.nodeBase + g.order[i], static_cast<uint32_t>(r) });
        }
        ranges.push_back({ first, static_cast<uint32_t>(work.size()) - first });
    }
    ensureHostBuffer(slot.work, work.size() * sizeof(glm::uvec2));
    ensureHostBuffer(slot.records, records.size() * sizeof(RefitRecord));
    slot.work->upload(work.data(), work.size() * sizeof(glm::uvec2));
    slot.records->upload(records.data(), records.size() * sizeof(RefitRecord));
    const std::array<VkDescriptorBufferInfo, 4> infos{ { { m_dynNodes->handle(), 0, VK_WHOLE_SIZE },
                                                        { m_dynPrims->handle(), 0, VK_WHOLE_SIZE },
                                                        { slot.work->handle(), 0, VK_WHOLE_SIZE },
                                                        { slot.records->handle(), 0, VK_WHOLE_SIZE } } };
    std::array<VkWriteDescriptorSet, 4> w{};
    for (uint32_t i = 0; i < 4; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = slot.refitSet;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w[i].pBufferInfo = &infos[i];
    }
    vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    // The vertices were written earlier this frame (GPU skinning, or the CPU), and last frame's rays may still read the nodes.
    computeBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                   VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_refitPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_refitLayout, 0, 1, &slot.refitSet, 0, nullptr);
    for (const auto& [first, count] : ranges) {
        if (count == 0) continue;
        const uint32_t push[2] = { first, count };
        vkCmdPushConstants(cmd, m_refitLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), push);
        vkCmdDispatch(cmd, (count + 63) / 64, 1, 1);
        // The next depth up reads these boxes; the rays after the last.
        computeBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                       VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
}

void SoftwareRayScene::build(VkCommandBuffer cmd, uint32_t slotIndex) {
    Slot& slot = m_slots[slotIndex % RayScene::kSlots];
    ++m_builds;
    // Buffers retired before the frames now in flight were recorded: nothing reads them any more.
    std::erase_if(m_retired, [this](const std::pair<uint64_t, std::unique_ptr<Buffer>>& r) { return r.first + RayScene::kSlots + 1 <= m_builds; });
    if (m_dirty) pack(cmd);
    recordRefits(cmd, slot);

    glm::vec3 u, v, s;
    sunAxes(m_sun, u, v, s);
    std::vector<SwInstance> records;
    std::vector<std::pair<glm::vec3, glm::vec3>> bounds;
    records.reserve(m_instances.size());
    bounds.reserve(m_instances.size());
    for (const Instance& in : m_instances) {
        const Geo& g = m_geometries[in.geometry];
        if (!g.alive || g.empty || !g.packed) continue;
        glm::vec3 lo = g.lo, hi = g.hi;
        if (!g.exactBounds) {
            // Skinned: the pose it was built in, with room for limbs to move.
            const glm::vec3 grow = (hi - lo) * 0.25f + glm::vec3(0.05f);
            lo -= grow;
            hi += grow;
        }
        glm::vec3 wlo(1e30f), whi(-1e30f);
        float top = -1e30f;
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 p = glm::vec3(in.transform * glm::vec4(c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z, 1.0f));
            wlo = glm::min(wlo, p);
            whi = glm::max(whi, p);
            top = std::max(top, glm::dot(p, s));
        }
        const glm::mat4 inv = glm::inverse(in.transform);
        SwInstance r;
        for (int row = 0; row < 3; ++row) r.toObject[row] = glm::vec4(inv[0][row], inv[1][row], inv[2][row], inv[3][row]);
        r.info = glm::uvec4(g.dynamic ? 1u : 0u, g.nodeBase, g.triBase, g.stride);
        r.addr = glm::uvec4(static_cast<uint32_t>(g.vertices & 0xffffffffu), static_cast<uint32_t>(g.vertices >> 32),
                            static_cast<uint32_t>(g.indices & 0xffffffffu), static_cast<uint32_t>(g.indices >> 32));
        r.range = glm::vec4(top, 0.0f, 0.0f, 0.0f);
        records.push_back(r);
        bounds.push_back({ wlo, whi });
    }
    const SunGrid grid = buildSunGrid(bounds, m_sun, m_centre, m_radius, kGridSize);
    std::vector<uint32_t> words(16);
    auto putVec = [&](size_t at, const glm::vec3& a, float w) {
        std::memcpy(&words[at], &a.x, sizeof(float) * 3);
        std::memcpy(&words[at + 3], &w, sizeof(float));
    };
    putVec(0, grid.u, grid.u0);
    putVec(4, grid.v, grid.v0);
    putVec(8, grid.s, grid.cell);
    words[12] = grid.size;
    words[13] = grid.everywhereFirst;
    words[14] = grid.everywhereCount;
    words.insert(words.end(), grid.cells.begin(), grid.cells.end());
    words.insert(words.end(), grid.entries.begin(), grid.entries.end());
    ensureHostBuffer(slot.instances, records.size() * sizeof(SwInstance));
    if (!records.empty()) slot.instances->upload(records.data(), records.size() * sizeof(SwInstance));
    ensureHostBuffer(slot.grid, words.size() * sizeof(uint32_t));
    slot.grid->upload(words.data(), words.size() * sizeof(uint32_t));
}

RayScene::SoftwareBuffers SoftwareRayScene::buffers(uint32_t slotIndex) const {
    const Slot& slot = m_slots[slotIndex % RayScene::kSlots];
    RayScene::SoftwareBuffers b;
    b.nodes = m_nodes->handle();
    b.tris = m_tris->handle();
    b.dynNodes = m_dynNodes->handle();
    b.dynPrims = m_dynPrims->handle();
    b.instances = slot.instances->handle();
    b.grid = slot.grid->handle();
    return b;
}

} // namespace kke
