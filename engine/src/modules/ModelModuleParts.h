#pragma once

// ModelModule's push constants and shadow binder, shared by ModelModule.cpp and the
// Vulkan half (backends/render/vulkan/ModelModuleVulkan.cpp).

#include "khy/Pipeline.h"
#include "khy/rhi/CommandList.h"

#include <glm/glm.hpp>

#include <span>

namespace khy {

inline constexpr float kKhyTriangleShare = 0.1f; // KHY ray tracing traces about this share of a part's triangles

// Matches model.vert/model.frag: material = (metallic, roughness, overlay
// tile size in metres or 0, overlay strength); tint.rgb = the material's
// base colour times the instance tint (sRGB).
// keep: the dither range of a LOD cross-fade (khy::lodFadeKeep): model.frag
// draws a pixel when keep.x <= its threshold < keep.y. emissive.rgb: the
// material's glow (ModelMaterial::emissive). 128 bytes in all: Vulkan's
// smallest guaranteed push-constant size, so nothing more fits here.
struct PushConstants { glm::mat4 model; glm::vec4 material; glm::vec4 tint; glm::vec4 keep{ 0.0f, 2.0f, 0.0f, 0.0f }; glm::vec4 emissive{ 0.0f }; }; // keep.z: 1 = a character (no snow)
static_assert(sizeof(PushConstants) == 128, "model.frag's push constants: 128 bytes at most");
struct ShadowPushConstants { glm::mat4 lightViewProj; glm::mat4 model; };

// The shadow pass part by part: the plain depth pipeline, or for a cut-out
// material the alpha-testing one with the material's maps at set 0. Binds
// and pushes only when that changes.
struct ShadowBinder {
    rhi::CommandList& list;
    Pipeline& plain;
    Pipeline* cutout; // null: none, cut-out parts cast solid shadows
    ShadowPushConstants pc;
    Pipeline* bound;  // what the list has bound now
    rhi::BindGroup maps{};

    void use(bool cut, rhi::BindGroup set) {
        Pipeline* want = cut && cutout && set ? cutout : &plain;
        if (want != bound) {
            want->bind(list);
            list.pushConstants(*want, rhi::kVertex, 0, sizeof(pc), &pc);
            bound = want;
            maps = {};
        }
        if (want == cutout && set != maps) {
            list.bindGroups(*want, 0, std::span<const rhi::BindGroup>(&set, 1));
            maps = set;
        }
    }
    void push(const ShadowPushConstants& next) {
        pc = next;
        list.pushConstants(*bound, rhi::kVertex, 0, sizeof(pc), &pc);
    }
};

} // namespace khy
