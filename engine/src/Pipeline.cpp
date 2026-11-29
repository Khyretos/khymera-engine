#include "khy/Pipeline.h"
#include "khy/rhi/CommandList.h"
#include "khy/rhi/Device.h"
#include "khy/Mesh.h"
#include "ShaderFile.h"

#include <array>
#include <stdexcept>
#include <vector>

namespace khy {

Pipeline::Pipeline(rhi::Device& device, rhi::RenderPassRef pass, const std::string& vertPath, const std::string& fragPath, const PipelineConfig& config) {
    auto vert = device.createShaderModule(loadSpirv(vertPath));
    auto frag = device.createShaderModule(loadSpirv(fragPath));
    rhi::GraphicsPipelineDesc desc = describe(config, config.bindGroupLayouts);
    desc.vertex = vert.get();
    desc.fragment = frag.get();
    desc.pass = pass;
    desc.samples = device.passSamples(pass);
    m_pipeline = device.createGraphicsPipeline(desc);
    if (!m_pipeline) throw std::runtime_error("no pipeline for " + vertPath + " + " + fragPath);
}

rhi::GraphicsPipelineDesc Pipeline::describe(const PipelineConfig& config, std::span<const rhi::BindGroupLayout* const> layouts) {
    static const rhi::VertexBinding kBinding = Vertex::bindingDescription();
    static const std::array<rhi::VertexAttribute, 4> kAttributes = Vertex::attributeDescriptions();
    const bool custom = !config.customVertexBindings.empty();
    std::span<const rhi::VertexBinding> bindings;
    std::span<const rhi::VertexAttribute> attributes;
    if (config.useVertexInput) {
        bindings = custom ? std::span<const rhi::VertexBinding>(config.customVertexBindings) : std::span<const rhi::VertexBinding>(&kBinding, 1);
        attributes = custom ? std::span<const rhi::VertexAttribute>(config.customVertexAttributes) : std::span<const rhi::VertexAttribute>(kAttributes);
    }

    rhi::GraphicsPipelineDesc desc{};
    desc.vertex = nullptr;
    desc.fragment = nullptr;
    desc.pass = {};
    desc.samples = 1;
    desc.useVertexInput = config.useVertexInput;
    desc.vertexBindings = bindings;
    desc.vertexAttributes = attributes;
    desc.topology = config.topology;
    desc.cullMode = config.cullMode;
    desc.frontFace = config.frontFace;
    desc.depthTestEnable = config.depthTestEnable;
    desc.depthWriteEnable = config.depthWriteEnable;
    desc.blendEnable = config.blendEnable;
    desc.premultipliedAlpha = config.premultipliedAlpha;
    desc.customColorBlend = config.customColorBlend;
    desc.srcColorBlendFactor = config.srcColorBlendFactor;
    desc.dstColorBlendFactor = config.dstColorBlendFactor;
    desc.stencilTestEnable = config.stencilTestEnable;
    desc.stencilCompareOp = config.stencilCompareOp;
    desc.stencilPassOp = config.stencilPassOp;
    desc.colorWriteEnable = config.colorWriteEnable;
    desc.alphaWriteEnable = config.alphaWriteEnable;
    desc.fullRateShading = config.fullRateShading;
    desc.depthBiasConstant = config.depthBiasConstant;
    desc.depthBiasSlope = config.depthBiasSlope;
    desc.colorAttachmentCount = config.colorAttachmentCount;
    desc.pushConstantRange = config.pushConstantRange;
    desc.bindGroupLayouts = layouts;
    desc.fragmentConstants = config.fragmentConstants;
    return desc;
}

Pipeline::~Pipeline() = default;

void Pipeline::bind(rhi::CommandList& list) const { list.bindPipeline(*this); }

} // namespace khy
