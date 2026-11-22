#pragma once

#include "kke/Buffer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kke {

class VulkanDevice;

// How a ray hit looks (one per instance; the instance's custom index is its
// place in the table the shader reads, std430, 48 bytes): its colour, and in
// classic ray tracing where its vertices are, so the hit gets its real
// normal (and vertex colour) instead of a stand-in's flat look.
struct RayMaterial {
    glm::vec4 color{1.0f};         // linear albedo (times the vertex colour when there is one)
    VkDeviceAddress vertices = 0;  // 0: a stand-in, no vertex data
    VkDeviceAddress indices = 0;   // uint32 triangle list
    uint32_t stride = 0;           // bytes per vertex
    uint32_t normalOffset = 0;     // bytes to the normal (3 floats)
    uint32_t colorOffset = ~0u;    // bytes to an sRGB vertex colour (3 floats), ~0u: none
    uint32_t unused = 0;
};
static_assert(sizeof(RayMaterial) == 48, "matches shaders/reflect.glsl's RayMaterial");

class SoftwareRayScene;

// What inline ray queries trace against (ENG-F02, VK_KHR_ray_query): triangle
// geometry as bottom-level acceleration structures, built once, and each
// frame's instances of them in a top-level structure. The engine has no
// scene graph, so whoever draws adds what rays should see: full meshes
// (classic ray tracing) or simple stand-ins for them (KKE ray tracing).
//
// Software (ENG-F86, VulkanDevice::softwareRays): the same calls build
// BVHs on the CPU instead (kke/SoftwareBvh.h), and skinned geometry is
// refitted by a compute shader; engine/shaders/sw_rays.glsl traces them. Only sun
// shadows are traced that way (each frame's instances are sorted into a
// grid seen from the sun, setSunGrid), and hits carry no material.
class RayScene {
public:
    static constexpr uint32_t kSlots = 2; // one top-level structure per frame in flight (Renderer::kMaxFramesInFlight)
    using Geometry = uint32_t;
    enum class Mode : uint8_t { Auto, Hardware, Software }; // Auto: software when VulkanDevice::softwareRays()

    explicit RayScene(VulkanDevice& device, Mode mode = Mode::Auto);
    // True when the scene is traced in software.
    bool software() const { return m_software != nullptr; }
    // Different for every RayScene made (a new one may sit where an old one was).
    uint64_t id() const { return m_id; }
    ~RayScene();
    RayScene(const RayScene&) = delete;
    RayScene& operator=(const RayScene&) = delete;

    // Triangles (positions, three indices each) as a bottom-level structure,
    // built with the next build() (nothing waits for the GPU).
    // With `normals` (one per position) the vertices keep them for shading
    // hits: material(geometry) says where.
    Geometry addTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices,
                          const std::vector<glm::vec3>* normals = nullptr);
    // A RayMaterial of `color` pointing at a geometry's own vertices (from
    // addTriangles with normals), or a flat one.
    RayMaterial material(Geometry geometry, const glm::vec4& color) const;
    // An axis-aligned box of half extents `half` round the origin: a stand-in.
    Geometry addBox(const glm::vec3& half);
    // Triangles whose vertices change every frame (a skinned character, for
    // classic ray tracing), read from GPU buffers by address: `stride` bytes
    // per vertex, the position (3 floats) first; uint32 indices. Built with
    // the next build() (nothing waits for the GPU); refit() follows the
    // vertices each frame. Software mode builds its tree on the CPU: from
    // `positions` and `cpuIndices` when given (the same triangles, any pose),
    // else from the GPU buffers read back (that waits for the GPU).
    Geometry addDynamic(VkDeviceAddress vertices, uint32_t stride, uint32_t vertexCount, VkDeviceAddress indices, uint32_t indexCount,
                        const std::vector<glm::vec3>* positions = nullptr, const std::vector<uint32_t>* cpuIndices = nullptr);
    // An update of a dynamic geometry to the vertices now at `vertices`
    // (same count), done in the next build() with every other build and
    // update of the frame (one batch, after compute shaders' writes, GPU
    // skinning, are finished). `cmd` is not used.
    void refit(VkCommandBuffer cmd, Geometry geometry, VkDeviceAddress vertices);
    // Frees a geometry (when what it stood for is gone); its id is not reused.
    // Frames still in flight may trace it: it goes once they are done.
    void remove(Geometry geometry);
    size_t geometryCount() const;

    // This frame's instances: clear(), add() each, then build().
    void clear();
    // `custom` comes back from the ray query (rayQueryGetIntersectionInstanceCustomIndexEXT,
    // 24 bits): an index into the caller's own table (material, colour).
    void add(Geometry geometry, const glm::mat4& transform, uint32_t custom, uint8_t mask = 0xff);
    size_t instanceCount() const;

    // Builds this frame's new and moved geometry, then the top-level
    // structure of slot `slot` from the instances, recorded into cmd
    // (outside a render pass), and makes it readable by
    // ray queries in fragment and compute shaders after it. The slot's
    // previous frame must be done with it (after Renderer::beginFrame).
    void build(VkCommandBuffer cmd, uint32_t slot);
    VkAccelerationStructureKHR topLevel(uint32_t slot) const { return m_top[slot % kSlots].handle; }

    // Software only. Where the sun is and what the shadow rays will see this
    // frame (before build()): rays start within `radius` of `centre`.
    void setSunGrid(const glm::vec3& towardsSun, const glm::vec3& centre, float radius);
    // The object-space box a dynamic geometry's vertices stay within, when
    // the caller knows it; otherwise the box it was built with, grown by a
    // quarter of its size each way, is what the grid places it by.
    void setBounds(Geometry geometry, const glm::vec3& lo, const glm::vec3& hi);
    // What sw_rays.glsl binds (SW_NODES ... SW_GRID), for slot `slot`.
    struct SoftwareBuffers {
        VkBuffer nodes = VK_NULL_HANDLE, tris = VK_NULL_HANDLE, dynNodes = VK_NULL_HANDLE, dynPrims = VK_NULL_HANDLE;
        VkBuffer instances = VK_NULL_HANDLE, grid = VK_NULL_HANDLE;
    };
    // The buffers for the software tracer.
    SoftwareBuffers softwareBuffers(uint32_t slot) const;

