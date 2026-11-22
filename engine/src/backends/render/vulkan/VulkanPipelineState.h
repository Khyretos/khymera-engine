#pragma once

#include "kke/rhi/GraphicsPipeline.h"

#include <volk.h>

#include <vector>

// The RHI's pipeline state (kke/rhi/PipelineState.h, GraphicsPipeline.h) in
// Vulkan's words: what VulkanGpuDevice::createGraphicsPipeline fills its
// create infos from (docs/plans/rhi.md, R1h).
namespace kke::rhi::vulkan {

// Vulkan's topology for ours.
VkPrimitiveTopology topology(Topology t);
// Vulkan's cull mode for ours.
VkCullModeFlags cullMode(CullMode c);
// Vulkan's front face for ours.
VkFrontFace frontFace(FrontFace f);
// Vulkan's blend factor for ours.
VkBlendFactor blendFactor(BlendFactor b);
// Vulkan's compare operation for ours.
VkCompareOp compareOp(CompareOp c);
// Vulkan's stencil operation for ours.
VkStencilOp stencilOp(StencilOp s);
// Vulkan's vertex format for ours.
VkFormat vertexFormat(VertexFormat f);

// The one colour attachment state every colour attachment of the pass gets:
// write mask, and the blend factors for plain alpha, premultiplied alpha or the
// desc's own factors (customColorBlend); alpha always blends ONE / (ONE_MINUS_SRC_ALPHA or ZERO).
VkPipelineColorBlendAttachmentState colorBlendAttachment(const GraphicsPipelineDesc& desc);

// Viewport and scissor are always dynamic; a stencil test adds its compare mask, write mask and reference.
std::vector<VkDynamicState> dynamicStates(const GraphicsPipelineDesc& desc);

} // namespace kke::rhi::vulkan
