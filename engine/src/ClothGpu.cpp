// Credit: original set-up (task 60: no source found in the code, docs or notes, so written here); the cloth solver itself is Jolt Physics's (MIT, docs/DEPENDENCIES.md).

#include "khy/ClothGpu.h"

#include "khy/Log.h"
#include "khy/rhi/Device.h"
#include "ShaderFile.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace khy {

namespace {

// engine/shaders/cloth_pairs.comp's header: where the answers may go.
constexpr uint32_t kVtCapWord = 7, kEeCapWord = 8;

} // namespace

struct ClothGpu::Impl {
    rhi::Device& device;
    std::unique_ptr<rhi::GpuJob> job;
    std::unique_ptr<rhi::BindGroupLayout> setLayout;
    rhi::BindGroup set{};
    std::unique_ptr<rhi::ComputePipeline> pipeline;
    // In: staged on the CPU, copied to the GPU. Out: the counters and a
    // flag per vertex (read back by a copy), and the pairs (written where
    // the CPU reads them).
    std::unique_ptr<rhi::Buffer> staging, input, out, readback, vtPairs, eePairs;
    size_t inputBytes = 0, outBytes = 0, vtBytes = 0, eeBytes = 0, stagingBytes = 0, readbackBytes = 0;
    uint32_t vtCap = 16384, eeCap = 16384;
    std::mutex lock;

    explicit Impl(rhi::Device& d) : device(d) {}
    ~Impl() {
        job.reset(); // waits for a search still running
        if (set) device.releaseBindGroup(set);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    bool init() {
        rhi::BindingLayout b[4]{};
        for (uint32_t i = 0; i < 4; ++i) b[i] = { i, rhi::BindingType::StorageBuffer, rhi::kCompute };
        setLayout = device.createBindGroupLayout(b);
        set = device.createBindGroup(*setLayout);
        const auto shader = device.createShaderModule(loadSpirv("shaders/cloth_pairs.comp.spv"));
        const rhi::BindGroupLayout* layouts[] = { setLayout.get() };
        pipeline = device.createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(uint32_t), .constants = {} });
        return set && pipeline;
    }

    // Buffers big enough (grown by half again, so they settle); rebinds
    // the bind group when one changes.
    void reserve(size_t in, size_t outWords) {
        bool changed = false;
        auto grow = [&](std::unique_ptr<rhi::Buffer>& b, size_t& have, size_t need, uint32_t usage, rhi::Memory mem) {
            if (b && have >= need) return;
            have = std::max<size_t>(need + need / 2, 4096);
            b = device.createBuffer({ have, usage, mem });
            changed = true;
        };
        grow(input, inputBytes, in, rhi::kStorageBuffer | rhi::kCopyTarget, rhi::Memory::Device);
        grow(out, outBytes, outWords * 4, rhi::kStorageBuffer | rhi::kCopySource | rhi::kCopyTarget, rhi::Memory::Device);
        // (Only the CPU's side of these: nothing to rebind.)
        if (!staging || stagingBytes < inputBytes) {
            stagingBytes = inputBytes;
            staging = device.createBuffer({ stagingBytes, rhi::kCopySource, rhi::Memory::Upload });
        }
        if (!readback || readbackBytes < outBytes) {
            readbackBytes = outBytes;
            readback = device.createBuffer({ readbackBytes, rhi::kCopyTarget, rhi::Memory::Readback });
        }
        grow(vtPairs, vtBytes, size_t(vtCap) * 8, rhi::kStorageBuffer, rhi::Memory::Readback);
        grow(eePairs, eeBytes, size_t(eeCap) * 8, rhi::kStorageBuffer, rhi::Memory::Readback);
        if (!changed) return;
        const rhi::BindingWrite w[4] = { { .binding = 0, .buffer = input->ref() },
                                         { .binding = 1, .buffer = out->ref() },
                                         { .binding = 2, .buffer = vtPairs->ref() },
                                         { .binding = 3, .buffer = eePairs->ref() } };
        device.writeBindGroup(set, *setLayout, w);
    }
};

