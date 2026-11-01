#include "GlShaderCross.h"

#include "kke/rhi/CommandList.h" // Stage

#include <spirv_glsl.hpp>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace kke::rhi::gl {

namespace {

std::string resourceName(uint32_t set, uint32_t binding) { return "kke_s" + std::to_string(set) + "_b" + std::to_string(binding); }
std::string blockName(uint32_t set, uint32_t binding) { return "KkeS" + std::to_string(set) + "_B" + std::to_string(binding); }

void addOnce(std::vector<CrossResource>& out, CrossResource r) {
    for (const CrossResource& o : out)
        if (o.kind == r.kind && o.set == r.set && o.binding == r.binding && (r.kind != CrossResource::Kind::PushConstants || o.stage == r.stage))
            return;
    out.push_back(std::move(r));
}

std::string compileStage(std::span<const uint32_t> words, bool vertex, std::span<const uint32_t> constants, const CrossOptions& options,
                         std::vector<CrossResource>& resources) {
    spirv_cross::CompilerGLSL c(words.data(), words.size());
    spirv_cross::CompilerGLSL::Options o = c.get_common_options();
    o.version = options.es ? 300 : 330;
    o.es = options.es;
    o.vertex.fixup_clipspace = true; // Vulkan's depth 0..1 to GL's -1..1
    o.vertex.flip_vert_y = false;    // the device keeps Vulkan's row order (GlShaderCross.h)
    o.emit_push_constant_as_uniform_buffer = true;
    o.enable_420pack_extension = false;
    o.separate_shader_objects = false;
    o.fragment.default_float_precision = spirv_cross::CompilerGLSL::Options::Highp;
    o.fragment.default_int_precision = spirv_cross::CompilerGLSL::Options::Highp;
    c.set_common_options(o);

    const spirv_cross::ShaderResources res = c.get_shader_resources();
    const uint32_t stage = vertex ? kVertex : kFragment;
    if (!res.separate_images.empty() || !res.separate_samplers.empty())
        throw std::runtime_error("separate images and samplers have no GL 3.3 / ES 3.0 form (use combined image samplers)");
    if (!res.storage_images.empty()) throw std::runtime_error("storage images aren't on the GL tier");
    if (!res.storage_buffers.empty() && !options.storageBuffers) throw std::runtime_error("storage buffers need GL 4.3 or ES 3.1");

    auto setAndBinding = [&](spirv_cross::ID id) {
        return std::pair{ c.get_decoration(id, spv::DecorationDescriptorSet), c.get_decoration(id, spv::DecorationBinding) };
    };
    for (const spirv_cross::Resource& r : res.uniform_buffers) {
        const auto [set, binding] = setAndBinding(r.id);
        c.set_name(r.id, resourceName(set, binding));
        c.set_name(r.base_type_id, blockName(set, binding));
        addOnce(resources, { CrossResource::Kind::UniformBuffer, set, binding, blockName(set, binding), stage });
    }
    for (const spirv_cross::Resource& r : res.storage_buffers) {
        const auto [set, binding] = setAndBinding(r.id);
        c.set_name(r.id, resourceName(set, binding));
        c.set_name(r.base_type_id, blockName(set, binding));
        addOnce(resources, { CrossResource::Kind::StorageBuffer, set, binding, blockName(set, binding), stage });
    }
    for (const spirv_cross::Resource& r : res.sampled_images) {
        const auto [set, binding] = setAndBinding(r.id);
        c.set_name(r.id, resourceName(set, binding));
        addOnce(resources, { CrossResource::Kind::Texture, set, binding, resourceName(set, binding), stage });
    }
    for (const spirv_cross::Resource& r : res.push_constant_buffers) {
        const std::string block = vertex ? "KkePushV" : "KkePushF";
        c.set_name(r.id, vertex ? "kke_push_v" : "kke_push_f");
        c.set_name(r.base_type_id, block);
        addOnce(resources, { CrossResource::Kind::PushConstants, 0, 0, block, stage });
    }
    // The varyings meet by name in GLSL 330: name both ends by location.
    for (const spirv_cross::Resource& r : vertex ? res.stage_outputs : res.stage_inputs) {
        if (!c.has_decoration(r.id, spv::DecorationLocation)) continue;
        c.set_name(r.id, "kke_v" + std::to_string(c.get_decoration(r.id, spv::DecorationLocation)));
    }
    // Fragment specialization constants, as a pipeline sets them (PipelineConfig::fragmentConstants).
    if (!vertex) {
        for (const spirv_cross::SpecializationConstant& sc : c.get_specialization_constants()) {
            if (sc.constant_id >= constants.size()) continue;
            c.get_constant(sc.id).m.c[0].r[0].u32 = constants[sc.constant_id];
        }
    }
    return c.compile();
}

} // namespace

CrossProgram crossCompile(std::span<const uint32_t> vertex, std::span<const uint32_t> fragment, std::span<const uint32_t> fragmentConstants,
                          const CrossOptions& options) {
    CrossProgram p;
    try {
        p.vertex = compileStage(vertex, true, {}, options, p.resources);
        p.fragment = compileStage(fragment, false, fragmentConstants, options, p.resources);
    } catch (const spirv_cross::CompilerError& e) {
        throw std::runtime_error(std::string("SPIRV-Cross: ") + e.what());
    }
    p.baseInstance = p.vertex.find("SPIRV_Cross_BaseInstance") != std::string::npos;
    return p;
}

} // namespace kke::rhi::gl
