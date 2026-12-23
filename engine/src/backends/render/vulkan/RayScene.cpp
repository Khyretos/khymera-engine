#include "RayScene.h"
#include "VulkanCommandList.h"
#include "QueueWait.h"

#include "SoftwareRayScene.h"
#include "SubmitNow.h"
#include "khy/Parse.h"
#include "khy/DevTools.h"
#include "khy/Hash.h"
#include "khy/Profiler.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

namespace khy {

namespace {

constexpr VkBufferUsageFlags kInput =
    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;


VkDeviceSize alignUp(VkDeviceSize v, VkDeviceSize a) { return (v + a - 1) / a * a; }

} // namespace

RayScene::RayScene(VulkanDevice& device, Mode mode) : m_device(device) {
    static std::atomic<uint64_t> s_ids{ 0 };
    m_id = ++s_ids;
    if (mode == Mode::Software || (mode == Mode::Auto && device.softwareRays())) {
        if (!device.bufferAddresses()) throw std::runtime_error("a software RayScene needs buffer device addresses (VulkanDevice::bufferAddresses)");
        m_software = std::make_unique<SoftwareRayScene>(device);
        return;
    }
    if (!device.rayQuery()) throw std::runtime_error("RayScene needs a device with ray query (VulkanDevice::rayQuery)");
    VkPhysicalDeviceAccelerationStructurePropertiesKHR as{};
    as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;
    VkPhysicalDeviceProperties2 props{};
    props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props.pNext = &as;
    vkGetPhysicalDeviceProperties2(device.physicalDevice(), &props);
    m_scratchAlign = std::max<VkDeviceSize>(1, as.minAccelerationStructureScratchOffsetAlignment);
    if (const char* v = dev::env("KHY_RAY_SPLIT"); v && *v) m_splitOn = std::string(v) != "0";
    if (const char* v = dev::env("KHY_RAY_SPLIT_SETTLE"); v && *v) m_splitter.settleFrames = static_cast<uint32_t>(std::max(0, khy::toInt(v)));
    // 126c holes stay off until the PC numbers say so: on lavapipe the town's still part was rebuilt 0 times instead
    // of 23 in 100 frames, but the people left in the moving part made the frame ~6% slower on average.
    const char* refit = dev::env("KHY_RAY_SPLIT_REFIT");
    m_splitter.holes = refit && *refit && std::string(refit) != "0";
}

RayScene::~RayScene() {
    KHY_PROFILE_SCOPE("ray scene: GPU wait");
    if (!m_gpuDone) waitDeviceIdle(m_device.device());
    for (Structure& s : m_geometries) destroy(s);
    for (auto& [frame, s] : m_retired) destroy(s);
    for (Top& t : m_top)
        if (t.handle) vkDestroyAccelerationStructureKHR(m_device.device(), t.handle, nullptr);
    for (Top& t : m_still)
        if (t.handle) vkDestroyAccelerationStructureKHR(m_device.device(), t.handle, nullptr);
}

RayScene::Structure RayScene::makeStructure(VkAccelerationStructureTypeKHR type, VkDeviceSize size) {
    Structure s;
    s.buffer = std::make_unique<Buffer>(m_device, size,
                                        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                        BufferMemory::Device);
    VkAccelerationStructureCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    ci.buffer = s.buffer->handle();
    ci.size = size;
    ci.type = type;
    VK_CHECK(vkCreateAccelerationStructureKHR(m_device.device(), &ci, nullptr, &s.handle));
    return s;
}

void RayScene::destroy(Structure& s) {
    if (s.handle) vkDestroyAccelerationStructureKHR(m_device.device(), s.handle, nullptr);
    s.handle = VK_NULL_HANDLE;
    s.buffer.reset();
}

RayScene::Geometry RayScene::addTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices,
                                          const std::vector<glm::vec3>* normals) {
    if (positions.empty() || indices.size() < 3) throw std::runtime_error("RayScene::addTriangles: no triangles");
    KHY_PROFILE_SCOPE("ray scene: new geometry");
    if (m_software) return m_software->addTriangles(positions, indices); // shadows only: no normals kept
    const bool shaded = normals && normals->size() == positions.size();
    std::vector<glm::vec3> data; // positions, or position + normal per vertex
    if (shaded) {
        data.reserve(positions.size() * 2);
        for (size_t i = 0; i < positions.size(); ++i) {
            data.push_back(positions[i]);
            data.push_back((*normals)[i]);
        }
    }
    const uint32_t stride = shaded ? 2 * sizeof(glm::vec3) : sizeof(glm::vec3);
    VkBufferUsageFlags usage = kInput;
    if (shaded) usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    // Host-visible, written now (no copy to wait for); the build reads them in the next build().
    const VkDeviceSize vertexBytes = shaded ? data.size() * sizeof(glm::vec3) : positions.size() * sizeof(glm::vec3);
    auto vertices = std::make_unique<Buffer>(m_device, vertexBytes, usage, BufferMemory::Upload);
    vertices->upload(shaded ? static_cast<const void*>(data.data()) : static_cast<const void*>(positions.data()), vertexBytes);
    auto index = std::make_unique<Buffer>(m_device, indices.size() * sizeof(uint32_t), usage, BufferMemory::Upload);
    index->upload(indices.data(), indices.size() * sizeof(uint32_t));

    VkAccelerationStructureGeometryKHR g{};
    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    g.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    g.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    g.geometry.triangles.vertexStride = stride;
    g.geometry.triangles.maxVertex = static_cast<uint32_t>(positions.size() - 1);
    g.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
    VkAccelerationStructureBuildGeometryInfoKHR build{};
    build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.geometryCount = 1;
    build.pGeometries = &g;
    const uint32_t triangles = static_cast<uint32_t>(indices.size() / 3);
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(m_device.device(), VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &triangles, &sizes);

    Structure s = makeStructure(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sizes.accelerationStructureSize);
    s.scratch = std::make_unique<Buffer>(m_device, sizes.buildScratchSize + m_scratchAlign,
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, BufferMemory::Device);
    s.stride = stride;
    s.vertexCount = static_cast<uint32_t>(positions.size());
    s.indexCount = static_cast<uint32_t>(indices.size());
    s.indices = index->deviceAddress();
    s.refitFrame = m_frame;
    m_pending.push_back({ static_cast<Geometry>(m_geometries.size()), vertices->deviceAddress(), false });
    if (shaded) {
        // Kept: hits read their normals.
        s.vertexData = std::move(vertices);
        s.indexData = std::move(index);
    } else {
        // Kept until the build has run (then retired with the scratch).
        s.input = std::move(vertices);
        s.inputIndices = std::move(index);
    }
    VkAccelerationStructureDeviceAddressInfoKHR ai{};
    ai.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    ai.accelerationStructure = s.handle;
    m_geometryAddress.push_back(vkGetAccelerationStructureDeviceAddressKHR(m_device.device(), &ai));
    m_geometries.push_back(std::move(s));
    return static_cast<Geometry>(m_geometries.size() - 1);
}

