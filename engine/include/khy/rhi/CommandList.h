#pragma once

#include <cstdint>
#include <functional>
#include <span>

namespace khy {

class Pipeline;

// The render hardware interface (RHI, docs/plans/rhi.md): what drawing code
// says to the GPU without naming a graphics API, so the same module draws
// through Vulkan today and OpenGL ES 3 / WebGL2 next. R1a is the command
// list the graphics path draws with; compute dispatches, barriers and
// copies go through it too (the GL tier has no compute, so they never run there).
namespace rhi {

// What a descriptor set binds (Vulkan: the VkDescriptorSet; GL: the
// backend's table of textures and buffers), and a buffer, as handles the
// caller passes on without looking inside.
struct BindGroup {
    uint64_t handle = 0;
    explicit operator bool() const { return handle != 0; } // made (not the empty group)
    bool operator==(const BindGroup&) const = default;
};
// A reference to a buffer.
struct BufferRef {
    uint64_t handle = 0;
    explicit operator bool() const { return handle != 0; } // refers to a buffer (not the null ref)
    bool operator==(const BufferRef&) const = default;
};

class ComputePipeline; // ComputePipeline.h

// The size of an index: 16 or 32 bits.
enum class IndexType : uint8_t { U16, U32 };

// Shader stages a push constant or a binding reaches (combine with |).
inline constexpr uint32_t kVertex = 1, kFragment = 2, kCompute = 4;

// The draws of one pass, recorded in order. Vulkan records them into a
// command buffer; GL plays them at once.
class CommandList {
public:
    virtual ~CommandList() = default;

    // Uses a pipeline for what is drawn next.
    virtual void bindPipeline(const Pipeline& pipeline) = 0;
    // Sets `firstSet` .. firstSet + groups.size() - 1 of `pipeline`'s layout.
    virtual void bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) = 0;
    // `size` bytes of push constants at `offset`, for these shader stages.
    virtual void pushConstants(const Pipeline& pipeline, uint32_t stages, uint32_t offset, uint32_t size, const void* data) = 0;
    virtual void bindVertexBuffer(uint32_t slot, BufferRef buffer, uint64_t offset) = 0;      // vertices from this buffer for that slot
    virtual void bindIndexBuffer(BufferRef buffer, uint64_t offset, IndexType type) = 0;      // indices from this buffer
    // Draws `vertices` vertices `instances` times.
    virtual void draw(uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance) = 0;
    // Draws `indices` indices of the bound index buffer `instances` times.
    virtual void drawIndexed(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) = 0;
    virtual void setViewport(float x, float y, float width, float height) = 0;      // pixels of the target
    virtual void setScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) = 0; // pixels outside are not drawn
    // Draws whose arguments the GPU wrote (drawCount records of `stride` bytes at `offset`:
    // VkDrawIndexedIndirectCommand's layout, five 32-bit numbers).
    virtual void drawIndexedIndirect(BufferRef /*args*/, uint64_t /*offset*/, uint32_t /*drawCount*/, uint32_t /*stride*/) {}

    // Compute and copies (khy/rhi/ComputePipeline.h), outside any render pass: in
    // Module::onCompute, computeEveryFrame or prepass. A backend without compute (the
    // GL tier) makes no compute pipelines (Device::createComputePipeline gives null),
    // so these are never reached there and do nothing.
    virtual void bindComputePipeline(const ComputePipeline& /*pipeline*/) {}
    virtual void bindComputeGroups(const ComputePipeline& /*pipeline*/, uint32_t /*firstSet*/, std::span<const BindGroup> /*groups*/) {} // as bindGroups
    // As pushConstants, for the compute stage.
    virtual void pushComputeConstants(const ComputePipeline& /*pipeline*/, uint32_t /*offset*/, uint32_t /*size*/, const void* /*data*/) {}
    // Runs the bound compute pipeline over x * y * z work groups.
    virtual void dispatch(uint32_t /*x*/, uint32_t /*y*/, uint32_t /*z*/) {}
    // The same with the group counts read from `args` at `offset` (three 32-bit numbers).
    virtual void dispatchIndirect(BufferRef /*args*/, uint64_t /*offset*/) {}
    // Makes what was written before (`after`: kComputeWrite, kTransferWrite, kHostWrite)
    // visible to what comes next (`before`: kComputeRead, kVertexRead, ...).
    virtual void barrier(uint32_t /*after*/, uint32_t /*before*/) {}
    // Copies `bytes` from one buffer to another.
    virtual void copyBuffer(BufferRef /*from*/, uint64_t /*fromOffset*/, BufferRef /*to*/, uint64_t /*toOffset*/, uint64_t /*bytes*/) {}
    // Fills `bytes` (a multiple of 4) at `offset` with the 32-bit `value`.
    virtual void fillBuffer(BufferRef /*buffer*/, uint64_t /*offset*/, uint64_t /*bytes*/, uint32_t /*value*/) {}
};

} // namespace rhi
} // namespace khy

// Bind groups and buffers as keys of unordered maps.
template <> struct std::hash<khy::rhi::BindGroup> { // by handle
    size_t operator()(const khy::rhi::BindGroup& g) const noexcept { return std::hash<uint64_t>{}(g.handle); }
};
template <> struct std::hash<khy::rhi::BufferRef> { // by handle
    size_t operator()(const khy::rhi::BufferRef& b) const noexcept { return std::hash<uint64_t>{}(b.handle); }
};
