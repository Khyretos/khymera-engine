#include "GpuCuller.h"
#include "VulkanCommandList.h"
#include "QueueWait.h"

#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <cstring>

namespace khy {

namespace {

constexpr uint32_t kBindings = 9;

struct CullPush {
    uint32_t slotCount, levels, groupCount, capacity, drawCount, mode, fadeStep, switchCount; // fadeStep: float bits; switchCount bit 31: levels on
    glm::vec4 eye;     // xyz camera, w bias (LodLimits)
    glm::vec4 coarser[2];
    glm::vec4 finer[2];
    glm::uvec4 fixed;  // x insideCoarser, y insideFiner, z flat
};
static_assert(sizeof(CullPush) <= 128, "push constants: the guaranteed minimum is 128 bytes");

struct GpuView {
    glm::vec4 planes[6];
    glm::vec4 limits;  // x: the least half diagonal that is drawn (PF6), 0 = all; y: PF7 flags (1 tested, 2 occluders); zw: pyramid size
    glm::mat4 viewProj; // the pass's camera (PF7's test)
};
static_assert(sizeof(GpuView) == 176, "gpu_cull.comp's View (std430)");
static_assert(sizeof(CullPush) == 128, "GpuCuller::Late keeps 32 uints of it");

uint32_t grow(uint32_t need, uint32_t have, uint32_t least) {
    if (need <= have) return have;
    return std::max({ need + need / 2, least, have * 2 });
}

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags src, VkAccessFlags srcAccess, VkPipelineStageFlags dst, VkAccessFlags dstAccess) {
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = srcAccess;
    mb.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, src, dst, 0, 1, &mb, 0, nullptr, 0, nullptr);
}

} // namespace

GpuCuller::GpuCuller(VulkanDevice& device) : m_device(device) {
    VkDevice dev = device.device();
    std::array<VkDescriptorSetLayoutBinding, kBindings> b{};
    for (uint32_t i = 0; i < kBindings; ++i) b[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = kBindings;
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));
    const VkDescriptorSetLayoutBinding pyramid{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    li.bindingCount = 1;
    li.pBindings = &pyramid;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_pyramidLayout));
    const std::array<VkDescriptorSetLayout, 2> setLayouts{ m_setLayout, m_pyramidLayout };
    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(CullPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    pl.pSetLayouts = setLayouts.data();
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_pipelineLayout));
    VkShaderModule comp = loadShaderModule(m_device, "shaders/gpu_cull.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_pipelineLayout;
    cp.flags = VK_PIPELINE_CREATE_DISPATCH_BASE_BIT; // PF7: the passes after the first, on their own (vkCmdDispatchBase)
    VK_CHECK(pipelinecache::createCompute(dev, &cp, &m_pipeline));
    vkDestroyShaderModule(dev, comp, nullptr);

    constexpr uint32_t n = Renderer::kMaxFramesInFlight;
    const std::array<VkDescriptorPoolSize, 2> sizes{ { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kBindings * n }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, n } } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 2 * n;
    pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pi.pPoolSizes = sizes.data();
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_pool));
    std::array<VkDescriptorSetLayout, n> layouts;
    layouts.fill(m_setLayout);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = n;
    ai.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(dev, &ai, m_sets.data()));
    layouts.fill(m_pyramidLayout);
    VK_CHECK(vkAllocateDescriptorSets(dev, &ai, m_pyramidSets.data()));
    m_hiz = std::make_unique<HiZOcclusion>(device);
}