RayMaterial RayScene::material(Geometry geometry, const glm::vec4& color) const {
    RayMaterial m;
    m.color = color;
    if (geometry < m_geometries.size() && m_geometries[geometry].vertexData) {
        const Structure& s = m_geometries[geometry];
        m.vertices = s.vertexData->deviceAddress();
        m.indices = s.indexData->deviceAddress();
        m.stride = s.stride;
        m.normalOffset = sizeof(glm::vec3);
    }
    return m;
}

RayScene::Geometry RayScene::addBox(const glm::vec3& h) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z));
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                        2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    return addTriangles(p, idx);
}

namespace {

VkAccelerationStructureGeometryKHR dynamicGeometry(VkDeviceAddress vertices, uint32_t stride, uint32_t vertexCount, VkDeviceAddress indices) {
    VkAccelerationStructureGeometryKHR g{};
    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR;
    g.flags = VK_GEOMETRY_OPAQUE_BIT_KHR;
    g.geometry.triangles.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR;
    g.geometry.triangles.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT;
    g.geometry.triangles.vertexData.deviceAddress = vertices;
    g.geometry.triangles.vertexStride = stride;
    g.geometry.triangles.maxVertex = vertexCount > 0 ? vertexCount - 1 : 0;
    g.geometry.triangles.indexType = VK_INDEX_TYPE_UINT32;
    g.geometry.triangles.indexData.deviceAddress = indices;
    return g;
}

} // namespace

