#include "kke/MpmWaterGpu.h"

#include "kke/Buffer.h"
#include "kke/Log.h"
#include "kke/MpmWater.h"
#include "kke/PipelineCache.h"
#include "kke/ShaderUtils.h"
#include "kke/TaskPool.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <optional>
#include <string>

namespace kke {

namespace {

// engine/shaders/mpm_common.glsl's push constants.
struct Push {
    glm::vec4 origin, wallLo, wallHi, gravity;
    glm::ivec4 dims;
    glm::vec4 misc, misc2;
    glm::ivec4 sort; // x = 1: walk the sorted order; yzw = blocks per axis
};
static_assert(sizeof(Push) == 128, "mpm_common.glsl reads eight vec4 (128 bytes: every Vulkan GPU takes that much)");

constexpr size_t kParticleWords = 20; // 5 vec4
constexpr size_t kThermalWords = 16;  // 4 vec4: T, melt, solid, -; F by columns
constexpr size_t kBodyWords = 32;     // 8 vec4
constexpr size_t kHeatWords = (3 + 2 * MpmWaterGpu::kMaxHeatZones + MpmWater::kMaxBodies) * 4;
constexpr uint32_t kBindings = 10;
constexpr uint32_t kMaxGroupsX = 65535;
// Sorting (setSorted): grid blocks of kBlock cells a side, and the
// particles one workgroup of mpm_p2g_tiled.comp takes (mpm_common.glsl and
// mpm_p2g_tiled.comp have the same).
constexpr int kBlock = 4;
constexpr size_t kChunk = 256;

enum Pass : uint8_t { kP2g, kGrid, kBodies, kG2p, kP2gTiled, kSortCount, kSortScan, kSortScatter, kPasses };
const char* const kShaders[kPasses] = { "shaders/mpm_p2g.comp.spv",       "shaders/mpm_grid.comp.spv",       "shaders/mpm_bodies.comp.spv",
                                        "shaders/mpm_g2p.comp.spv",       "shaders/mpm_p2g_tiled.comp.spv",  "shaders/mpm_sort_count.comp.spv",
                                        "shaders/mpm_sort_scan.comp.spv", "shaders/mpm_sort_scatter.comp.spv" };

} // namespace

struct MpmWaterGpu::Impl {
    VulkanDevice& device;
    VkDevice dev = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t family = 0;
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptors = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipelines[kPasses] = {};
    // On the GPU: particles, grid, bodies, impulses, out. Host side:
    // staging for uploads, readback for the results.
    std::unique_ptr<Buffer> particles, grid, bodies, impulses, out;
    std::unique_ptr<Buffer> staging, readback, bodyStaging, bodyReadback;
    // Params::thermal: per particle temperature and F, the grid's heat, the
    // step's heat settings (placeholders of a few bytes without it).
    std::unique_ptr<Buffer> thermal, gridHeat, heat, heatStaging, thermalStaging, thermalReadback;
    // setSorted: the particles in grid-block order, and per block its count
    // (then where its run starts).
    std::unique_ptr<Buffer> order, blockCount;
    size_t particleCap = 0, gridBytes = 0, stagingBytes = 0, readbackBytes = 0, blockCountBytes = 0;
    size_t thermalCap = 0, gridHeatBytes = 0, thermalStagingBytes = 0, thermalReadbackBytes = 0;
    std::mutex lock;
    bool late = false; // a step outlived its second: the GPU still owns the buffers
    bool sorted = true; // setSorted
    // setPipelined: a step submitted and not yet read back, and how to read it.
    bool pipelined = false;
    bool pending = false;
    size_t pendingCount = 0, pendingStride = 0, pendingBodies = 0;
    bool pendingThermal = false;
    std::vector<uint32_t> pendingIds; // the pending step's bodies (Body::user): the next step's list may differ
    std::vector<float> words;

