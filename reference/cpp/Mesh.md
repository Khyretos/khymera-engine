# khy/Mesh.h

One vertex: position, colour, normal and texture coordinates.

- `struct Vertex`: One vertex: position, colour, normal and texture coordinates.
- `static rhi::VertexBinding bindingDescription()`: How the vertex is laid out in memory.
- `static std::array<rhi::VertexAttribute, 4> attributeDescriptions()`: What each part of a vertex is.
- `void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& center, const glm::vec3& half, const glm::vec3& color)`: A box with flat faces added to a mesh: four corners a face with its outward normal, wound counter-clockwise seen from outside, uv (0, 0).
- `void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::mat4& transform, const glm::vec3& half, const glm::vec3& color)`: The same box moved and turned by `transform`, its middle at the transform's origin.
- `void appendBoxBetween(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& min, const glm::vec3& max, const glm::vec3& color)`: The same from two opposite corners.
- `class Mesh`: A GPU-resident mesh: vertex + index buffer, ready to bind and draw.
- `enum class Memory : uint8_t`: Where the buffers live. DeviceLocal: GPU memory, copied through a staging buffer (the upload waits for the GPU queue to be idle: fine at load time, a hitch mid-game). HostVisible: written directly, no copy and no wait, a little slower to draw; for short-lived meshes made while the game runs (thumbnails, previews).
- `void bind(rhi::CommandList& list) const`: Binds the mesh for drawing (vertices at binding 0, and the indices).
- `void draw(rhi::CommandList& list) const`: Draws the mesh.
- `void drawInstanced(rhi::CommandList& list, uint32_t instances, uint32_t firstInstance = 0) const`: `instances` copies in one call (per-instance data bound by the caller at binding 1, see ModelModule's instanced pipeline).
- `const rhi::Buffer& vertexBuffer() const`: The vertex buffer, for a draw with another index list over the same vertices (a level of detail, khy/LodChain.h).
- `const rhi::Buffer& indexBuffer() const`: its own index list
- `uint32_t indexCount() const`: indices in it
- `static Mesh createCube(rhi::Device& device)`: Makes a cube. the same cube through the RHI device (Vulkan or the GL tier)
