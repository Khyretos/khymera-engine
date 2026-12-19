#pragma once

// Credit: culling the instances in a compute shader and writing the draw commands for indirect
// draws is the GPU-driven pipeline of Haar and Aaltonen 2015, "GPU-Driven Rendering Pipelines"
// (SIGGRAPH 2015, Advances in Real-Time Rendering,
// https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf).
// Idea only, nothing copied; ours culls whole instances of a rigid model, not clusters of triangles.

// GPU culling's CPU side (docs/OPTIMIZATION.md #58): the slots the culling
// shader (engine/shaders/gpu_cull.comp) reads, one per rigid instance, and which
// of them changed since the GPU last got them. Pure bookkeeping, no GPU:
// tested in tests/test_gpu_culling.cpp. khy::GpuCuller uploads and runs it;
// ModelModule fills it.
//
// Why: with draw groups kept between frames (#56) the CPU still tested every
// instance against every view and cascade, every frame: 16 ms a frame at
// 300,000 objects on a 9800X3D. A GPU tests them all in well under a
// millisecond; the CPU then only sends one indirect draw per model part.

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// What the shader reads per instance (std430: 144 bytes).
struct GpuCullSlot {
    glm::mat4 model{ 1.0f };
    glm::vec4 tint{ 1.0f };   // rgb tint, a: wind sway
    glm::vec4 lo{ 0.0f };     // world bounds
    glm::vec4 hi{ 0.0f };
    glm::vec4 sphere{ 0.0f }; // world centre, radius
    glm::uvec4 info{ 0u };    // x group, y flags, z serial
};
static_assert(sizeof(GpuCullSlot) == 144, "shaders/gpu_cull.comp reads this layout");

constexpr uint32_t kGpuCullDrawn = 1; // info.y: the GPU path draws it
constexpr uint32_t kGpuCullNoCutout = 2; // info.y: the see-through never cuts it (ModelModule::mayHide false)

// PF6: a far sun cascade draws its casters `bias` levels coarser than the camera's (gpu_cull.comp does the same sum), but
// never past the group's last level. The level a copy lands on, and the set of levels (a bit mask) a pass must
// expect when the camera's copies can be at the levels of `mask`: every landing level is in it.
constexpr uint32_t gpuCullShadowLevel(uint32_t level, uint32_t bias, uint32_t groupLevels) {
    const uint32_t top = groupLevels > 0 ? groupLevels - 1 : 0;
    return level + bias < top ? level + bias : top;
}
// The detail levels a GPU culling pass may pick from, given the model's level mask and the bias.
constexpr uint32_t gpuCullPossibleLevels(uint32_t mask, uint32_t bias) {
    for (uint32_t k = 0; k < bias; ++k) mask |= mask << 1;
    return mask;
}

// The slots the GPU culling reads.
class GpuCullSlots {
// Gives a free slot.
public:
    // A free slot, emptied. Its serial is new, so the level of detail the
    // GPU kept for the slot's last owner isn't used for the new one.
    uint32_t allocate();
    // Gives a slot back.
    void release(uint32_t slot);

    // A slot.
    GpuCullSlot& at(uint32_t slot) { return m_slots[slot]; }
    // A slot (read only).
    const GpuCullSlot& at(uint32_t slot) const { return m_slots[slot]; }
    // It changed: sent with the next upload.
    void markDirty(uint32_t slot);
    // Everything is sent again (the GPU copy was made anew).
    void markAllDirty();

    // Slots in use or free, the highest index + 1: the shader's range.
    uint32_t size() const { return static_cast<uint32_t>(m_slots.size()); }
    const std::vector<uint32_t>& dirty() const { return m_dirty; } // slots changed since clearDirty (to upload)
    void clearDirty();                                            // they were uploaded

private:
    std::vector<GpuCullSlot> m_slots;
    std::vector<uint8_t> m_isDirty;
    std::vector<uint32_t> m_dirty;
    std::vector<uint32_t> m_free;
    uint32_t m_serial = 0;
};

} // namespace khy