    explicit Impl(VulkanDevice& d) : device(d), dev(d.device()) {}
    ~Impl() {
        if (dev == VK_NULL_HANDLE) return;
        if (fence) vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
        particles.reset();
        grid.reset();
        bodies.reset();
        impulses.reset();
        out.reset();
        staging.reset();
        readback.reset();
        bodyStaging.reset();
        bodyReadback.reset();
        order.reset();
        blockCount.reset();
        thermal.reset();
        gridHeat.reset();
        heat.reset();
        heatStaging.reset();
        thermalStaging.reset();
        thermalReadback.reset();
        for (VkPipeline p : pipelines)
            if (p) vkDestroyPipeline(dev, p, nullptr);
        if (layout) vkDestroyPipelineLayout(dev, layout, nullptr);
        if (descriptors) vkDestroyDescriptorPool(dev, descriptors, nullptr);
        if (setLayout) vkDestroyDescriptorSetLayout(dev, setLayout, nullptr);
        if (fence) vkDestroyFence(dev, fence, nullptr);
        if (pool) vkDestroyCommandPool(dev, pool, nullptr);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void init() {
        VkCommandPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pi.queueFamilyIndex = family;
        VK_CHECK(vkCreateCommandPool(dev, &pi, nullptr, &pool));
        VkCommandBufferAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ai.commandPool = pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        VK_CHECK(vkAllocateCommandBuffers(dev, &ai, &cmd));
        VkFenceCreateInfo fi{};
        fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT; // ~Impl waits on it before the first step
        VK_CHECK(vkCreateFence(dev, &fi, nullptr, &fence));

        VkDescriptorSetLayoutBinding b[kBindings]{};
        for (uint32_t i = 0; i < kBindings; ++i) {
            b[i].binding = i;
            b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            b[i].descriptorCount = 1;
            b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = kBindings;
        li.pBindings = b;
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &setLayout));
        VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kBindings };
        VkDescriptorPoolCreateInfo dp{};
        dp.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dp.maxSets = 1;
        dp.poolSizeCount = 1;
        dp.pPoolSizes = &size;
        VK_CHECK(vkCreateDescriptorPool(dev, &dp, nullptr, &descriptors));
        VkDescriptorSetAllocateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        si.descriptorPool = descriptors;
        si.descriptorSetCount = 1;
        si.pSetLayouts = &setLayout;
        VK_CHECK(vkAllocateDescriptorSets(dev, &si, &set));

        VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push) };
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &push;
        VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        for (int i = 0; i < kPasses; ++i) {
            VkShaderModule module = loadShaderModule(device, kShaders[i]);
            VkComputePipelineCreateInfo cp{};
            cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
            cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            cp.stage.module = module;
            cp.stage.pName = "main";
            cp.layout = layout;
            const VkResult r = pipelinecache::createCompute(dev, &cp, &pipelines[i]);
            vkDestroyShaderModule(dev, module, nullptr);
            VK_CHECK(r);
        }
        const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        const size_t bodyBytes = MpmWater::kMaxBodies * kBodyWords * 4;
        bodies = std::make_unique<Buffer>(device, bodyBytes, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        impulses = std::make_unique<Buffer>(device, MpmWater::kMaxBodies * 8 * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        bodyStaging = std::make_unique<Buffer>(device, bodyBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
        bodyReadback = std::make_unique<Buffer>(device, bodyBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU);
        heat = std::make_unique<Buffer>(device, kHeatWords * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        heatStaging = std::make_unique<Buffer>(device, kHeatWords * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
        thermal = std::make_unique<Buffer>(device, kThermalWords * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY); // grown when the water has temperature
        gridHeat = std::make_unique<Buffer>(device, 16, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        order = std::make_unique<Buffer>(device, 16, storage, VMA_MEMORY_USAGE_GPU_ONLY);      // grown with the particles
        blockCount = std::make_unique<Buffer>(device, 16, storage, VMA_MEMORY_USAGE_GPU_ONLY); // and with the grid
    }

    void bind() {
        VkDescriptorBufferInfo infos[kBindings] = { { particles->handle(), 0, VK_WHOLE_SIZE }, { grid->handle(), 0, VK_WHOLE_SIZE },
                                                    { bodies->handle(), 0, VK_WHOLE_SIZE },    { impulses->handle(), 0, VK_WHOLE_SIZE },
                                                    { out->handle(), 0, VK_WHOLE_SIZE },       { thermal->handle(), 0, VK_WHOLE_SIZE },
                                                    { gridHeat->handle(), 0, VK_WHOLE_SIZE },  { heat->handle(), 0, VK_WHOLE_SIZE },
                                                    { order->handle(), 0, VK_WHOLE_SIZE },     { blockCount->handle(), 0, VK_WHOLE_SIZE } };
        VkWriteDescriptorSet w[kBindings]{};
        for (uint32_t i = 0; i < kBindings; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = set;
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w[i].pBufferInfo = &infos[i];
        }
        vkUpdateDescriptorSets(dev, kBindings, w, 0, nullptr);
    }

    static void barrier(VkCommandBuffer c, VkPipelineStageFlags from, VkAccessFlags fromAccess, VkPipelineStageFlags to, VkAccessFlags toAccess) {
        VkMemoryBarrier m{};
        m.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        m.srcAccessMask = fromAccess;
        m.dstAccessMask = toAccess;
        vkCmdPipelineBarrier(c, from, to, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    static void computeBarrier(VkCommandBuffer c) {
        barrier(c, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    void dispatch(VkCommandBuffer c, Pass pass, size_t threads) { dispatchGroups(c, pass, (threads + 63) / 64); }
    void dispatchGroups(VkCommandBuffer c, Pass pass, size_t groups) {
        if (groups == 0) return;
        const uint32_t x = static_cast<uint32_t>(std::min<size_t>(groups, kMaxGroupsX));
        const uint32_t y = static_cast<uint32_t>((groups + x - 1) / x);
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, pipelines[pass]);
        vkCmdDispatch(c, x, y, 1);
    }

    void begin() {
        VK_CHECK(vkResetCommandBuffer(cmd, 0));
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
    }
    // Submits and waits at most `timeoutNs`; false = still running.
    bool submit(uint64_t timeoutNs) {
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VK_CHECK(vkResetFences(dev, 1, &fence));
        VK_CHECK(vkQueueSubmit(queue, 1, &si, fence));
        return vkWaitForFences(dev, 1, &fence, VK_TRUE, timeoutNs) == VK_SUCCESS;
    }
    void finishLate() {
        if (!late && !pending) return;
        vkWaitForFences(dev, 1, &fence, VK_TRUE, UINT64_MAX);
        late = false;
        pending = false; // a download reads the particles' whole state: newer than the step's readback
    }

    // A finished step's readback into the water: positions, velocities
    // (temperatures), the fastest particle and what it did to the bodies.
    void readResults(MpmWater& w, size_t n, size_t outStride, size_t bodyCount, bool thermalOn, const std::vector<uint32_t>* ids = nullptr) {
        const size_t outBytes = 16 + n * outStride * 4;
        // Read in place (no copy of the whole readback first), split over
        // the water's threads: at 150k particles that is 4.8 MB a step.
        const float* words0 = static_cast<const float*>(readback->mapRead(outBytes));
        float fastest;
        std::memcpy(&fastest, words0, 4);
        w.m_lastMaxSpeed = fastest;
        n = std::min(n, w.m_x.size());
        TaskPool::forRanges(w.m_pool, n, 4096, [&](size_t begin, size_t end) {
            for (size_t p = begin; p < end; ++p) {
                const float* f = words0 + 4 + p * outStride;
                w.m_x[p] = glm::vec3(f[0], f[1], f[2]);
                w.m_v[p] = glm::vec3(f[4], f[5], f[6]);
                if (thermalOn) {
                    w.m_T[p] = f[8];
                    w.m_melt[p] = f[9];
                    w.m_solid[p] = f[10] > 0.5f ? 1 : 0;
                }
            }
        });
        readback->unmapRead();
        if (bodyCount > 0) {
            std::vector<float> b(bodyCount * kBodyWords);
            bodyReadback->download(b.data(), b.size() * 4);
            for (size_t i = 0; i < bodyCount; ++i) {
                // The same step: by index. A pipelined step read back one
                // step later: by id, into this step's list.
                size_t to = i;
                if (ids) {
                    to = SIZE_MAX;
                    for (size_t j = 0; j < w.m_bodies.size() && j < w.m_proxies.size(); ++j)
                        if (w.m_bodies[j].user == (*ids)[i]) to = j;
                } else if (i >= w.m_proxies.size()) {
                    to = SIZE_MAX;
                }
                if (to == SIZE_MAX) continue; // the body has left the water
                const float* f = &b[i * kBodyWords];
                MpmWater::Proxy& p = w.m_proxies[to];
                p.dv = glm::vec3(f[24], f[25], f[26]);
                p.dw = glm::vec3(f[28], f[29], f[30]);
            }
        }
    }
    // Submits without waiting (setPipelined).
    void submitNoWait() {
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VK_CHECK(vkResetFences(dev, 1, &fence));
        VK_CHECK(vkQueueSubmit(queue, 1, &si, fence));
    }

    // The particles on the GPU into the water's arrays, [0, count).
    void download(MpmWater& w, size_t count) {
        if (count == 0 || !particles) return;
        finishLate();
        const size_t bytes = count * kParticleWords * 4;
        if (readbackBytes < bytes) {
            readbackBytes = bytes + bytes / 2;
            readback = std::make_unique<Buffer>(device, readbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU);
        }
        begin();
        const VkBufferCopy copy{ 0, 0, bytes };
        vkCmdCopyBuffer(cmd, particles->handle(), readback->handle(), 1, &copy);
        barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
        submit(UINT64_MAX);
        words.resize(count * kParticleWords);
        readback->download(words.data(), bytes);
        for (size_t p = 0; p < count; ++p) {
            const float* f = &words[p * kParticleWords];
            w.m_x[p] = glm::vec3(f[0], f[1], f[2]);
            w.m_J[p] = f[3];
            w.m_v[p] = glm::vec3(f[4], f[5], f[6]);
            w.m_C[p] = glm::mat3(glm::vec3(f[8], f[9], f[10]), glm::vec3(f[12], f[13], f[14]), glm::vec3(f[16], f[17], f[18]));
        }
        if (!w.m_params.thermal || thermalCap < count) return;
        // Temperatures and the solids' F as well.
        const size_t tbytes = count * kThermalWords * 4;
        if (thermalReadbackBytes < tbytes) {
            thermalReadbackBytes = tbytes + tbytes / 2;
            thermalReadback = std::make_unique<Buffer>(device, thermalReadbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU);
        }
        begin();
        const VkBufferCopy tcopy{ 0, 0, tbytes };
        vkCmdCopyBuffer(cmd, thermal->handle(), thermalReadback->handle(), 1, &tcopy);
        barrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
        submit(UINT64_MAX);
        words.resize(count * kThermalWords);
        thermalReadback->download(words.data(), tbytes);
        for (size_t p = 0; p < count; ++p) {
            const float* f = &words[p * kThermalWords];
            w.m_T[p] = f[0];
            w.m_melt[p] = f[1];
            w.m_solid[p] = f[2] > 0.5f ? 1 : 0;
            w.m_F[p] = glm::mat3(glm::vec3(f[4], f[5], f[6]), glm::vec3(f[8], f[9], f[10]), glm::vec3(f[12], f[13], f[14]));
        }
    }
};

std::shared_ptr<MpmWaterGpu> MpmWaterGpu::create(VulkanDevice& device) {
    const char* e = std::getenv("KKE_MPM_GPU");
    const std::string mode = e ? e : "";
    if (mode == "0" || mode == "off") return nullptr;
    if (device.isSoftwareRasterizer() && mode != "1") {
        log::get("MpmWater")->info("a software GPU: the water steps on the CPU (KKE_MPM_GPU=1 to try the GPU anyway)");
        return nullptr;
    }
    auto impl = std::make_unique<Impl>(device);
    const std::optional<uint32_t> compute = device.queueFamilies().compute;
    const bool own = compute && device.computeQueue() != VK_NULL_HANDLE;
    impl->queue = own ? device.computeQueue() : device.graphicsQueue();
    impl->family = own ? *compute : device.queueFamilies().graphicsFamily();
    impl->init();
    if (const char* s = std::getenv("KKE_MPM_GPU_SORT")) impl->sorted = std::string(s) != "0";
    log::get("MpmWater")->info("water on the GPU ({} queue{})", own ? "its own" : "the graphics",
                               impl->sorted ? "" : ", unsorted: KKE_MPM_GPU_SORT=0");
    return std::shared_ptr<MpmWaterGpu>(new MpmWaterGpu(std::move(impl)));
}

MpmWaterGpu::MpmWaterGpu(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
MpmWaterGpu::~MpmWaterGpu() = default;

void MpmWaterGpu::download(MpmWater& water) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    g.download(water, std::min(water.m_gpuValid, water.m_x.size()));
}

bool MpmWaterGpu::step(MpmWater& w, float dt, int substeps) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    // A late step still running: the water waits (never blocking here, so
    // a hung GPU can't stall the frame).
    if (g.late) {
        if (vkGetFenceStatus(g.dev, g.fence) != VK_SUCCESS) return false;
        g.late = false;
    }
    // Pipelined: the last step's results first. Usually done by now (a
    // frame has passed); if not, wait for it like an unpipelined step
    // would (skipping instead ran a slow GPU's water at half speed). A
    // second: something is wrong, the water waits a step.
    if (g.pending) {
        if (vkWaitForFences(g.dev, 1, &g.fence, VK_TRUE, 1000000000ull) != VK_SUCCESS) return false;
        g.pending = false;
        g.readResults(w, g.pendingCount, g.pendingStride, g.pendingBodies, g.pendingThermal, &g.pendingIds);
    }
    const size_t n = w.m_x.size();
    if (n == 0 || substeps <= 0) return false;
    const bool thermalOn = w.m_params.thermal;
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;

    // Room for every particle (grown by half again, so it settles). A new
    // buffer starts empty: the particles there come back first.
    bool rebind = false;
    if (g.particleCap < n) {
        if (w.m_gpuOwns) g.download(w, std::min(w.m_gpuValid, n));
        w.m_gpuValid = 0;
        g.particleCap = std::max<size_t>(n + n / 2, 4096);
        g.particles = std::make_unique<Buffer>(g.device, g.particleCap * kParticleWords * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        g.out = std::make_unique<Buffer>(g.device, 16 + g.particleCap * 48, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        g.order = std::make_unique<Buffer>(g.device, g.particleCap * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        if (thermalOn) {
            g.thermalCap = g.particleCap;
            g.thermal = std::make_unique<Buffer>(g.device, g.thermalCap * kThermalWords * 4, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        }
        rebind = true;
    }
    const glm::ivec3 blocks = (w.m_dims + glm::ivec3(kBlock - 1)) / kBlock;
    const size_t blockCountBytes = size_t(blocks.x) * size_t(blocks.y) * size_t(blocks.z) * 4;
    if (g.blockCountBytes != blockCountBytes) {
        g.blockCountBytes = blockCountBytes;
        g.blockCount = std::make_unique<Buffer>(g.device, blockCountBytes, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        rebind = true;
    }
    const size_t gridBytes = w.m_nodes * 16;
    if (g.gridBytes != gridBytes) {
        g.gridBytes = gridBytes;
        g.grid = std::make_unique<Buffer>(g.device, gridBytes, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        rebind = true;
    }
    if (thermalOn && g.gridHeatBytes != w.m_nodes * 4) {
        g.gridHeatBytes = w.m_nodes * 4;
        g.gridHeat = std::make_unique<Buffer>(g.device, g.gridHeatBytes, storage, VMA_MEMORY_USAGE_GPU_ONLY);
        rebind = true;
    }
    if (rebind) g.bind();
    const size_t outStride = thermalOn ? 12 : 8; // floats a particle in Out
    const size_t outBytes = 16 + n * outStride * 4;
    if (g.readbackBytes < outBytes) {
        g.readbackBytes = outBytes + outBytes / 2;
        g.readback = std::make_unique<Buffer>(g.device, g.readbackBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VMA_MEMORY_USAGE_GPU_TO_CPU);
    }

    // New particles (or all of them, after the CPU had them) go up.
    const size_t from = std::min(w.m_gpuValid, n);
    const size_t upload = n - from;
    if (upload > 0) {
        const size_t bytes = upload * kParticleWords * 4;
        if (g.stagingBytes < bytes) {
            g.stagingBytes = bytes + bytes / 2;
            g.staging = std::make_unique<Buffer>(g.device, g.stagingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
        }
        g.words.assign(upload * kParticleWords, 0.0f);
        for (size_t i = 0; i < upload; ++i) {
            const size_t p = from + i;
            float* f = &g.words[i * kParticleWords];
            f[0] = w.m_x[p].x; f[1] = w.m_x[p].y; f[2] = w.m_x[p].z; f[3] = w.m_J[p];
            f[4] = w.m_v[p].x; f[5] = w.m_v[p].y; f[6] = w.m_v[p].z;
            for (int c = 0; c < 3; ++c)
                for (int r = 0; r < 3; ++r) f[8 + c * 4 + r] = w.m_C[p][c][r];
        }
        g.staging->upload(g.words.data(), bytes);
        if (thermalOn) {
            const size_t tbytes = upload * kThermalWords * 4;
            if (g.thermalStagingBytes < tbytes) {
                g.thermalStagingBytes = tbytes + tbytes / 2;
                g.thermalStaging = std::make_unique<Buffer>(g.device, g.thermalStagingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
            }
            g.words.assign(upload * kThermalWords, 0.0f);
            for (size_t i = 0; i < upload; ++i) {
                const size_t p = from + i;
                float* f = &g.words[i * kThermalWords];
                f[0] = w.m_T[p]; f[1] = w.m_melt[p]; f[2] = w.m_solid[p] ? 1.0f : 0.0f;
                for (int c = 0; c < 3; ++c)
                    for (int r = 0; r < 3; ++r) f[4 + c * 4 + r] = w.m_F[p][c][r];
            }
            g.thermalStaging->upload(g.words.data(), tbytes);
        }
    }
    if (thermalOn) {
        // The heat settings for this step's substeps (mpm_common.glsl's Heat), as MpmWater::substep works them out.
        const MpmWaterParams& prm = w.m_params;
        const float dx = w.m_dx;
        std::vector<float> h(kHeatWords, 0.0f);
        const float cs2 = prm.solidSoundSpeed * prm.solidSoundSpeed, nuP = std::clamp(prm.solidPoisson, 0.0f, 0.45f);
        const float mu = cs2 / (2.0f * (1.0f + nuP)), lambda = cs2 * nuP / ((1.0f + nuP) * (1.0f - 2.0f * nuP));
        const float rows[8] = { prm.meltPoint,
                                std::max(1e-3f, prm.latentHeat),
                                std::min(1.0f, 4.0f * std::max(0.0f, prm.thermalDiffusivity) * w.m_invDx * w.m_invDx * dt),
                                prm.ambientTemperature,
                                std::min(1.0f, std::max(0.0f, prm.ambientRate) * dt),
                                mu,
                                lambda,
                                std::min(std::max(0.0f, prm.solidDamping), 0.1f * dx * dx / dt) };
        std::memcpy(h.data(), rows, sizeof(rows));
        const size_t zones = std::min(w.m_heatZones.size(), kMaxHeatZones);
        h[8] = float(zones);
        for (size_t z = 0; z < zones; ++z) {
            const MpmHeatZone& zone = w.m_heatZones[z];
            float* f = &h[(3 + 2 * z) * 4];
            f[0] = zone.min.x; f[1] = zone.min.y; f[2] = zone.min.z; f[3] = zone.temperature;
            f[4] = zone.max.x; f[5] = zone.max.y; f[6] = zone.max.z; f[7] = zone.rate;
        }
        for (size_t b = 0; b < std::min(w.m_proxies.size(), w.m_bodies.size()); ++b) {
            float* f = &h[(3 + 2 * kMaxHeatZones + b) * 4];
            f[0] = w.m_bodies[b].temperature; f[1] = w.m_bodies[b].heatRate;
        }
        g.heatStaging->upload(h.data(), h.size() * 4);
    }
    // The bodies, as mpm_common.glsl reads them.
    const size_t bodies = w.m_proxies.size();
    if (bodies > 0) {
        std::vector<float> b(bodies * kBodyWords, 0.0f);
        for (size_t i = 0; i < bodies; ++i) {
            const MpmWater::Proxy& p = w.m_proxies[i];
            float* f = &b[i * kBodyWords];
            const glm::vec4 rows[6] = { glm::vec4(p.position, p.sphere ? 1.0f : 0.0f), glm::vec4(p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w),
                                        glm::vec4(p.halfExtents, p.invMass), glm::vec4(p.velocity, p.friction),
                                        glm::vec4(p.angularVelocity, 0.0f), glm::vec4(p.invInertia, 0.0f) };
            std::memcpy(f, rows, sizeof(rows)); // rows 6 and 7 (the step's velocity changes) start at 0
        }
        g.bodyStaging->upload(b.data(), b.size() * 4);
    }

    const float dx = w.m_dx;
    Push push{};
    push.origin = glm::vec4(w.m_origin, dx);
    push.wallLo = glm::vec4(w.m_params.boundsMin, w.m_invDx);
    push.wallHi = glm::vec4(w.m_params.boundsMax, dt);
    push.gravity = glm::vec4(w.m_params.gravity, w.m_params.soundSpeed * w.m_params.soundSpeed);
    push.dims = glm::ivec4(w.m_dims, static_cast<int>(n));
    push.misc = glm::vec4(std::min(w.m_params.viscosity, 0.1f * dx * dx / dt), std::max(0.0f, w.m_params.tension),
                          1.0f - std::clamp(w.m_params.wallFriction, 0.0f, 1.0f), w.m_params.maxSpeed);
    push.misc2 = glm::vec4(w.m_particleMass, float(bodies), 0.0f, thermalOn ? 1.0f : 0.0f);
    push.sort = glm::ivec4(g.sorted ? 1 : 0, blocks);

    g.begin();
    VkCommandBuffer c = g.cmd;
    if (upload > 0) {
        const VkBufferCopy copy{ 0, from * kParticleWords * 4, upload * kParticleWords * 4 };
        vkCmdCopyBuffer(c, g.staging->handle(), g.particles->handle(), 1, &copy);
    }
    if (bodies > 0) {
        const VkBufferCopy copy{ 0, 0, bodies * kBodyWords * 4 };
        vkCmdCopyBuffer(c, g.bodyStaging->handle(), g.bodies->handle(), 1, &copy);
    }
    if (thermalOn) {
        if (upload > 0) {
            const VkBufferCopy copy{ 0, from * kThermalWords * 4, upload * kThermalWords * 4 };
            vkCmdCopyBuffer(c, g.thermalStaging->handle(), g.thermal->handle(), 1, &copy);
        }
        const VkBufferCopy copy{ 0, 0, kHeatWords * 4 };
        vkCmdCopyBuffer(c, g.heatStaging->handle(), g.heat->handle(), 1, &copy);
    }
    vkCmdFillBuffer(c, g.impulses->handle(), 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(c, g.out->handle(), 0, 16, 0);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, g.layout, 0, 1, &g.set, 0, nullptr);
    if (g.sorted) {
        // The particles by grid block, once a step: they move at most a
        // cell or two in a step, which the tiles' margin and their
        // fallback take (count, scan, scatter: mpm_sort_*.comp).
        vkCmdFillBuffer(c, g.blockCount->handle(), 0, VK_WHOLE_SIZE, 0);
        Impl::barrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdPushConstants(c, g.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
        g.dispatch(c, kSortCount, n);
        Impl::computeBarrier(c);
        g.dispatchGroups(c, kSortScan, 1);
        Impl::computeBarrier(c);
        g.dispatch(c, kSortScatter, n);
        Impl::computeBarrier(c);
    }
    for (int s = 0; s < substeps; ++s) {
        push.misc2.z = s == substeps - 1 ? 1.0f : 0.0f;
        vkCmdFillBuffer(c, g.grid->handle(), 0, VK_WHOLE_SIZE, 0);
        if (thermalOn) vkCmdFillBuffer(c, g.gridHeat->handle(), 0, VK_WHOLE_SIZE, 0);
        Impl::barrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                      VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdPushConstants(c, g.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
        if (g.sorted) g.dispatchGroups(c, kP2gTiled, (n + kChunk - 1) / kChunk);
        else g.dispatch(c, kP2g, n);
        Impl::computeBarrier(c);
        g.dispatch(c, kGrid, w.m_nodes);
        Impl::computeBarrier(c);
        if (bodies > 0) {
            g.dispatch(c, kBodies, bodies);
            Impl::computeBarrier(c);
        }
        g.dispatch(c, kG2p, n);
        // The next substep clears the grid (transfer) and reads the particles (compute).
        Impl::barrier(c, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                      VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    }
    if (bodies > 0) {
        // The bodies take what the last substep's particles stopped, without moving.
        push.wallHi.w = 0.0f;
        vkCmdPushConstants(c, g.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push), &push);
        g.dispatch(c, kBodies, bodies);
        Impl::barrier(c, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
    }
    const VkBufferCopy outCopy{ 0, 0, outBytes };
    vkCmdCopyBuffer(c, g.out->handle(), g.readback->handle(), 1, &outCopy);
    if (bodies > 0) {
        const VkBufferCopy copy{ 0, 0, bodies * kBodyWords * 4 };
        vkCmdCopyBuffer(c, g.bodies->handle(), g.bodyReadback->handle(), 1, &copy);
    }
    Impl::barrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT);
    w.m_gpuValid = n;
    if (g.pipelined) {
        g.submitNoWait();
        g.pending = true;
        g.pendingCount = n;
        g.pendingStride = outStride;
        g.pendingBodies = bodies;
        g.pendingThermal = thermalOn;
        g.pendingIds.resize(bodies);
        for (size_t i = 0; i < bodies; ++i) g.pendingIds[i] = i < w.m_bodies.size() ? w.m_bodies[i].user : UINT32_MAX;
        return true;
    }
    // A second is far longer than any step: something is wrong, so the
    // water waits, and goes on once the GPU has finished.
    if (!g.submit(1000000000ull)) {
        g.late = true;
        return false;
    }
    g.readResults(w, n, outStride, bodies, thermalOn);
    return true;
}

void MpmWaterGpu::setPipelined(bool pipelined) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    g.pipelined = pipelined;
}

bool MpmWaterGpu::pipelined() const { return m_impl->pipelined; }

void MpmWaterGpu::setSorted(bool sorted) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    g.sorted = sorted;
}

bool MpmWaterGpu::sorted() const { return m_impl->sorted; }

} // namespace kke
