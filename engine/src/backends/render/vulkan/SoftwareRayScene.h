#pragma once
// Credit: see kke/SoftwareBvh.h.

#include "Buffer.h"
#include "RayScene.h"
#include "kke/SoftwareBvh.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace kke {

class VulkanDevice;

// kke::RayScene without ray query (ENG-F86): what RayScene forwards to in
// software mode. Every geometry's BVH lives in four shared device-local
// buffers (CWBVH nodes and triangles; refitted nodes and their triangle
// numbers), packed again when geometry comes or goes, the GPU copying what
// it already has. Each frame: refit what moved (engine/shaders/sw_refit.comp),
// write the instances and the sun grid for the slot.
class SoftwareRayScene {
public:
    using Geometry = RayScene::Geometry;
    static constexpr uint32_t kGridSize = 128; // cells per side of the sun grid

    explicit SoftwareRayScene(VulkanDevice& device);
    ~SoftwareRayScene();
    SoftwareRayScene(const SoftwareRayScene&) = delete;
    SoftwareRayScene& operator=(const SoftwareRayScene&) = delete;

    Geometry addTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices);
    // The tree refit() keeps fitting, built from `positions` and `cpuIndices` when given, else from the
    // vertices and indices read back once (that waits for the GPU).
    Geometry addDynamic(VkDeviceAddress vertices, uint32_t stride, uint32_t vertexCount, VkDeviceAddress indices, uint32_t indexCount,
                        const std::vector<glm::vec3>* positions = nullptr, const std::vector<uint32_t>* cpuIndices = nullptr);
    void refit(Geometry geometry, VkDeviceAddress vertices);
    void remove(Geometry geometry);
    void setBounds(Geometry geometry, const glm::vec3& lo, const glm::vec3& hi);
    size_t geometryCount() const { return m_geometries.size(); }

    void clear() { m_instances.clear(); }
    void add(Geometry geometry, const glm::mat4& transform);
    size_t instanceCount() const { return m_instances.size(); }

    void setSunGrid(const glm::vec3& towardsSun, const glm::vec3& centre, float radius);
    void build(VkCommandBuffer cmd, uint32_t slot);
    RayScene::SoftwareBuffers buffers(uint32_t slot) const;

private:
    struct Geo {
        bool alive = true, dynamic = false, empty = false;
        // Not on the GPU yet: the data to upload. On it: where it is.
        CompressedBvh cw;                 // static, until packed
        std::vector<glm::vec4> dynNodes;  // dynamic, until packed
        std::vector<uint32_t> prims;      // dynamic, until packed
        std::vector<uint32_t> order, levels; // dynamic: refit order, kept
        bool packed = false;
        uint32_t nodeCount = 0, triCount = 0;  // in vec4s (static) or nodes / prims (dynamic)
        uint32_t nodeBase = 0, triBase = 0;    // where they start in the shared buffers
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };      // object-space box
        bool exactBounds = false;
        VkDeviceAddress vertices = 0, indices = 0;
        uint32_t stride = 0;
        bool refitWanted = false;
    };
    struct Instance {
        Geometry geometry;
        glm::mat4 transform;
    };
    struct Slot {
        std::unique_ptr<Buffer> instances, grid, work, records;
        VkDescriptorSet refitSet = VK_NULL_HANDLE;
    };

    // Recorded into cmd (or, without one, submitted and waited for: the empty buffers at the start).
    void pack(VkCommandBuffer cmd);
    void ensureHostBuffer(std::unique_ptr<Buffer>& buffer, VkDeviceSize bytes);
    // A buffer frames in flight may still read: freed once they are done (build() counts).
    void retire(std::unique_ptr<Buffer> buffer);
    void recordRefits(VkCommandBuffer cmd, Slot& slot);
    VkPipeline computePipeline(const char* shader, VkPipelineLayout layout);

    VulkanDevice& m_device;
    std::vector<Geo> m_geometries;
    std::vector<Instance> m_instances;
    bool m_dirty = true;            // geometry came or went: pack() before the next build
    VkDeviceSize m_deadBytes = 0;   // removed geometry still in the shared buffers
    std::unique_ptr<Buffer> m_nodes, m_tris, m_dynNodes, m_dynPrims;
    Slot m_slots[RayScene::kSlots];
    uint64_t m_builds = 0;
    std::vector<std::pair<uint64_t, std::unique_ptr<Buffer>>> m_retired;
    glm::vec3 m_sun{ 0.0f, 1.0f, 0.0f }, m_centre{ 0.0f };
    float m_radius = 1000.0f;

    VkDescriptorSetLayout m_refitSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_refitLayout = VK_NULL_HANDLE, m_gatherLayout = VK_NULL_HANDLE;
    VkPipeline m_refitPipeline = VK_NULL_HANDLE, m_gatherPipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
};

} // namespace kke
