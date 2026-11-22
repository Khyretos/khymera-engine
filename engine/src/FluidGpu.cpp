#include "kke/FluidGpu.h"

#include "kke/Log.h"
#include "kke/rhi/Device.h"
#include "ShaderFile.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace kke {

namespace {

// engine/shaders/fluid_neighbours.comp's push constants.
struct Push {
    uint32_t count, tableSize, stride, cellOffset;
    float invCell, radius2;
};
static_assert(sizeof(Push) == 24, "fluid_neighbours.comp reads six 32-bit words");

constexpr uint32_t kMaxStride = 256; // more neighbours than this: the CPU keeps searching

} // namespace

struct FluidGpu::Impl {
    rhi::Device& device;
    std::unique_ptr<rhi::GpuJob> job;
    std::unique_ptr<rhi::BindGroupLayout> setLayout;
    rhi::BindGroup set{};
    std::unique_ptr<rhi::ComputePipeline> pipeline;
    // In: staged on the CPU, copied to the GPU. Out: written by the shader
    // where the CPU reads it.
    std::unique_ptr<rhi::Buffer> staging, input, out;
    size_t stagingBytes = 0, inputBytes = 0, outBytes = 0;
    std::mutex lock;
    bool late = false; // a search outlived its second: the GPU still owns the buffers

    explicit Impl(rhi::Device& d) : device(d) {}
    ~Impl() {
        job.reset(); // waits for a search still running
        if (set) device.releaseBindGroup(set);
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    bool init() {
        const rhi::BindingLayout b[2] = { { 0, rhi::BindingType::StorageBuffer, rhi::kCompute }, { 1, rhi::BindingType::StorageBuffer, rhi::kCompute } };
        setLayout = device.createBindGroupLayout(b);
        set = device.createBindGroup(*setLayout);
        const auto shader = device.createShaderModule(loadSpirv("shaders/fluid_neighbours.comp.spv"));
        const rhi::BindGroupLayout* layouts[] = { setLayout.get() };
        pipeline = device.createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(Push), .constants = {} });
        return set && pipeline;
    }

    // Buffers big enough (grown by half again, so they settle); rebinds
    // the bind group when one changes.
    void reserve(size_t in, size_t outWords) {
        bool changed = false;
        auto grow = [&](std::unique_ptr<rhi::Buffer>& b, size_t& have, size_t need, uint32_t usage, rhi::Memory mem) {
            if (b && have >= need) return false;
            have = std::max<size_t>(need + need / 2, 4096);
            b = device.createBuffer({ have, usage, mem });
            return true;
        };
        changed |= grow(input, inputBytes, in, rhi::kStorageBuffer | rhi::kCopyTarget, rhi::Memory::Device);
        changed |= grow(out, outBytes, outWords * 4, rhi::kStorageBuffer | rhi::kCopyTarget, rhi::Memory::Readback);
        // (Only the CPU's side of this one: nothing to rebind.)
        grow(staging, stagingBytes, inputBytes, rhi::kCopySource, rhi::Memory::Upload);
        if (!changed) return;
        const rhi::BindingWrite w[2] = { { .binding = 0, .buffer = input->ref() }, { .binding = 1, .buffer = out->ref() } };
        device.writeBindGroup(set, *setLayout, w);
    }
};

std::shared_ptr<FluidGpu> FluidGpu::create(rhi::Device& device) {
    const char* e = std::getenv("KKE_FLUID_GPU");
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
        log::get("FluidGpu")->info("no compute queue of its own on this GPU: the liquid's neighbours are found on the CPU (KKE_FLUID_GPU=shared to try the graphics queue)");
        return nullptr;
    }
    if (!impl->init()) return nullptr;
    log::get("FluidGpu")->info("liquid neighbour search on the GPU ({} queue)", own ? "its own" : "the graphics");
    std::shared_ptr<FluidGpu> gpu(new FluidGpu(std::move(impl)));
    const char* check = std::getenv("KKE_FLUID_GPU_CHECK");
    gpu->m_check = check && std::string(check) == "1";
    return gpu;
}

FluidGpu::FluidGpu(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}
FluidGpu::~FluidGpu() = default;

bool FluidGpu::search(const Query& q, uint32_t& stride, std::vector<uint32_t>& list, std::vector<uint32_t>& counts) {
    Impl& g = *m_impl;
    const std::lock_guard<std::mutex> hold(g.lock);
    if (q.count == 0 || q.tableSize == 0) return false;
    // A late search still running: the CPU searches until it is done
    // (never waiting on it here, so a hung GPU can't stall the step).
    if (g.late) {
        if (!g.job->wait(0)) return false;
        g.late = false;
    }
    const size_t n = q.count;
    const size_t cellWords = size_t(q.tableSize) + 1;
    m_words.resize(n * 4 + cellWords);
    for (size_t s = 0; s < n; ++s) {
        std::memcpy(&m_words[s * 4], &q.positions[s], sizeof(glm::vec3));
        m_words[s * 4 + 3] = 0;
    }
    std::memcpy(&m_words[n * 4], q.cellStart, cellWords * 4);
    const size_t outWords = 1 + n + n * size_t(stride);
    g.reserve(m_words.size() * 4, outWords);
    g.staging->upload(m_words.data(), m_words.size() * 4);

    rhi::CommandList& cmd = g.job->begin();
    cmd.copyBuffer(g.staging->ref(), 0, g.input->ref(), 0, m_words.size() * 4);
    cmd.fillBuffer(g.out->ref(), 0, 4, 0);
    cmd.barrier(rhi::kTransferWrite, rhi::kComputeRead);
    cmd.bindComputePipeline(*g.pipeline);
    cmd.bindComputeGroups(*g.pipeline, 0, { &g.set, 1 });
    const Push push{ static_cast<uint32_t>(n), q.tableSize, stride, static_cast<uint32_t>(n * 4), q.invCellSize, q.radius2 };
    cmd.pushComputeConstants(*g.pipeline, 0, sizeof(Push), &push);
    cmd.dispatch(static_cast<uint32_t>((n + 63) / 64), 1, 1);
    cmd.barrier(rhi::kComputeWrite, rhi::kHostRead);
    g.job->submit();
    // A second is far longer than any search: something is wrong, so the
    // CPU answers this one, and the GPU is used again once it has finished.
    if (!g.job->wait(1000000000ull)) {
        g.late = true;
        return false;
    }
    m_out.resize(1 + n);
    g.out->download(m_out.data(), m_out.size() * 4);
    if (m_out[0] > stride) {
        // A slot with more neighbours than the lists hold: the CPU does
        // this one, and the lists grow for the next.
        stride = std::min(kMaxStride, std::max(stride + stride / 2, m_out[0] + 8));
        return false;
    }
    counts.assign(m_out.begin() + 1, m_out.end());
    list.resize(n * size_t(stride));
    if (!list.empty()) g.out->download(list.data(), list.size() * 4, (1 + n) * 4);
    return true;
}

} // namespace kke
