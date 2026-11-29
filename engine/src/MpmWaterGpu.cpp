#include "khy/MpmWaterGpu.h"

#include "khy/Log.h"
#include "khy/MpmWater.h"
#include "khy/TaskPool.h"
#include "khy/rhi/Device.h"
#include "ShaderFile.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace khy {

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
    rhi::Device& device;
    std::unique_ptr<rhi::GpuJob> job;
    rhi::CommandList* cmd = nullptr; // the job's list while recording
    std::unique_ptr<rhi::BindGroupLayout> setLayout;
    rhi::BindGroup set{};
    std::unique_ptr<rhi::ComputePipeline> pipelines[kPasses];
    // On the GPU: particles, grid, bodies, impulses, out. Host side:
    // staging for uploads, readback for the results.
    std::unique_ptr<rhi::Buffer> particles, grid, bodies, impulses, out;
    std::unique_ptr<rhi::Buffer> staging, readback, bodyStaging, bodyReadback;
    // Params::thermal: per particle temperature and F, the grid's heat, the
    // step's heat settings (placeholders of a few bytes without it).
    std::unique_ptr<rhi::Buffer> thermal, gridHeat, heat, heatStaging, thermalStaging, thermalReadback;
    // setSorted: the particles in grid-block order, and per block its count
    // (then where its run starts).
    std::unique_ptr<rhi::Buffer> order, blockCount;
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

    explicit Impl(rhi::Device& d) : device(d) {}
    ~Impl() {
        job.reset(); // waits for a step still running
        if (set) device.releaseBindGroup(set);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    // A GPU-only storage buffer the passes read, write, fill and copy.
    std::unique_ptr<rhi::Buffer> storage(size_t bytes) {
        return device.createBuffer({ bytes, rhi::kStorageBuffer | rhi::kCopySource | rhi::kCopyTarget, rhi::Memory::Device });
    }
    std::unique_ptr<rhi::Buffer> upload(size_t bytes) { return device.createBuffer({ bytes, rhi::kCopySource, rhi::Memory::Upload }); }
    std::unique_ptr<rhi::Buffer> readBack(size_t bytes) { return device.createBuffer({ bytes, rhi::kCopyTarget, rhi::Memory::Readback }); }

    bool init() {
        rhi::BindingLayout b[kBindings]{};
        for (uint32_t i = 0; i < kBindings; ++i) b[i] = { i, rhi::BindingType::StorageBuffer, rhi::kCompute };
        setLayout = device.createBindGroupLayout(b);
        set = device.createBindGroup(*setLayout);
        const rhi::BindGroupLayout* layouts[] = { setLayout.get() };
        for (int i = 0; i < kPasses; ++i) {
            const auto shader = device.createShaderModule(loadSpirv(kShaders[i]));
            pipelines[i] = device.createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(Push), .constants = {} });
            if (!pipelines[i]) return false;
        }
        const size_t bodyBytes = MpmWater::kMaxBodies * kBodyWords * 4;
        bodies = storage(bodyBytes);
        impulses = storage(MpmWater::kMaxBodies * 8 * 4);
        bodyStaging = upload(bodyBytes);
        bodyReadback = readBack(bodyBytes);
        heat = storage(kHeatWords * 4);
        heatStaging = upload(kHeatWords * 4);
        thermal = storage(kThermalWords * 4); // grown when the water has temperature
        gridHeat = storage(16);
        order = storage(16);      // grown with the particles
        blockCount = storage(16); // and with the grid
        return bool(set);
    }

    void bind() {
        const rhi::Buffer* buffers[kBindings] = { particles.get(), grid.get(), bodies.get(), impulses.get(), out.get(),
                                                  thermal.get(),   gridHeat.get(), heat.get(), order.get(), blockCount.get() };
        rhi::BindingWrite w[kBindings]{};
        for (uint32_t i = 0; i < kBindings; ++i) w[i] = { .binding = i, .buffer = buffers[i]->ref() };
        device.writeBindGroup(set, *setLayout, w);
    }

    void computeBarrier() const { cmd->barrier(rhi::kComputeWrite, rhi::kComputeRead); }
    void dispatch(Pass pass, size_t threads) const { dispatchGroups(pass, (threads + 63) / 64); }
    void dispatchGroups(Pass pass, size_t groups) const {
        if (groups == 0) return;
        const uint32_t x = static_cast<uint32_t>(std::min<size_t>(groups, kMaxGroupsX));
        const uint32_t y = static_cast<uint32_t>((groups + x - 1) / x);
        cmd->bindComputePipeline(*pipelines[pass]);
        cmd->dispatch(x, y, 1);
    }
    void push(const Push& p) const { cmd->pushComputeConstants(*pipelines[0], 0, sizeof(Push), &p); }
    // Copies a whole range, or fills a whole buffer with zeros.
    void copy(const rhi::Buffer& from, uint64_t fromOffset, const rhi::Buffer& to, uint64_t toOffset, uint64_t bytes) const {
        cmd->copyBuffer(from.ref(), fromOffset, to.ref(), toOffset, bytes);
    }
    void clear(const rhi::Buffer& b) const { cmd->fillBuffer(b.ref(), 0, b.size() & ~uint64_t{ 3 }, 0); }

    void begin() { cmd = &job->begin(); }
    // Submits and waits at most `timeoutNs`; false = still running.
    bool submit(uint64_t timeoutNs) {
        job->submit();
        cmd = nullptr;
        return job->wait(timeoutNs);
    }
    void finishLate() {
        if (!late && !pending) return;
        job->wait();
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
        job->submit();
        cmd = nullptr;
    }

    // The particles on the GPU into the water's arrays, [0, count).
    void download(MpmWater& w, size_t count) {
        if (count == 0 || !particles) return;
        finishLate();
        const size_t bytes = count * kParticleWords * 4;
        if (readbackBytes < bytes) {
            readbackBytes = bytes + bytes / 2;
            readback = readBack(readbackBytes);
        }
        begin();
        copy(*particles, 0, *readback, 0, bytes);
        cmd->barrier(rhi::kTransferWrite, rhi::kHostRead);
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
            thermalReadback = readBack(thermalReadbackBytes);
        }
        begin();
        copy(*thermal, 0, *thermalReadback, 0, tbytes);
        cmd->barrier(rhi::kTransferWrite, rhi::kHostRead);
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