private:
    struct Structure {
        std::unique_ptr<Buffer> buffer;
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        // addTriangles with normals: positions and normals interleaved (24 bytes), kept for shading hits.
        std::unique_ptr<Buffer> vertexData, indexData;
        // Dynamic geometry only: how it was built, to update it the same way.
        std::unique_ptr<Buffer> scratch;
        uint32_t stride = 0, vertexCount = 0, indexCount = 0;
        VkDeviceAddress indices = 0;
        bool dynamic = false;          // addDynamic: refitted; addTriangles: built once for fast tracing
        std::unique_ptr<Buffer> input, inputIndices; // addTriangles without normals: its positions and indices, until built
        uint64_t refitFrame = 0;
        bool built = false; // its first build is recorded (addDynamic builds with the next build())
    };
    // This frame's bottom-level work, recorded together in build().
    struct Pending {
        Geometry geometry;
        VkDeviceAddress vertices;
        bool update; // false: its first build
    };
    struct Top {
        std::unique_ptr<Buffer> instances, scratch, buffer;
        VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
        uint32_t capacity = 0;
    };
    Structure makeStructure(VkAccelerationStructureTypeKHR type, VkDeviceSize size);
    void destroy(Structure& s);
    void growTop(Top& top, uint32_t count);

    VulkanDevice& m_device;
    std::unique_ptr<SoftwareRayScene> m_software; // software mode: everything goes there
    uint64_t m_id = 0;
    VkDeviceSize m_scratchAlign = 1;
    std::vector<Structure> m_geometries;
    std::vector<VkDeviceAddress> m_geometryAddress;
    std::vector<VkAccelerationStructureInstanceKHR> m_instances;
    uint64_t m_frame = 1;           // counts build() calls
    std::vector<Pending> m_pending;
    // Removed geometry, kept until the frames that may trace it are done (the build() count it went at).
    std::vector<std::pair<uint64_t, Structure>> m_retired;
    std::vector<std::pair<uint64_t, std::unique_ptr<Buffer>>> m_retiredBuffers;
    void retire(std::unique_ptr<Buffer> buffer);
    void recordPending(VkCommandBuffer cmd);
    Top m_top[kSlots];
};

// Builds a small scene (two boxes, a floor, and a triangle refitted after it
// moved), traces rays through it on the GPU (a compute shader with ray
// queries) and compares the hits with the expected ones: the check that ray
// tracing works on this device and driver. Runs when the
// game starts with KKE_RAY_SELFTEST=1. False (and why, in `report`) on a
// mismatch or without ray query.
bool rayQuerySelfTest(VulkanDevice& device, std::string* report);
// The same scene in a software RayScene (ENG-F86), points checked for the
// sun's shadow with engine/shaders/sw_rays.glsl against every triangle on the
// CPU. Runs with KKE_RAY_SELFTEST=1 wherever buffer device addresses are
// (with or without ray query).
bool softwareRaySelfTest(VulkanDevice& device, std::string* report);

} // namespace kke