RayScene::Geometry RayScene::addDynamic(VkDeviceAddress vertices, uint32_t stride, uint32_t vertexCount, VkDeviceAddress indices,
                                        uint32_t indexCount, const std::vector<glm::vec3>* positions, const std::vector<uint32_t>* cpuIndices) {
    KHY_PROFILE_SCOPE("ray scene: new geometry");
    if (m_software) return m_software->addDynamic(vertices, stride, vertexCount, indices, indexCount, positions, cpuIndices);
    VkAccelerationStructureGeometryKHR g = dynamicGeometry(vertices, stride, vertexCount, indices);
    VkAccelerationStructureBuildGeometryInfoKHR build{};
    build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.geometryCount = 1;
    build.pGeometries = &g;
    const uint32_t triangles = indexCount / 3;
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(m_device.device(), VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &triangles, &sizes);
    Structure s = makeStructure(VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR, sizes.accelerationStructureSize);
    // One scratch big enough to build it and, later, to update it.
    s.scratch = std::make_unique<Buffer>(m_device, std::max(sizes.buildScratchSize, sizes.updateScratchSize) + m_scratchAlign,
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, BufferMemory::Device);
    s.dynamic = true;
    s.stride = stride;
    s.vertexCount = vertexCount;
    s.indexCount = indexCount;
    s.indices = indices;
    s.refitFrame = m_frame; // built this frame from the vertices as they are
    m_pending.push_back({ static_cast<Geometry>(m_geometries.size()), vertices, false });
    VkAccelerationStructureDeviceAddressInfoKHR ai{};
    ai.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR;
    ai.accelerationStructure = s.handle;
    m_geometryAddress.push_back(vkGetAccelerationStructureDeviceAddressKHR(m_device.device(), &ai));
    m_geometries.push_back(std::move(s));
    return static_cast<Geometry>(m_geometries.size() - 1);
}

void RayScene::refit(VkCommandBuffer, Geometry geometry, VkDeviceAddress vertices, bool otherIndices) {
    if (m_software) return m_software->refit(geometry, vertices); // recorded in build(), every refit of the frame together
    if (geometry >= m_geometries.size()) return;
    Structure& s = m_geometries[geometry];
    if (!s.handle || !s.dynamic || !s.scratch) return;
    if (s.refitFrame == m_frame) {
        // Already in this frame's batch (its first build, or a refit): from these vertices.
        for (Pending& p : m_pending)
            if (p.geometry == geometry) {
                p.vertices = vertices;
                p.update = p.update && !otherIndices;
            }
        return;
    }
    s.refitFrame = m_frame;
    m_pending.push_back({ geometry, vertices, s.built && !otherIndices });
}

void RayScene::retire(std::unique_ptr<Buffer> buffer) {
    if (buffer) m_retiredBuffers.emplace_back(m_frame, std::move(buffer));
}

void RayScene::recordPending(VkCommandBuffer cmd) {
    if (m_pending.empty()) return;
    // GPU skinning (and uploads) wrote the vertices earlier this frame, and the frame before may still trace what is updated
    // in place here: shadow and reflection rays in compute shaders, glass in its fragment shader. Its own build of the same
    // structure, with the same scratch memory, comes first too.
    VkMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT |
                      VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    vkCmdPipelineBarrier(cmd,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_HOST_BIT |
                             VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                         VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, 0, 1, &b, 0, nullptr, 0, nullptr);
    // Every new and moved geometry in one call: the driver builds them side by side.
    const size_t n = m_pending.size();
    std::vector<VkAccelerationStructureGeometryKHR> geometries(n);
    std::vector<VkAccelerationStructureBuildGeometryInfoKHR> infos(n);
    std::vector<VkAccelerationStructureBuildRangeInfoKHR> ranges(n);
    std::vector<const VkAccelerationStructureBuildRangeInfoKHR*> rangePointers(n);
    for (size_t i = 0; i < n; ++i) {
        Structure& s = m_geometries[m_pending[i].geometry];
        geometries[i] = dynamicGeometry(m_pending[i].vertices, s.stride, s.vertexCount, s.indices);
        VkAccelerationStructureBuildGeometryInfoKHR& build = infos[i];
        build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
        build.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
        build.flags = s.dynamic ? VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR | VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR
                                : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;
        build.mode = m_pending[i].update ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
        build.srcAccelerationStructure = m_pending[i].update ? s.handle : VK_NULL_HANDLE;
        build.dstAccelerationStructure = s.handle;
        build.geometryCount = 1;
        build.pGeometries = &geometries[i];
        build.scratchData.deviceAddress = alignUp(s.scratch->deviceAddress(), m_scratchAlign);
        ranges[i] = { s.indexCount / 3, 0, 0, 0 };
        rangePointers[i] = &ranges[i];
        s.built = true;
    }
    vkCmdBuildAccelerationStructuresKHR(cmd, static_cast<uint32_t>(n), infos.data(), rangePointers.data());
    for (const Pending& p : m_pending) {
        // A static geometry needs its scratch and (without normals) its input only for this build.
        Structure& s = m_geometries[p.geometry];
        if (s.dynamic) continue;
        retire(std::move(s.scratch));
        retire(std::move(s.input));
        retire(std::move(s.inputIndices));
    }
    m_pending.clear();
    // Built before the top level reads them.
    VkMemoryBarrier rb{};
    rb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    rb.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    rb.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR, 0, 1,
                         &rb, 0, nullptr, 0, nullptr);
}

