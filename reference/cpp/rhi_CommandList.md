# khy/rhi/CommandList.h

The render hardware interface (RHI, docs/plans/rhi.md): what drawing code says to the GPU without naming a graphics API, so the same module draws through Vulkan today and OpenGL ES 3 / WebGL2 next. R1a is the command list the graphics path draws with; compute dispatches, barriers and copies go through it too (the GL tier has no compute, so they never run there).

- `struct BindGroup`: What a descriptor set binds (Vulkan: the VkDescriptorSet; GL: the backend's table of textures and buffers), and a buffer, as handles the caller passes on without looking inside.
- `struct BufferRef`: A reference to a buffer.
- `enum class IndexType : uint8_t`: The size of an index: 16 or 32 bits.
- `class CommandList`: The draws of one pass, recorded in order. Vulkan records them into a command buffer; GL plays them at once.
- `virtual void bindPipeline(const Pipeline& pipeline) = 0`: Uses a pipeline for what is drawn next.
- `virtual void bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) = 0`: Sets `firstSet` .. firstSet + groups.size() - 1 of `pipeline`'s layout.
- `virtual void pushConstants(const Pipeline& pipeline, uint32_t stages, uint32_t offset, uint32_t size, const void* data) = 0`: `size` bytes of push constants at `offset`, for these shader stages.
- `virtual void bindVertexBuffer(uint32_t slot, BufferRef buffer, uint64_t offset) = 0`: vertices from this buffer for that slot
- `virtual void bindIndexBuffer(BufferRef buffer, uint64_t offset, IndexType type) = 0`: indices from this buffer
- `virtual void draw(uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance) = 0`: Draws `vertices` vertices `instances` times.
- `virtual void drawIndexed(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) = 0`: Draws `indices` indices of the bound index buffer `instances` times.
- `virtual void setViewport(float x, float y, float width, float height) = 0`: pixels of the target
- `virtual void setScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) = 0`: pixels outside are not drawn
- `virtual void drawIndexedIndirect(BufferRef , uint64_t , uint32_t , uint32_t )`: Draws whose arguments the GPU wrote (drawCount records of `stride` bytes at `offset`: VkDrawIndexedIndirectCommand's layout, five 32-bit numbers). argsoffsetdrawCountstride
- `virtual void bindComputePipeline(const ComputePipeline& )`: Compute and copies (khy/rhi/ComputePipeline.h), outside any render pass: in Module::onCompute, computeEveryFrame or prepass. A backend without compute (the GL tier) makes no compute pipelines (Device::createComputePipeline gives null), so these are never reached there and do nothing. pipeline
- `virtual void bindComputeGroups(const ComputePipeline& , uint32_t , std::span<const BindGroup> )`: pipelinefirstSetgroups as bindGroups
- `virtual void pushComputeConstants(const ComputePipeline& , uint32_t , uint32_t , const void* )`: As pushConstants, for the compute stage. pipelineoffsetsizedata
- `virtual void dispatch(uint32_t , uint32_t , uint32_t )`: Runs the bound compute pipeline over x * y * z work groups. xyz
- `virtual void dispatchIndirect(BufferRef , uint64_t )`: The same with the group counts read from `args` at `offset` (three 32-bit numbers). argsoffset
- `virtual void barrier(uint32_t , uint32_t )`: Makes what was written before (`after`: kComputeWrite, kTransferWrite, kHostWrite) visible to what comes next (`before`: kComputeRead, kVertexRead, ...). afterbefore
- `virtual void copyBuffer(BufferRef , uint64_t , BufferRef , uint64_t , uint64_t )`: Copies `bytes` from one buffer to another. fromfromOffsettotoOffsetbytes
- `virtual void fillBuffer(BufferRef , uint64_t , uint64_t , uint32_t )`: Fills `bytes` (a multiple of 4) at `offset` with the 32-bit `value`. bufferoffsetbytesvalue
- `struct std::hash<khy::rhi::BindGroup>`: Bind groups and buffers as keys of unordered maps. by handle
- `struct std::hash<khy::rhi::BufferRef>`: by handle