std::shared_ptr<MpmWaterGpu> MpmWaterGpu::create(rhi::Device& device) {
    const char* e = std::getenv("KHY_MPM_GPU");
    const std::string mode = e ? e : "";
    if (mode == "0" || mode == "off") return nullptr;
    if (device.softwareGpu() && mode != "1") {
        log::get("MpmWater")->info("a software GPU: the water steps on the CPU (KHY_MPM_GPU=1 to try the GPU anyway)");
        return nullptr;
    }
    auto impl = std::make_unique<Impl>(device);
    impl->job = device.createJob(rhi::Queue::Compute);
    const bool own = impl->job != nullptr;
    if (!own) impl->job = device.createJob(rhi::Queue::Graphics);
    if (!impl->job || !impl->init()) return nullptr;
    if (const char* s = std::getenv("KHY_MPM_GPU_SORT")) impl->sorted = std::string(s) != "0";
    log::get("MpmWater")->info("water on the GPU ({} queue{})", own ? "its own" : "the graphics",
                               impl->sorted ? "" : ", unsorted: KHY_MPM_GPU_SORT=0");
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
        if (!g.job->wait(0)) return false;
        g.late = false;
    }
    // Pipelined: the last step's results first. Usually done by now (a
    // frame has passed); if not, wait for it like an unpipelined step
    // would (skipping instead ran a slow GPU's water at half speed). A
    // second: something is wrong, the water waits a step.
    if (g.pending) {
        if (!g.job->wait(1000000000ull)) return false;
        g.pending = false;
        g.readResults(w, g.pendingCount, g.pendingStride, g.pendingBodies, g.pendingThermal, &g.pendingIds);
    }
    const size_t n = w.m_x.size();
    if (n == 0 || substeps <= 0) return false;
    const bool thermalOn = w.m_params.thermal;

    // Room for every particle (grown by half again, so it settles). A new
    // buffer starts empty: the particles there come back first.
    bool rebind = false;
    if (g.particleCap < n) {
        if (w.m_gpuOwns) g.download(w, std::min(w.m_gpuValid, n));
        w.m_gpuValid = 0;
        g.particleCap = std::max<size_t>(n + n / 2, 4096);
        g.particles = g.storage(g.particleCap * kParticleWords * 4);
        g.out = g.storage(16 + g.particleCap * 48);
        g.order = g.storage(g.particleCap * 4);
        if (thermalOn) {
            g.thermalCap = g.particleCap;
            g.thermal = g.storage(g.thermalCap * kThermalWords * 4);
        }
        rebind = true;
    }
    const glm::ivec3 blocks = (w.m_dims + glm::ivec3(kBlock - 1)) / kBlock;
    const size_t blockCountBytes = size_t(blocks.x) * size_t(blocks.y) * size_t(blocks.z) * 4;
    if (g.blockCountBytes != blockCountBytes) {
        g.blockCountBytes = blockCountBytes;
        g.blockCount = g.storage(blockCountBytes);
        rebind = true;
    }
    const size_t gridBytes = w.m_nodes * 16;
    if (g.gridBytes != gridBytes) {
        g.gridBytes = gridBytes;
        g.grid = g.storage(gridBytes);
        rebind = true;
    }
    if (thermalOn && g.gridHeatBytes != w.m_nodes * 4) {
        g.gridHeatBytes = w.m_nodes * 4;
        g.gridHeat = g.storage(g.gridHeatBytes);
        rebind = true;
    }
    if (rebind) g.bind();
    const size_t outStride = thermalOn ? 12 : 8; // floats a particle in Out
    const size_t outBytes = 16 + n * outStride * 4;
    if (g.readbackBytes < outBytes) {
        g.readbackBytes = outBytes + outBytes / 2;
        g.readback = g.readBack(g.readbackBytes);
    }

    // New particles (or all of them, after the CPU had them) go up.
    const size_t from = std::min(w.m_gpuValid, n);
    const size_t upload = n - from;
    if (upload > 0) {
        const size_t bytes = upload * kParticleWords * 4;
        if (g.stagingBytes < bytes) {
            g.stagingBytes = bytes + bytes / 2;
            g.staging = g.upload(g.stagingBytes);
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
                g.thermalStaging = g.upload(g.thermalStagingBytes);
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
    rhi::CommandList& c = *g.cmd;
    if (upload > 0) g.copy(*g.staging, 0, *g.particles, from * kParticleWords * 4, upload * kParticleWords * 4);
    if (bodies > 0) g.copy(*g.bodyStaging, 0, *g.bodies, 0, bodies * kBodyWords * 4);
    if (thermalOn) {
        if (upload > 0) g.copy(*g.thermalStaging, 0, *g.thermal, from * kThermalWords * 4, upload * kThermalWords * 4);
        g.copy(*g.heatStaging, 0, *g.heat, 0, kHeatWords * 4);
    }
    g.clear(*g.impulses);
    c.fillBuffer(g.out->ref(), 0, 16, 0);
    c.bindComputeGroups(*g.pipelines[0], 0, { &g.set, 1 });
    if (g.sorted) {
        // The particles by grid block, once a step: they move at most a
        // cell or two in a step, which the tiles' margin and their
        // fallback take (count, scan, scatter: mpm_sort_*.comp).
        g.clear(*g.blockCount);
        c.barrier(rhi::kTransferWrite, rhi::kComputeRead);
        g.push(push);
        g.dispatch(kSortCount, n);
        g.computeBarrier();
        g.dispatchGroups(kSortScan, 1);
        g.computeBarrier();
        g.dispatch(kSortScatter, n);
        g.computeBarrier();
    }
    for (int s = 0; s < substeps; ++s) {
        push.misc2.z = s == substeps - 1 ? 1.0f : 0.0f;
        g.clear(*g.grid);
        if (thermalOn) g.clear(*g.gridHeat);
        c.barrier(rhi::kTransferWrite | rhi::kComputeWrite, rhi::kComputeRead);
        g.push(push);
        if (g.sorted) g.dispatchGroups(kP2gTiled, (n + kChunk - 1) / kChunk);
        else g.dispatch(kP2g, n);
        g.computeBarrier();
        g.dispatch(kGrid, w.m_nodes);
        g.computeBarrier();
        if (bodies > 0) {
            g.dispatch(kBodies, bodies);
            g.computeBarrier();
        }
        g.dispatch(kG2p, n);
        // The next substep clears the grid (transfer) and reads the particles (compute).
        c.barrier(rhi::kComputeWrite | rhi::kComputeRead, rhi::kTransferWriteNext | rhi::kTransferRead | rhi::kComputeRead);
    }
    if (bodies > 0) {
        // The bodies take what the last substep's particles stopped, without moving.
        push.wallHi.w = 0.0f;
        g.push(push);
        g.dispatch(kBodies, bodies);
        c.barrier(rhi::kComputeWrite, rhi::kTransferRead);
    }
    g.copy(*g.out, 0, *g.readback, 0, outBytes);
    if (bodies > 0) g.copy(*g.bodies, 0, *g.bodyReadback, 0, bodies * kBodyWords * 4);
    c.barrier(rhi::kTransferWrite, rhi::kHostRead);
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

} // namespace khy