void RayScene::remove(Geometry geometry) {
    if (m_software) return m_software->remove(geometry);
    if (geometry >= m_geometries.size() || !m_geometries[geometry].handle) return;
    // A frame in flight may still trace it: it goes when they are done (build()).
    m_pending.erase(std::remove_if(m_pending.begin(), m_pending.end(), [geometry](const Pending& p) { return p.geometry == geometry; }),
                    m_pending.end());
    m_retired.emplace_back(m_frame, std::move(m_geometries[geometry]));
    m_geometries[geometry] = Structure{};
}

size_t RayScene::geometryCount() const { return m_software ? m_software->geometryCount() : m_geometries.size(); }

void RayScene::clear() {
    if (m_software) m_software->clear();
    m_instances.clear();
    m_splitThisFrame = false;
}

size_t RayScene::instanceCount() const { return m_software ? m_software->instanceCount() : m_instances.size(); }

void RayScene::setSunGrid(const glm::vec3& towardsSun, const glm::vec3& centre, float radius) {
    if (m_software) m_software->setSunGrid(towardsSun, centre, radius);
}

void RayScene::setBounds(Geometry geometry, const glm::vec3& lo, const glm::vec3& hi) {
    if (m_software) m_software->setBounds(geometry, lo, hi);
}

RayScene::SoftwareBuffers RayScene::softwareBuffers(uint32_t slot) const { return m_software ? m_software->buffers(slot) : SoftwareBuffers{}; }

void RayScene::add(Geometry geometry, const glm::mat4& t, uint32_t custom, uint8_t mask) {
    if (m_software) return m_software->add(geometry, t); // no materials: shadows only
    if (geometry >= m_geometries.size() || !m_geometries[geometry].handle) return;
    VkAccelerationStructureInstanceKHR inst{};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) inst.transform.matrix[r][c] = t[c][r]; // row-major 3x4
    inst.instanceCustomIndex = custom & 0xffffffu;
    inst.mask = mask;
    inst.instanceShaderBindingTableRecordOffset = 0;
    inst.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR;
    inst.accelerationStructureReference = m_geometryAddress[geometry];
    m_instances.push_back(inst);
}

void RayScene::growTop(Top& top, uint32_t count) {
    // Sized for at least `count` instances, doubling. Frames in flight may still trace the old one: it goes once they are done.
    if (top.handle) {
        Structure old;
        old.handle = top.handle;
        old.buffer = std::move(top.buffer);
        m_retired.emplace_back(m_frame, std::move(old));
        retire(std::move(top.instances));
        retire(std::move(top.scratch));
        top.handle = VK_NULL_HANDLE;
    }
    top.capacity = std::max<uint32_t>(64, std::max(count, top.capacity * 2));
    top.instances = std::make_unique<Buffer>(m_device, top.capacity * sizeof(VkAccelerationStructureInstanceKHR), kInput,
                                             BufferMemory::Upload);
    VkAccelerationStructureGeometryKHR g{};
    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    VkAccelerationStructureBuildGeometryInfoKHR build{};
    build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR |
                  (top.updatable ? VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR : 0);
    build.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.geometryCount = 1;
    build.pGeometries = &g;
    VkAccelerationStructureBuildSizesInfoKHR sizes{};
    sizes.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR;
    vkGetAccelerationStructureBuildSizesKHR(m_device.device(), VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &build, &top.capacity, &sizes);
    top.buffer = std::make_unique<Buffer>(m_device, sizes.accelerationStructureSize,
                                          VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                          BufferMemory::Device);
    VkAccelerationStructureCreateInfoKHR ci{};
    ci.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR;
    ci.buffer = top.buffer->handle();
    ci.size = sizes.accelerationStructureSize;
    ci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    VK_CHECK(vkCreateAccelerationStructureKHR(m_device.device(), &ci, nullptr, &top.handle));
    top.built = 0;
    top.scratch = std::make_unique<Buffer>(m_device, std::max(sizes.buildScratchSize, sizes.updateScratchSize) + m_scratchAlign,
                                           VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                                           BufferMemory::Device);
}

