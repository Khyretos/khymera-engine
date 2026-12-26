# khy/GpuCulling.h

Credit: culling the instances in a compute shader and writing the draw commands for indirect draws is the GPU-driven pipeline of Haar and Aaltonen 2015, "GPU-Driven Rendering Pipelines" (SIGGRAPH 2015, Advances in Real-Time Rendering, https://advances.realtimerendering.com/s2015/aaltonenhaar_siggraph2015_combined_final_footer_220dpi.pdf). Idea only, nothing copied; ours culls whole instances of a rigid model, not clusters of triangles.

- `struct GpuCullSlot`: What the shader reads per instance (std430: 144 bytes).
- `constexpr uint32_t gpuCullShadowLevel(uint32_t level, uint32_t bias, uint32_t groupLevels)`: PF6: a far sun cascade draws its casters `bias` levels coarser than the camera's (gpu_cull.comp does the same sum), but never past the group's last level. The level a copy lands on, and the set of levels (a bit mask) a pass must expect when the camera's copies can be at the levels of `mask`: every landing level is in it.
- `constexpr uint32_t gpuCullPossibleLevels(uint32_t mask, uint32_t bias)`: The detail levels a GPU culling pass may pick from, given the model's level mask and the bias.
- `class GpuCullSlots`: The slots the GPU culling reads.
- `uint32_t allocate()`: Gives a free slot.
- `void release(uint32_t slot)`: Gives a slot back.
- `GpuCullSlot& at(uint32_t slot)`: A slot.
- `const GpuCullSlot& at(uint32_t slot) const`: A slot (read only).
- `void markDirty(uint32_t slot)`: It changed: sent with the next upload.
- `void markAllDirty()`: Everything is sent again (the GPU copy was made anew).
- `uint32_t size() const`: Slots in use or free, the highest index + 1: the shader's range.
- `const std::vector<uint32_t>& dirty() const`: slots changed since clearDirty (to upload)
- `void clearDirty()`: they were uploaded
