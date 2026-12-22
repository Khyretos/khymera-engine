#pragma once

#include "khy/rhi/CommandList.h"
#include "khy/rhi/ComputePipeline.h"
#include "khy/rhi/GraphicsPipeline.h"

#include <cstdint>
#include <memory>
#include <source_location>
#include <span>
#include <string>

namespace khy::rhi {

// What a buffer is used for, any combination (docs/plans/rhi.md, R1c).
inline constexpr uint32_t kVertexBuffer = 1, kIndexBuffer = 2, kUniformBuffer = 4, kStorageBuffer = 8;
// More uses: arguments of indirect draws and dispatches, copy source and target.
inline constexpr uint32_t kIndirectBuffer = 16, kCopySource = 32, kCopyTarget = 64;
// The ray tracer may read it as geometry, by its gpuAddress() (ignored by a backend or GPU without rays).
inline constexpr uint32_t kRayInput = 128;

// Where a buffer lives: Upload is CPU-written memory the GPU reads (data
// that changes every frame); Device is GPU memory, filled once when made;
// Readback is memory the GPU writes and the CPU reads back (download()).
enum class Memory : uint8_t { Upload, Device, Readback };

// What a buffer is: its size, how it is used and where it lives.
struct BufferDesc {
    uint64_t size = 0;
    uint32_t usage = 0; // BufferUsage bits
    Memory memory = Memory::Upload;
};

// A GPU buffer made by the Device; a draw names it by ref(). Dropping one that a frame in flight still draws with is fine: the
// device keeps it until that frame is done.
class Buffer {
public:
    virtual ~Buffer() = default;
    // The reference to the buffer.
    virtual BufferRef ref() const = 0;
    // The buffer's size in bytes.
    virtual uint64_t size() const = 0;
    // Writes `bytes` bytes at `offset` (Upload memory only).
    virtual void upload(const void* data, uint64_t bytes, uint64_t offset = 0) = 0;
    // Reads `bytes` bytes at `offset` (Readback or Upload memory, once the GPU is done writing them).
    virtual void download(void* /*out*/, uint64_t /*bytes*/, uint64_t /*offset*/ = 0) const {}
    // Reads in place, without download()'s copy: the first `bytes` bytes of a Readback
    // buffer (null where the backend can't); unmapRead() once read.
    virtual const void* mapRead(uint64_t /*bytes*/) const { return nullptr; }
    virtual void unmapRead() const {} // (see mapRead)
    // Where it is in GPU memory, for shaders and the ray tracer (kRayInput
    // buffers on a GPU with buffer addresses), else 0.
    virtual uint64_t gpuAddress() const { return 0; }
};

// What one binding of a bind group holds (R1d).
enum class BindingType : uint8_t { UniformBuffer, StorageBuffer, Texture };

// One binding of a layout: its number, type and stages.
struct BindingLayout {
    uint32_t binding = 0;
    BindingType type = BindingType::Texture;
    uint32_t stages = 0; // Stage bits
};

// The shape of a bind group: its bindings, as a pipeline expects them.
class BindGroupLayout {
public:
    virtual ~BindGroupLayout() = default;
};

// A sampled texture as a binding sees it: its view and its sampler (an
// rhi::Texture once the device makes textures).
struct TextureRef {
    uint64_t view = 0;
    uint64_t sampler = 0;
    bool computeWritten = false; // a compute pass writes it too (Vulkan reads it in the GENERAL layout)
    bool depth = false;          // a depth buffer read by shaders (Vulkan: the read-only depth layout)
};

// What to put at one binding: a buffer range or a texture.
struct BindingWrite {
    uint32_t binding = 0;
    BufferRef buffer{};
    uint64_t offset = 0;
    uint64_t range = 0; // 0: to the buffer's end
    TextureRef texture{};
};

// A sampled 2D texture's pixels (R1e): 8-bit colour (sRGB or linear data) or half-float light.
// BC7: 4x4 blocks of 16 bytes (khy/TextureCompress.h), only where the
// GPU samples them (VulkanDevice::bc7Supported). ASTC (ENG-F60): 16-byte
// blocks of 4x4 or 6x6, where the GPU samples them (astcSupported: phones).
enum class TextureFormat : uint8_t { RGBA8Srgb, RGBA8, RGBA16F, BC7Srgb, BC7, ASTC4x4Srgb, ASTC4x4, ASTC6x6Srgb, ASTC6x6 };
// How it repeats: Repeat both ways (a material), around the horizon only (an equirectangular sky), or not at all (a sprite atlas).
enum class Wrap : uint8_t { Repeat, RepeatAroundOnly, Clamp };

// How a sampler reads a texture: nearest texel or blended (with blended mips), clamped or repeated.
struct SamplerDesc {
    bool nearest = false;
    Wrap wrap = Wrap::Clamp;
};
// A sampler made by the Device; a binding names it in a TextureRef.
class Sampler {
public:
    virtual ~Sampler() = default;
    virtual uint64_t handle() const = 0; // the backend's own sampler (VkSampler, GL sampler name)
};

// What a texture is: its size, mips, format and use.
struct TextureDesc {
    uint32_t width = 0, height = 0;
    uint32_t levels = 1; // mips, stored one after another, each half as wide and tall
    TextureFormat format = TextureFormat::RGBA8Srgb;
    Wrap wrap = Wrap::Repeat;
    bool blendLevels = true; // trilinear between mips (else the nearest one)
    bool anisotropic = false; // sharp at glancing angles, where the GPU can
    bool nearest = false;     // the nearest texel of the full-size image, no mips (pixel art stays crisp)
};

// A texture made by the Device, with its sampler; a bind group names it by ref().
class Texture {
public:
    virtual ~Texture() = default;
    // The reference to the texture.
    virtual TextureRef ref() const = 0;
};

// Which GPU queue a job runs on: the one that draws, or one of its own for
// compute (runs beside the frame, so a long search doesn't hold drawing up).
enum class Queue : uint8_t { Graphics, Compute };

// GPU work outside the frame that the CPU waits for (a physics search, a
// bake): record into begin(), submit(), then wait() before reading back.
// One job at a time per GpuJob; begin() again once wait() said done.
class GpuJob {
public:
    virtual ~GpuJob() = default;
    // The command list to record into (outside any render pass).
    virtual CommandList& begin() = 0;
    // Sends what was recorded to the queue.
    virtual void submit() = 0;
    // Waits up to `timeoutNs` for the GPU to finish; false on time out (then wait again before reusing it).
    virtual bool wait(uint64_t timeoutNs = UINT64_MAX) = 0;
};

// Makes the GPU resources a backend draws with.
class Device {
public:
    virtual ~Device() = default;
    // `initial` (desc.size bytes) fills the buffer when it is made; Device
    // memory without it starts undefined (for buffers the GPU writes).
    virtual std::unique_ptr<Buffer> createBuffer(const BufferDesc& desc, const void* initial = nullptr) = 0;
    // A descriptor set layout with these bindings.
    virtual std::unique_ptr<BindGroupLayout> createBindGroupLayout(std::span<const BindingLayout> bindings) = 0;
    // A bind group of `layout`, kept until the device goes; {0} when none can be made.
    virtual BindGroup createBindGroup(const BindGroupLayout& layout) = 0;
    // Points the group's bindings at buffers and textures (each binding's type from the layout).
    virtual void writeBindGroup(BindGroup group, const BindGroupLayout& layout, std::span<const BindingWrite> writes) = 0;
    // Gives a group back. Frames in flight may still have it bound: the device keeps it until they are done.
    virtual void releaseBindGroup(BindGroup group) = 0;
    // `pixels`: every level of desc, level 0 first.
    virtual std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels) = 0;
    // The same, with the upload recorded into `record` (a frame's commands) instead of
    // waited for: keep `staging` until that frame is done. Default: uploads now.
    virtual std::unique_ptr<Texture> createTexture(const TextureDesc& desc, const void* pixels, CommandList& /*record*/,
                                                   std::unique_ptr<Buffer>& staging) {
        staging.reset();
        return createTexture(desc, pixels);
    }
    // `spirv`: the shader's 32-bit words (R1h).
    virtual std::unique_ptr<ShaderModule> createShaderModule(std::span<const uint32_t> spirv) = 0;
    // A pipeline of the two shaders, the state and the bind group layouts in `desc`; null when none can be made.
    virtual std::unique_ptr<GraphicsPipeline> createGraphicsPipeline(const GraphicsPipelineDesc& desc) = 0;
    // A compute pipeline (khy/rhi/ComputePipeline.h); null where the backend has no compute
    // (the GL tier) or the shader can't be made: the caller then skips that work.
    virtual std::unique_ptr<ComputePipeline> createComputePipeline(const ComputePipelineDesc& /*desc*/) { return nullptr; }
    // How many samples the pass's colour target has (MSAA); 1 where the backend has no passes (GL).
    virtual uint32_t passSamples(RenderPassRef /*pass*/) const { return 1; }
    // Waits until the GPU has finished everything (shutdown, freeing what a frame in flight reads).
    // `where` names the caller in the stall log.
    virtual void waitIdle(std::source_location /*where*/ = std::source_location::current()) {}
    // A sampler, to read textures with other than their own.
    virtual std::unique_ptr<Sampler> createSampler(const SamplerDesc& /*desc*/) { return nullptr; }
    // The most push constant bytes a pipeline may have (128 everywhere, more on most desktop GPUs).
    virtual uint32_t maxPushConstantBytes() const { return 128; }
    // True on a GPU drawn by the CPU (lavapipe, SwiftShader): heavy compute is faster on the CPU there.
    virtual bool softwareGpu() const { return false; }
    // The GPU samples BC7 (desktop) or ASTC 4x4/6x6 LDR (phones) as they are.
    virtual bool bc7Supported() const { return false; }
    virtual bool astcSupported() const { return false; } // (see bc7Supported)
    // The GPU draws many indirect commands in one call (drawIndexedIndirect with a count above 1).
    virtual bool multiDrawIndirect() const { return false; }
    // A job on `queue`; null where the backend has no compute or the GPU has no compute queue of its own.
    virtual std::unique_ptr<GpuJob> createJob(Queue /*queue*/) { return nullptr; }

    // The GPU's name, as its driver says it ("AMD Radeon RX 7900 XTX", "llvmpipe ...").
    virtual std::string name() const { return {}; }
    // Megabytes the engine has in the GPU's own memory now (the profiler's "GPU memory MB").
    virtual double usedMemoryMb() const { return 0.0; }
    // Frees the staging memory of uploads the GPU has finished (once a frame).
    virtual void collectUploads() {}

    // Pipelines kept on disk between runs, so the next start doesn't build them again.
    struct PipelineStats {
        uint32_t built = 0;     // pipelines built this run
        double buildMs = 0.0;   // time spent building them, all threads together
        size_t loadedBytes = 0; // cache read at the start
    };
    // Writes the pipelines built so far to the cache on disk.
    virtual void savePipelineCache() {}
    // How many pipelines this run built, and how long that took.
    virtual PipelineStats pipelineStats() const { return {}; }
};

} // namespace khy::rhi