void RayScene::buildBottomLevels(VkCommandBuffer cmd) {
    if (!m_software) recordPending(cmd);
}

namespace {
const RayMaterial kNoMaterial{};
} // namespace

void RayScene::split(std::vector<RayMaterial>& materials) {
    if (m_software) return;
    m_splitThisFrame = true;
    m_splitCounts = { 0, static_cast<uint32_t>(m_instances.size()), false };
    if (!m_splitOn) {
        if (!m_stillInstances.empty() || m_splitter.stillCount() > 0) { // switched off: nothing stays in the still part
            m_stillInstances.clear();
            m_stillMaterials.clear();
            m_splitter.reset();
            ++m_stillVersion;
            ++m_stillLayout;
            m_stillHoles.clear();
        }
        return;
    }
    // Each instance's key: what it is, where and how it looks (its material's bytes, not its index: that moves).
    // Most instances are the same bytes at the same place in the list as last frame: those keep last frame's key.
    const size_t n = m_instances.size();
    m_keyed.resize(n); // last frame's rows stay where they are: one that matches is not written again
    m_keys.resize(n);
    for (size_t i = 0; i < n; ++i) {
        VkAccelerationStructureInstanceKHR inst = m_instances[i];
        const uint32_t custom = inst.instanceCustomIndex;
        inst.instanceCustomIndex = 0;
        const RayMaterial& material = custom < materials.size() ? materials[custom] : kNoMaterial;
        Keyed& k = m_keyed[i];
        if (i < m_keyedCount && std::memcmp(&k.instance, &inst, sizeof inst) == 0 && std::memcmp(&k.material, &material, sizeof material) == 0)
            continue; // the same bytes at the same place: last frame's key
        k.instance = inst;
        k.material = material;
        m_keys[i] = hash64(&k.material, sizeof(RayMaterial), hash64(&k.instance, sizeof k.instance));
    }
    m_keyedCount = n;
    const TopLevelSplit::Result& r = m_splitter.sort(m_keys);
    // The table both parts index: the still part's materials by position, then the moving part's.
    if (r.stillChanged) {
        m_stillInstances.resize(r.still.size());
        m_stillMaterials.resize(r.still.size());
        for (uint32_t p = 0; p < r.still.size(); ++p) {
            m_stillInstances[p] = m_instances[r.still[p]];
            m_stillInstances[p].instanceCustomIndex = p;
            m_stillMaterials[p] = m_keyed[r.still[p]].material;
        }
        ++m_stillVersion;
        ++m_stillLayout; // a new set of positions: each slot's copy is built, not refitted
        m_stillHoles.clear();
    } else if (!r.hidden.empty()) {
        // 126c: still instances that went leave holes: the rest stay in place and the part is refitted. A hole is
        // shrunk to a millionth of its size where it stood: never hit, and the refit's bounds don't grow. (Mask 0
        // would be the usual way, and the Vulkan spec allows it in an update, but lavapipe crashed in its ray
        // traversal with mask-0 instances in the crowd town.) It must not point at the bottom level of the instance
        // that went, which may be freed once the frames in flight are done: every hole points at one in use.
        for (uint32_t p : r.hidden) {
            VkTransformMatrixKHR& m = m_stillInstances[p].transform;
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 3; ++col) m.matrix[row][col] *= 1e-6f;
        }
        m_stillHoles.insert(m_stillHoles.end(), r.hidden.begin(), r.hidden.end());
        uint64_t alive = 0;
        for (uint32_t i : r.still)
            if (i != TopLevelSplit::kNone) {
                alive = m_instances[i].accelerationStructureReference;
                break;
            }
        for (uint32_t p : m_stillHoles) m_stillInstances[p].accelerationStructureReference = alive;
        ++m_stillVersion;
    }
    std::vector<RayMaterial> ordered;
    ordered.reserve(r.still.size() + r.moving.size());
    ordered.insert(ordered.end(), m_stillMaterials.begin(), m_stillMaterials.end()); // a still position's key holds its material's bytes: the same as when built
    std::vector<VkAccelerationStructureInstanceKHR> moving;
    moving.reserve(r.moving.size());
    for (uint32_t i : r.moving) {
        ordered.push_back(m_keyed[i].material);
        moving.push_back(m_instances[i]);
        moving.back().instanceCustomIndex = static_cast<uint32_t>(ordered.size() - 1);
    }
    m_instances.swap(moving);
    materials.swap(ordered);
    m_splitCounts = { static_cast<uint32_t>(r.still.size()), static_cast<uint32_t>(m_instances.size()), false };
}

