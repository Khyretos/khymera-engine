#pragma once

// Our Vulkan shaders as OpenGL ones (docs/plans/rhi.md, R2): SPIR-V in,
// GLSL 330 core or GLSL ES 300 out, through SPIRV-Cross (Apache-2.0,
// third_party/spirv-cross). The same .spv files, no second copy of any shader.
//
// What changes on the way:
// - set S, binding B becomes a resource named khy_sS_bB (blocks: KhySS_BBV in
//   the vertex stage, KhySS_BBF in the fragment one),
//   which the GL device gives a texture unit or a uniform-buffer binding by
//   name after linking (GL 3.3 / ES 3.0 have no layout(binding));
// - push constants become a uniform block per stage (KhyPushV, KhyPushF), fed
//   from the same bytes;
// - the varyings are named by location (khy_vN), so the stages match by name;
// - clip-space depth goes from Vulkan's 0..1 to GL's -1..1. Y is left as it
//   is: the GL backend keeps Vulkan's image layout (row 0 on top) and turns
//   the picture only when it shows it, which also turns the triangles'
//   winding (the device swaps the front face).

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace khy::rhi::gl {

struct CrossResource {
    enum class Kind : uint8_t { UniformBuffer, StorageBuffer, Texture, PushConstants };
    Kind kind = Kind::Texture;
    uint32_t set = 0, binding = 0;
    std::string name; // the block's name (buffers) or the sampler's (textures)
    uint32_t stage = 0; // rhi::Stage bit of the stage that declares it (push constants: one entry per stage)
};

struct CrossProgram {
    std::string vertex, fragment;
    std::vector<CrossResource> resources; // textures once per (set, binding); blocks and push constants once per stage
    bool baseInstance = false; // the vertex shader reads SPIRV_Cross_BaseInstance (it uses gl_InstanceIndex)
};

struct CrossOptions {
    bool es = false;       // GLSL ES 300 (GLES 3, WebGL2), else GLSL 330 core
    bool storageBuffers = false; // the context has them (GL 4.3 / ES 3.1); otherwise a shader that uses one is refused
};

// Throws std::runtime_error with SPIRV-Cross's reason when a shader can't be
// expressed (a storage buffer without the support, separate samplers, ...).
CrossProgram crossCompile(std::span<const uint32_t> vertex, std::span<const uint32_t> fragment, std::span<const uint32_t> fragmentConstants,
                          const CrossOptions& options);

} // namespace khy::rhi::gl
