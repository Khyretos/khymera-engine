#pragma once

#include "khy/rhi/Device.h"
#include "khy/rhi/PipelineState.h"


#include <glm/glm.hpp>
#include <array>
#include <vector>
#include <cstdint>
#include <memory>

namespace khy {

namespace rhi {
class CommandList;
}

// One vertex: position, colour, normal and texture coordinates.
struct Vertex {
    glm::vec3 position;
    glm::vec3 color;
    glm::vec3 normal;
    // Appended, not inserted -- keeps every existing struct-initializer
    // call site (PhysicsModule, DestructionModule) valid without
    // needing every one updated just to add this field. Defaults to
    // (0,0) via each Vertex's own default member initializer below,
    // meaning code that doesn't set it explicitly gets a harmless,
    // well-defined UV rather than uninitialized memory -- correct for
    // objects sampling a flat, single-color material texture (see
    // khy::Application's own default white texture), where the exact
    // UV value genuinely doesn't matter.
    glm::vec2 uv{0.0f, 0.0f};

    // How the vertex is laid out in memory.
    static rhi::VertexBinding bindingDescription();
    // What each part of a vertex is.
    static std::array<rhi::VertexAttribute, 4> attributeDescriptions();
};

// A box with flat faces added to a mesh: four corners a face with its outward normal, wound
// counter-clockwise seen from outside, uv (0, 0).
void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& center, const glm::vec3& half, const glm::vec3& color);
// The same box moved and turned by `transform`, its middle at the transform's origin.
void appendBox(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::mat4& transform, const glm::vec3& half, const glm::vec3& color);
// The same from two opposite corners.
void appendBoxBetween(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices, const glm::vec3& min, const glm::vec3& max, const glm::vec3& color);

// A GPU-resident mesh: vertex + index buffer, ready to bind and draw.
class Mesh {
public:
    // Where the buffers live. DeviceLocal: GPU memory, copied through a staging
    // buffer (the upload waits for the GPU queue to be idle: fine at load time, a
    // hitch mid-game). HostVisible: written directly, no copy and no wait, a little
    // slower to draw; for short-lived meshes made while the game runs (thumbnails,
    // previews).
    enum class Memory : uint8_t { DeviceLocal, HostVisible };
    // On any rhi::Device (Application::gpu()).
    Mesh(rhi::Device& device, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, Memory memory = Memory::DeviceLocal);

    // Binds the mesh for drawing (vertices at binding 0, and the indices).
    void bind(rhi::CommandList& list) const;
    // Draws the mesh.
    void draw(rhi::CommandList& list) const;
    // `instances` copies in one call (per-instance data bound by the
    // caller at binding 1, see ModelModule's instanced pipeline).
    void drawInstanced(rhi::CommandList& list, uint32_t instances, uint32_t firstInstance = 0) const;

    // The vertex buffer, for a draw with another index list over the same vertices (a level of detail, khy/LodChain.h).
    const rhi::Buffer& vertexBuffer() const { return *m_vertexBuffer; }
    const rhi::Buffer& indexBuffer() const { return *m_indexBuffer; } // its own index list
    uint32_t indexCount() const { return m_indexCount; }              // indices in it

    // Makes a cube.
    static Mesh createCube(rhi::Device& device); // the same cube through the RHI device (Vulkan or the GL tier)

private:
    std::unique_ptr<rhi::Buffer> m_vertexBuffer;
    std::unique_ptr<rhi::Buffer> m_indexBuffer;
    uint32_t m_indexCount = 0;
};

} // namespace khy
