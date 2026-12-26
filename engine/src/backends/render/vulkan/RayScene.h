#pragma once

#include "Buffer.h"

#include "khy/RayMaterial.h"
#include "khy/TopLevelSplit.h"
#include "khy/rhi/CommandList.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <cstdint>
#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

class VulkanDevice;


class SoftwareRayScene;

// What inline ray queries trace against (ENG-F02, VK_KHR_ray_query): triangle
// geometry as bottom-level acceleration structures, built once, and each
// frame's instances of them in a top-level structure. The engine has no
// scene graph, so whoever draws adds what rays should see: full meshes
// (classic ray tracing) or simple stand-ins for them (KHY ray tracing).
//
// Software (ENG-F86, VulkanDevice::softwareRays): the same calls build
// BVHs on the CPU instead (khy/SoftwareBvh.h), and skinned geometry is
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
    // Says the GPU is done with this scene (frames that could use it have finished): the destructor then skips its stop of the GPU.
    void gpuIsDone() { m_gpuDone = true; }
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
    // skinning, are finished). `cmd` is not used. With `otherIndices` the index buffer holds
    // other corner numbers than at the last build: built again in place, as an update may only
    // move corners.
    void refit(VkCommandBuffer cmd, Geometry geometry, VkDeviceAddress vertices, bool otherIndices = false);
    void refit(rhi::CommandList& list, Geometry geometry, uint64_t vertices, bool otherIndices = false);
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
    // Only this frame's new and moved geometry (the bottom levels), so a GPU zone can time them apart from the
    // top level (task 126); build() then has none left to do. The software scene does it all in build().
    void buildBottomLevels(VkCommandBuffer cmd);
    VkAccelerationStructureKHR topLevel(uint32_t slot) const { return m_top[slot % kSlots].handle; }

    // Task 126: the top level in two parts (khy/TopLevelSplit.h). Instances unchanged for a while go into a still
    // part that is built again only when it changes; the rest into the moving part build() makes every frame. Each
    // frame, after the instances are added: split() sorts them and puts `materials` (the custom indices' table) in
    // the order both parts' custom indices now use, the still part's first; buildStill() builds the still part when
    // it changed (or this slot's copy is older), then build() the moving part. Without split() every instance is
    // in the moving part and the still part is empty. Shaders trace both: topLevels(slot) (still, moving).
    // KHY_RAY_SPLIT=0: no split (the old single top level); KHY_RAY_SPLIT_SETTLE=<frames> how long an instance
    // stays unchanged before it is still (default 30); KHY_RAY_SPLIT_REFIT=1: a still instance that goes leaves a
    // hidden hole and the still part is refitted instead of built again (126c, off by default).
    void split(std::vector<RayMaterial>& materials);
    void buildStill(VkCommandBuffer cmd, uint32_t slot);
    std::array<VkAccelerationStructureKHR, 2> topLevels(uint32_t slot) const {
        return { m_still[slot % kSlots].handle, m_top[slot % kSlots].handle };
    }
    // The first part a ray needs to trace: 1 while the still part is empty (a scene where nothing stays put then pays
    // for one query, as before the split), else 0. The passes hand it to the shaders in Rays.sunColor.w.
    float firstPart() const { return m_stillInstances.empty() ? 1.0f : 0.0f; }
    // This frame's split, for the log and the profiler.
    struct SplitCounts {
        uint32_t still = 0, moving = 0;
        bool stillBuilt = false;     // buildStill() built this slot's still part this frame
        bool stillRefitted = false;  // buildStill() refitted it instead (126c: holes hidden, positions kept)
    };
    SplitCounts splitCounts() const { return m_splitCounts; }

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
    bool m_gpuDone = false; // gpuIsDone()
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
        uint32_t built = 0;      // instances it was last built or refitted with (a refit needs the same count)
        bool updatable = false;  // made with ALLOW_UPDATE (the still part: 126c refits it)
    };
    Structure makeStructure(VkAccelerationStructureTypeKHR type, VkDeviceSize size);
    void destroy(Structure& s);
    void growTop(Top& top, uint32_t count);
    void buildTop(VkCommandBuffer cmd, Top& top, const std::vector<VkAccelerationStructureInstanceKHR>& instances, bool updatable = false,
                  bool refit = false);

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
    // Task 126: the still part, its instances (custom index = position) and each slot's copy of it.
    TopLevelSplit m_splitter;
    bool m_splitOn = true;
    bool m_splitThisFrame = false; // split() since the last clear()
    std::vector<VkAccelerationStructureInstanceKHR> m_stillInstances;
    std::vector<RayMaterial> m_stillMaterials; // by position: the same every frame until the still part is rebuilt
    std::vector<uint32_t> m_stillHoles;         // positions hidden since it was last built (126c)
    // Last frame's instances as keyed (custom index 0, then the material's bytes) and their keys, by list place:
    // an instance whose bytes match the one at its place last frame keeps its key without hashing or copying.
    struct Keyed {
        VkAccelerationStructureInstanceKHR instance;
        RayMaterial material;
    };
    std::vector<Keyed> m_keyed;
    std::vector<uint64_t> m_keys;
    size_t m_keyedCount = 0; // rows of m_keyed (and m_keys) that hold last frame's instances
    uint64_t m_stillVersion = 1;
    Top m_still[kSlots];
    uint64_t m_stillBuiltVersion[kSlots] = {};
    uint64_t m_stillLayout = 1;                  // bumped when the still part's positions change (built again)
    uint64_t m_stillBuiltLayout[kSlots] = {};
    SplitCounts m_splitCounts;
};

// Builds a small scene (two boxes, a floor, and a triangle refitted after it
// moved), traces rays through it on the GPU (a compute shader with ray
// queries) and compares the hits with the expected ones: the check that ray
// tracing works on this device and driver. Runs when the
// game starts with KHY_RAY_SELFTEST=1. False (and why, in `report`) on a
// mismatch or without ray query.
bool rayQuerySelfTest(VulkanDevice& device, std::string* report);
// The same scene in a software RayScene (ENG-F86), points checked for the
// sun's shadow with engine/shaders/sw_rays.glsl against every triangle on the
// CPU. Runs with KHY_RAY_SELFTEST=1 wherever buffer device addresses are
// (with or without ray query).
bool softwareRaySelfTest(VulkanDevice& device, std::string* report);

} // namespace khy