void RayScene::buildStill(VkCommandBuffer cmd, uint32_t slot) {
    if (m_software) return;
    const uint32_t s = slot % kSlots;
    if (m_still[s].handle && m_stillBuiltVersion[s] == m_stillVersion) return;
    // The same positions as this slot's copy (only holes hidden since): refitted from it, else built.
    const bool refit = m_still[s].handle && m_stillBuiltLayout[s] == m_stillLayout && m_still[s].built == m_stillInstances.size();
    buildTop(cmd, m_still[s], m_stillInstances, true, refit);
    m_stillBuiltVersion[s] = m_stillVersion;
    m_stillBuiltLayout[s] = m_stillLayout;
    (refit ? m_splitCounts.stillRefitted : m_splitCounts.stillBuilt) = true;
}

void RayScene::build(VkCommandBuffer cmd, uint32_t slot) {
    if (m_software) return m_software->build(cmd, slot);
    recordPending(cmd);
    // Removed geometry the frames still in flight could trace: gone once they are done.
    std::erase_if(m_retired, [this](std::pair<uint64_t, Structure>& r) {
        if (r.first + kSlots + 1 > m_frame) return false;
        destroy(r.second);
        return true;
    });
    std::erase_if(m_retiredBuffers, [this](const std::pair<uint64_t, std::unique_ptr<Buffer>>& r) { return r.first + kSlots + 1 <= m_frame; });
    ++m_frame;
    // Without split() this frame every instance is in m_instances, indexing the materials as given: the still part
    // then must be empty, or its instances would be there twice with indices from another frame's table.
    if (!m_splitThisFrame && !m_stillInstances.empty()) {
        m_stillInstances.clear();
        m_stillMaterials.clear();
        m_splitter.reset();
        ++m_stillVersion;
        ++m_stillLayout;
        m_stillHoles.clear();
    }
    buildStill(cmd, slot); // (done already when the caller timed it apart)
    buildTop(cmd, m_top[slot % kSlots], m_instances);

    // Built (this part and the still part before it) before any ray query reads them.
    VkMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    b.srcAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_WRITE_BIT_KHR;
    b.dstAccessMask = VK_ACCESS_ACCELERATION_STRUCTURE_READ_BIT_KHR;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
}

void RayScene::buildTop(VkCommandBuffer cmd, Top& top, const std::vector<VkAccelerationStructureInstanceKHR>& instances, bool updatable,
                        bool refit) {
    const uint32_t count = static_cast<uint32_t>(instances.size());
    if (!top.handle || count > top.capacity || updatable != top.updatable) {
        top.updatable = updatable;
        growTop(top, count);
        refit = false;
    }
    if (count > 0) top.instances->upload(instances.data(), count * sizeof(VkAccelerationStructureInstanceKHR));

    VkAccelerationStructureGeometryKHR g{};
    g.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR;
    g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
    g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR;
    g.geometry.instances.data.deviceAddress = top.instances->deviceAddress();
    VkAccelerationStructureBuildGeometryInfoKHR build{};
    build.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR;
    build.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    build.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR |
                  (top.updatable ? VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR : 0);
    build.mode = refit ? VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR : VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR;
    build.srcAccelerationStructure = refit ? top.handle : VK_NULL_HANDLE;
    build.dstAccelerationStructure = top.handle;
    build.geometryCount = 1;
    build.pGeometries = &g;
    build.scratchData.deviceAddress = alignUp(top.scratch->deviceAddress(), m_scratchAlign);
    VkAccelerationStructureBuildRangeInfoKHR range{ count, 0, 0, 0 };
    const VkAccelerationStructureBuildRangeInfoKHR* ranges = &range;
    vkCmdBuildAccelerationStructuresKHR(cmd, 1, &build, &ranges);
    top.built = count;
}

} // namespace khy

namespace khy {
void RayScene::refit(rhi::CommandList& list, Geometry geometry, uint64_t vertices, bool otherIndices) {
    refit(rhi::VulkanCommandList::vk(list), geometry, VkDeviceAddress(vertices), otherIndices);
}
} // namespace khy