GpuCuller::~GpuCuller() {
    VkDevice dev = m_device.device();
    waitDeviceIdle(dev);
    if (m_pipeline) vkDestroyPipeline(dev, m_pipeline, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_pipelineLayout) vkDestroyPipelineLayout(dev, m_pipelineLayout, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
    if (m_pyramidLayout) vkDestroyDescriptorSetLayout(dev, m_pyramidLayout, nullptr);
}

void GpuCuller::setLayout(Layout layout) {
    m_layout = std::move(layout);
    m_layout.levels = std::max(1u, m_layout.levels);
    ++m_layoutVersion;
}

VkDeviceSize GpuCuller::commandOffset(uint32_t pass, uint32_t draw) const {
    return (static_cast<VkDeviceSize>(pass) * m_layout.draws.size() + draw) * kCommandStride;
}

// Growing is rare (more copies than ever before): it waits for the GPU and
// makes the shared buffers anew, so no frame in flight still reads the old.
void GpuCuller::ensureCapacity(uint32_t slots, uint32_t passes) {
    const uint32_t instances = m_layout.capacity * passes;
    const uint32_t counts = static_cast<uint32_t>(m_layout.groups.size()) * m_layout.levels * passes;
    const uint32_t draws = static_cast<uint32_t>(m_layout.draws.size()) * passes;
    const uint32_t groups = static_cast<uint32_t>(m_layout.groups.size());
    const bool fits = slots <= m_slotCapacity && passes <= m_passCapacity && instances <= m_instanceCapacity && counts <= m_countCapacity &&
                      draws <= m_drawCapacity && groups <= m_groupCapacity;
    if (fits && m_slotBuffer) return;
    waitDeviceIdle(m_device.device());
    const bool newPool = slots > m_slotCapacity || !m_slotBuffer;
    m_slotCapacity = grow(slots, m_slotCapacity, 1024);
    m_passCapacity = std::max(passes, m_passCapacity);
    m_instanceCapacity = grow(instances, m_instanceCapacity, 1024);
    m_countCapacity = grow(counts, m_countCapacity, 256);
    m_drawCapacity = grow(draws, m_drawCapacity, 256);
    m_groupCapacity = grow(groups, m_groupCapacity, 64);
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkBufferUsageFlags dst = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    // The old buffers may still be named by commands already recorded into this frame's command buffer (record() runs more
    // than once a frame): they go to the device's deferred list, not out at once.
    if (newPool) {
        m_device.retire(std::move(m_slotBuffer));
        m_device.retire(std::move(m_lods));
        m_slotBuffer = std::make_unique<Buffer>(m_device, VkDeviceSize(m_slotCapacity) * sizeof(GpuCullSlot), storage | dst, BufferMemory::Device);
        m_lods = std::make_unique<Buffer>(m_device, VkDeviceSize(m_slotCapacity) * kLodStateBytes, storage | dst | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, // KHY_LOD_DUMP reads it back
                                         BufferMemory::Device);
    }
    m_device.retire(std::move(m_counts));
    m_device.retire(std::move(m_cursors));
    m_device.retire(std::move(m_out));
    m_device.retire(std::move(m_commands));
    m_counts = std::make_unique<Buffer>(m_device, VkDeviceSize(m_countCapacity) * 4, storage | dst, BufferMemory::Device);
    m_cursors = std::make_unique<Buffer>(m_device, VkDeviceSize(m_countCapacity) * 4, storage | dst, BufferMemory::Device);
    m_out = std::make_unique<Buffer>(m_device, VkDeviceSize(m_instanceCapacity) * kInstanceStride, storage | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                     BufferMemory::Device);
    m_commands = std::make_unique<Buffer>(m_device, VkDeviceSize(m_drawCapacity) * kCommandStride, storage | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                          BufferMemory::Device);
    for (Frame& f : m_frames) {
        m_device.retire(std::move(f.views));
        m_device.retire(std::move(f.groups));
        m_device.retire(std::move(f.draws));
        f.views = std::make_unique<Buffer>(m_device, VkDeviceSize(m_passCapacity) * sizeof(GpuView), storage, BufferMemory::Upload);
        f.groups = std::make_unique<Buffer>(m_device, VkDeviceSize(m_groupCapacity) * sizeof(glm::uvec2), storage, BufferMemory::Upload);
        f.draws = std::make_unique<Buffer>(m_device, VkDeviceSize(m_drawCapacity) * sizeof(glm::uvec4), storage, BufferMemory::Upload);
        f.layoutVersion = ~0ull;
    }
    if (newPool) {
        // A fresh copy holds nothing: every slot goes up again, levels start over.
        m_lodsCleared = false;
    }
    m_setsStale = true;
}

void GpuCuller::writeSets() {
    for (uint32_t s = 0; s < m_sets.size(); ++s) {
        const Frame& f = m_frames[s];
        const std::array<VkDescriptorBufferInfo, kBindings> info{ {
            { m_slotBuffer->handle(), 0, VK_WHOLE_SIZE },
            { f.groups->handle(), 0, VK_WHOLE_SIZE },
            { f.views->handle(), 0, VK_WHOLE_SIZE },
            { m_counts->handle(), 0, VK_WHOLE_SIZE },
            { m_cursors->handle(), 0, VK_WHOLE_SIZE },
            { m_lods->handle(), 0, VK_WHOLE_SIZE },
            { m_out->handle(), 0, VK_WHOLE_SIZE },
            { f.draws->handle(), 0, VK_WHOLE_SIZE },
            { m_commands->handle(), 0, VK_WHOLE_SIZE },
        } };
        std::array<VkWriteDescriptorSet, kBindings> w{};
        for (uint32_t i = 0; i < kBindings; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = m_sets[s];
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[i].pBufferInfo = &info[i];
        }
        vkUpdateDescriptorSets(m_device.device(), kBindings, w.data(), 0, nullptr);
    }
    m_setsStale = false;
}

void GpuCuller::record(VkCommandBuffer cmd, uint32_t frame, GpuCullSlots& slots, const std::vector<std::array<glm::vec4, 6>>& planes,
                       const Lod& lod) {
    const uint32_t passes = static_cast<uint32_t>(planes.size());
    if (passes == 0 || m_layout.draws.empty() || slots.size() == 0) return;
    const bool newPool = !m_slotBuffer || slots.size() > m_slotCapacity;
    ensureCapacity(slots.size(), passes);
    if (newPool) slots.markAllDirty();
    if (m_setsStale) writeSets();
    const uint32_t fi = frame % Renderer::kMaxFramesInFlight;
    Frame& f = m_frames[fi];

    // This frame slot's last use is done (Renderer::beginFrame's fence): its
    // host-visible buffers can be written.
    std::vector<GpuView> views(passes);
    for (uint32_t p = 0; p < passes; ++p) {
        for (int i = 0; i < 6; ++i) views[p].planes[i] = planes[p][static_cast<size_t>(i)];
        views[p].limits = glm::vec4(p < lod.minRadius.size() ? lod.minRadius[p] : 0.0f, p < lod.lodBias.size() ? 16.0f * float(lod.lodBias[p]) : 0.0f, 0.0f, 0.0f);
        views[p].viewProj = lod.occlusion.viewProj;
    }
    const bool occlusion = lod.occlusion.on && passes > 1;
    if (occlusion) {
        const VkExtent2D e = m_hiz->extent();
        views[0].limits = glm::vec4(views[0].limits.x, 1.0f, static_cast<float>(e.width), static_cast<float>(e.height));
        if (lod.occlusion.occluders < passes) views[lod.occlusion.occluders].limits.y = 2.0f;
    }
    f.views->upload(views.data(), views.size() * sizeof(GpuView));
    if (f.layoutVersion != m_layoutVersion) {
        f.groups->upload(m_layout.groups.data(), m_layout.groups.size() * sizeof(glm::uvec2));
        std::vector<glm::uvec4> draws(m_layout.draws.size());
        for (size_t i = 0; i < draws.size(); ++i) {
            const Draw& d = m_layout.draws[i];
            draws[i] = glm::uvec4(d.groupLevel, d.indexCount, d.firstIndex, static_cast<uint32_t>(d.vertexOffset));
        }
        f.draws->upload(draws.data(), draws.size() * sizeof(glm::uvec4));
        f.layoutVersion = m_layoutVersion;
    }

    // The shared buffers: the last frame's draws must be done reading them.
    barrier(cmd, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
            VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0);
    // Changed slots: through this frame's staging buffer into the pool.
    const std::vector<uint32_t>& dirty = slots.dirty();
    if (!dirty.empty()) {
        const uint32_t n = static_cast<uint32_t>(dirty.size());
        if (!f.staging || f.stagingCapacity < n) {
            f.stagingCapacity = grow(n, f.stagingCapacity, 256);
            m_device.retire(std::move(f.staging));
            f.staging = std::make_unique<Buffer>(m_device, VkDeviceSize(f.stagingCapacity) * sizeof(GpuCullSlot), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                                 BufferMemory::Upload);
        }
        std::vector<GpuCullSlot> data(n);
        std::vector<VkBufferCopy> regions;
        regions.reserve(n);
        for (uint32_t i = 0; i < n; ++i) {
            data[i] = slots.at(dirty[i]);
            const VkDeviceSize to = VkDeviceSize(dirty[i]) * sizeof(GpuCullSlot);
            // Neighbouring slots go as one copy.
            if (!regions.empty() && regions.back().dstOffset + regions.back().size == to &&
                regions.back().srcOffset + regions.back().size == VkDeviceSize(i) * sizeof(GpuCullSlot))
                regions.back().size += sizeof(GpuCullSlot);
            else
                regions.push_back({ VkDeviceSize(i) * sizeof(GpuCullSlot), to, sizeof(GpuCullSlot) });
        }
        f.staging->upload(data.data(), data.size() * sizeof(GpuCullSlot));
        vkCmdCopyBuffer(cmd, f.staging->handle(), m_slotBuffer->handle(), static_cast<uint32_t>(regions.size()), regions.data());
        slots.clearDirty();
    }
    const uint32_t countBytes = static_cast<uint32_t>(m_layout.groups.size()) * m_layout.levels * passes * 4;
    vkCmdFillBuffer(cmd, m_counts->handle(), 0, countBytes, 0);
    vkCmdFillBuffer(cmd, m_cursors->handle(), 0, countBytes, 0);
    if (!m_lodsCleared) {
        vkCmdFillBuffer(cmd, m_lods->handle(), 0, VK_WHOLE_SIZE, 0);
        m_lodsCleared = true;
    }
    barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
            VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);

    m_hiz->prepare(cmd);
    if (m_pyramidVersion[fi] != m_hiz->version()) {
        // This frame slot's last use is done (as above): its pyramid descriptor can name the current one.
        const VkDescriptorImageInfo image{ m_hiz->sampler(), m_hiz->pyramidView(), VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = m_pyramidSets[fi];
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.pImageInfo = &image;
        vkUpdateDescriptorSets(m_device.device(), 1, &w, 0, nullptr);
        m_pyramidVersion[fi] = m_hiz->version();
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    const std::array<VkDescriptorSet, 2> sets{ m_sets[fi], m_pyramidSets[fi] };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelineLayout, 0, static_cast<uint32_t>(sets.size()), sets.data(), 0, nullptr);
    CullPush pc{};
    pc.slotCount = slots.size();
    pc.levels = m_layout.levels;
    pc.groupCount = static_cast<uint32_t>(m_layout.groups.size());
    pc.capacity = m_layout.capacity;
    pc.drawCount = static_cast<uint32_t>(m_layout.draws.size());
    std::memcpy(&pc.fadeStep, &lod.fadeStep, sizeof(float));
    static_assert(LodLimits::kMax == 8, "two vec4s of limits");
    const LodLimits& l = lod.limits;
    pc.switchCount = static_cast<uint32_t>(std::clamp(l.levels, 0, LodLimits::kMax));
    pc.eye = glm::vec4(lod.eye, l.bias);
    for (uint32_t i = 0; i < pc.switchCount; ++i) {
        pc.coarser[i / 4][static_cast<int>(i % 4)] = l.coarser[i];
        pc.finer[i / 4][static_cast<int>(i % 4)] = l.finer[i];
    }
    pc.fixed = glm::uvec4(l.insideCoarser, l.insideFiner, l.flat ? 1u : 0u, lod.fadePass);
    if (lod.on) pc.switchCount |= 0x80000000u;
    const uint32_t slotGroups = (slots.size() + 63) / 64;
    // With occlusion, pass 0 waits for recordLate(): the passes after it go now (from y = 1).
    const uint32_t firstPass = occlusion ? 1u : 0u;
    auto step = [&](uint32_t mode, uint32_t x, uint32_t y, uint32_t baseY) {
        pc.mode = mode;
        vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatchBase(cmd, 0, baseY, 0, x, y, 1);
        barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    };
    step(0, slotGroups, 1, 0);                              // levels of detail
    step(1, slotGroups, passes - firstPass, firstPass);     // count
    step(2, slotGroups, passes - firstPass, firstPass);     // instances
    pc.mode = 3;                                            // commands
    vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatchBase(cmd, 0, firstPass, 0, (pc.drawCount + 63) / 64, passes - firstPass, 1);
    m_late.pending = occlusion;
    if (occlusion) {
        m_late.frame = fi;
        m_late.slotGroups = slotGroups;
        m_late.drawCount = pc.drawCount;
        std::memcpy(m_late.push.data(), &pc, sizeof(pc));
    }
    // Read by this frame's indirect draws and their per-instance vertex input.
    barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
    if (m_lodDumpWanted) {
        // A copy of this frame's level state, read back once this frame slot comes round again.
        m_lodDumpWanted = false;
        const VkDeviceSize bytes = VkDeviceSize(slots.size()) * kLodStateBytes;
        m_lodDump = std::make_unique<Buffer>(m_device, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback);
        barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        const VkBufferCopy region{ 0, 0, bytes };
        vkCmdCopyBuffer(cmd, m_lods->handle(), m_lodDump->handle(), 1, &region);
        m_lodDumpSlots = slots.size();
        m_lodDumpFrame = fi;
        m_lodDumpAge = 0;
    } else if (m_lodDump) {
        ++m_lodDumpAge;
    }
}

void GpuCuller::recordLate(VkCommandBuffer cmd, uint32_t frame) {
    if (!m_late.pending) return;
    m_late.pending = false;
    const uint32_t fi = frame % Renderer::kMaxFramesInFlight;
    // The occluders' draws read the instances and commands of the passes above; the pyramid is built (its
    // own barrier). Pass 0's count, instances, then commands, as record() does for the others.
    barrier(cmd, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    const std::array<VkDescriptorSet, 2> sets{ m_sets[fi], m_pyramidSets[fi] };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelineLayout, 0, static_cast<uint32_t>(sets.size()), sets.data(), 0, nullptr);
    CullPush pc;
    std::memcpy(&pc, m_late.push.data(), sizeof(pc));
    for (uint32_t mode = 1; mode <= 2; ++mode) {
        pc.mode = mode;
        vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, m_late.slotGroups, 1, 1);
        barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    pc.mode = 3;
    vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (m_late.drawCount + 63) / 64, 1, 1);
    barrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
            VK_ACCESS_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT);
}

