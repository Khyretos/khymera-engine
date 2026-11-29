#pragma once

#include "khy/rhi/PipelineState.h"

#include <cstdint>
#include <span>

namespace khy::rhi {

class BindGroupLayout; // Device.h
class ShaderModule;    // GraphicsPipeline.h

// Everything a compute pipeline is made from: one shader, its bind group
// layouts (set 0, 1, ...), its push constants and its specialization constants.
struct ComputePipelineDesc {
    const ShaderModule* shader = nullptr;
    std::span<const BindGroupLayout* const> bindGroupLayouts;
    uint32_t pushConstantSize = 0;          // bytes, from offset 0 (0: none)
    std::span<const uint32_t> constants;    // constant_id 0, 1, ..., 32 bits each
};

// A compute pipeline made by the Device (Device::createComputePipeline).
class ComputePipeline {
public:
    virtual ~ComputePipeline() = default;
};

// What a barrier waits for and what it lets go, any combination of the bits
// below: CommandList::barrier(kComputeWrite, kVertexRead) makes a compute
// shader's writes visible to the vertex shaders and attributes that follow.
// One global memory barrier per call: simple, and as fast as per-buffer ones
// on the GPUs we ship for.
inline constexpr uint32_t kComputeWrite = 1 << 0;   // a compute shader wrote it
inline constexpr uint32_t kTransferWrite = 1 << 1;  // a copy or fill wrote it
inline constexpr uint32_t kHostWrite = 1 << 2;      // the CPU wrote it (Upload memory)
inline constexpr uint32_t kComputeRead = 1 << 3;    // a compute shader reads (or writes) it next
inline constexpr uint32_t kVertexRead = 1 << 4;     // vertex attributes, index buffers and vertex shaders read it next
inline constexpr uint32_t kFragmentRead = 1 << 5;   // fragment shaders read it next
inline constexpr uint32_t kIndirectRead = 1 << 6;   // an indirect draw or dispatch reads its arguments from it next
inline constexpr uint32_t kTransferRead = 1 << 7;   // a copy reads it next
inline constexpr uint32_t kHostRead = 1 << 8;       // the CPU reads it back next
inline constexpr uint32_t kTransferWriteNext = 1 << 9; // a copy or fill writes it next (after reads: write after read)

} // namespace khy::rhi