std::shared_ptr<ClothGpu> ClothGpu::create(rhi::Device& device) {
    const char* e = std::getenv("KHY_CLOTH_GPU");
    const std::string mode = e ? e : "";
    if (mode == "0" || mode == "off") return nullptr;
    auto impl = std::make_unique<Impl>(device);
    bool own = true;
    impl->job = device.createJob(rhi::Queue::Compute);
    if (!impl->job && mode == "shared") {
        impl->job = device.createJob(rhi::Queue::Graphics);
        own = false;
    }
    if (!impl->job) {
        log::get("ClothGpu")->info("no compute queue of its own on this GPU: cloth pairs are searched on the CPU (KHY_CLOTH_GPU=shared to try the graphics queue)");
        return nullptr;
    }
    if (!impl->init()) return nullptr;
    log::get("ClothGpu")->info("cloth pair search on the GPU ({} queue)", own ? "its own" : "the graphics");
    return std::shared_ptr<ClothGpu>(new ClothGpu(std::move(impl)));
}

ClothGpu::ClothGpu(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
ClothGpu::~ClothGpu() = default;

bool ClothGpu::search(std::vector<uint32_t>& words, uint32_t vertices, uint32_t edges, std::vector<uint32_t>& vt, std::vector<uint32_t>& ee,
                      std::vector<uint32_t>& flags) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    const auto t0 = std::chrono::steady_clock::now();
    if (words.size() <= kEeCapWord) return false;
    words[kVtCapWord] = g.vtCap;
    words[kEeCapWord] = g.eeCap;
    const size_t outWords = 2 + size_t(vertices);
    g.reserve(words.size() * 4, outWords);
    g.staging->upload(words.data(), words.size() * 4);

    rhi::CommandList& list = g.job->begin();
    list.copyBuffer(g.staging->ref(), 0, g.input->ref(), 0, words.size() * 4);
    list.fillBuffer(g.out->ref(), 0, outWords * 4, 0);
    list.barrier(rhi::kTransferWrite, rhi::kComputeRead);
    list.bindComputePipeline(*g.pipeline);
    list.bindComputeGroups(*g.pipeline, 0, { &g.set, 1 });
    // Vertices against triangles, which also flags who is near whom; then
    // edges against edges, which reads the flags.
    const uint32_t kernels[2] = { 0u, 1u };
    const uint32_t threads[2] = { vertices, edges };
    for (int k = 0; k < 2; ++k) {
        if (k == 1) list.barrier(rhi::kComputeWrite, rhi::kComputeRead);
        list.pushComputeConstants(*g.pipeline, 0, sizeof(uint32_t), &kernels[k]);
        if (threads[k] > 0) list.dispatch((threads[k] + 63) / 64, 1, 1);
    }
    list.barrier(rhi::kComputeWrite, rhi::kTransferRead);
    list.copyBuffer(g.out->ref(), 0, g.readback->ref(), 0, outWords * 4);
    list.barrier(rhi::kTransferWrite | rhi::kComputeWrite, rhi::kHostRead);
    g.job->submit();
    // A second is far longer than any search: something is wrong, so the
    // CPU answers (and waits for the GPU before it is used again).
    if (!g.job->wait(1000000000ull)) {
        g.job->wait();
        ++m_stats.declined;
        return false;
    }
    flags.resize(outWords);
    g.readback->download(flags.data(), outWords * 4);
    const uint32_t vtCount = flags[0], eeCount = flags[1];
    if (vtCount > g.vtCap || eeCount > g.eeCap) {
        // More than the buffers hold: the CPU does this one, and they grow.
        g.vtCap = std::max(g.vtCap, vtCount + vtCount / 2);
        g.eeCap = std::max(g.eeCap, eeCount + eeCount / 2);
        ++m_stats.declined;
        return false;
    }
    flags.erase(flags.begin(), flags.begin() + 2);
    vt.resize(size_t(vtCount) * 2);
    ee.resize(size_t(eeCount) * 2);
    if (vtCount) g.vtPairs->download(vt.data(), vt.size() * 4);
    if (eeCount) g.eePairs->download(ee.data(), ee.size() * 4);
    ++m_stats.searches;
    m_stats.lastMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return true;
}

} // namespace khy