bool GpuCuller::takeLodDump(uint32_t frame, std::vector<uint32_t>& out) {
    // Called before record(): once the frame slot that recorded the copy comes round again, Renderer::beginFrame
    // has waited for its fence, so the copy is done.
    if (!m_lodDump || m_lodDumpAge < Renderer::kMaxFramesInFlight || frame % Renderer::kMaxFramesInFlight != m_lodDumpFrame) return false;
    out.resize(size_t(m_lodDumpSlots) * (kLodStateBytes / 4));
    m_lodDump->download(out.data(), out.size() * 4);
    m_lodDump.reset();
    return true;
}

} // namespace khy

namespace khy {
void GpuCuller::record(rhi::CommandList& list, uint32_t frame, GpuCullSlots& slots, const std::vector<std::array<glm::vec4, 6>>& planes, const Lod& lod) {
    record(rhi::VulkanCommandList::vk(list), frame, slots, planes, lod);
}
void GpuCuller::recordLate(rhi::CommandList& list, uint32_t frame) { recordLate(rhi::VulkanCommandList::vk(list), frame); }
rhi::BufferRef GpuCuller::instancesRef() const { return rhi::VulkanCommandList::buffer(instances()); }
rhi::BufferRef GpuCuller::commandsRef() const { return rhi::VulkanCommandList::buffer(commands()); }
} // namespace khy
