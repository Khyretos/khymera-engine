#include "khy/rhi/GraphicsPipeline.h"
#include "VulkanGpuDevice.h"
#include "PipelineCache.h"
#include "QueueWait.h"
#include "UploadQueue.h"

#include "khy/Texture.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace khy::rhi {

VkBufferUsageFlags VulkanGpuDevice::usageFlags(uint32_t usage) {
    VkBufferUsageFlags flags = 0;
    if (usage & kVertexBuffer) flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (usage & kIndexBuffer) flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    // Geometry can be copied on the GPU (ModelModule gathers the GPU-culled meshes into one buffer).
    if (usage & (kVertexBuffer | kIndexBuffer)) flags |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (usage & kUniformBuffer) flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    if (usage & kStorageBuffer) flags |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (usage & kIndirectBuffer) flags |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    if (usage & kCopySource) flags |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (usage & kCopyTarget) flags |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    return flags;
}

VulkanBuffer::~VulkanBuffer() {
    if (!m_buffer.handle()) return; // moved out
    VulkanDevice& device = m_buffer.device();
    device.retire(std::make_unique<khy::Buffer>(std::move(m_buffer)));
}

std::unique_ptr<Buffer> VulkanGpuDevice::createBuffer(const BufferDesc& desc, const void* initial, VkBufferUsageFlags extra) {
    VkBufferUsageFlags flags = usageFlags(desc.usage) | extra;
    // Ray geometry (kRayInput): read by address, and built into acceleration structures with ray query.
    const bool address = (desc.usage & kRayInput) && m_device.bufferAddresses();
    if (address) flags |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    if ((desc.usage & kRayInput) && m_device.rayQuery()) flags |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    std::unique_ptr<VulkanBuffer> made;
    if (desc.memory == Memory::Device && initial) {
        made = std::make_unique<VulkanBuffer>(khy::Buffer::createDeviceLocal(m_device, initial, desc.size, flags), desc.size);
    } else {
        khy::Buffer buffer(m_device, desc.size, flags,
                           desc.memory == Memory::Upload     ? BufferMemory::Upload
                           : desc.memory == Memory::Readback ? BufferMemory::Readback
                                                             : BufferMemory::Device);
        if (initial) buffer.upload(initial, desc.size);
        made = std::make_unique<VulkanBuffer>(std::move(buffer), desc.size);
    }
    if (address || (extra & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)) made->setAddress(made->vk().deviceAddress());
    return made;
}

namespace {

VkDescriptorType descriptorType(BindingType type) {
    switch (type) {
    case BindingType::UniformBuffer: return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case BindingType::StorageBuffer: return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    case BindingType::Texture: break;
    }
    return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
}

} // namespace

VulkanBindGroupLayout::VulkanBindGroupLayout(VkDevice device, std::span<const BindingLayout> bindings)
    : m_device(device), m_bindings(bindings.begin(), bindings.end()) {
    std::vector<VkDescriptorSetLayoutBinding> vk(bindings.size());
    for (size_t i = 0; i < bindings.size(); ++i)
        vk[i] = { bindings[i].binding, descriptorType(bindings[i].type), 1, VulkanCommandList::stagesOf(bindings[i].stages), nullptr };
    VkDescriptorSetLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = static_cast<uint32_t>(vk.size());
    info.pBindings = vk.data();
    VK_CHECK(vkCreateDescriptorSetLayout(m_device, &info, nullptr, &m_layout));
}

std::unique_ptr<VulkanBindGroupLayout> VulkanBindGroupLayout::borrowed(VkDescriptorSetLayout layout) {
    return std::unique_ptr<VulkanBindGroupLayout>(new VulkanBindGroupLayout(layout));
}

VulkanBindGroupLayout::VulkanBindGroupLayout(VkDescriptorSetLayout borrowed)
    : m_layout(borrowed), m_owned(false) {}

VulkanBindGroupLayout::~VulkanBindGroupLayout() {
    if (m_owned) vkDestroyDescriptorSetLayout(m_device, m_layout, nullptr);
}

BindingType VulkanBindGroupLayout::type(uint32_t binding) const {
    for (const BindingLayout& b : m_bindings)
        if (b.binding == binding) return b.type;
    return BindingType::Texture;
}

VulkanGpuDevice::~VulkanGpuDevice() {
    for (VkDescriptorPool pool : m_pools) vkDestroyDescriptorPool(m_device.device(), pool, nullptr);
}

std::unique_ptr<BindGroupLayout> VulkanGpuDevice::createBindGroupLayout(std::span<const BindingLayout> bindings) {
    return std::make_unique<VulkanBindGroupLayout>(m_device.device(), bindings);
}

BindGroup VulkanGpuDevice::createBindGroup(const BindGroupLayout& layout) {
    const auto vkLayout = VulkanBindGroupLayout::vk(layout);
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (attempt == 1 || m_pools.empty()) {
            // Room for 256 groups of a few bindings each; a full pool gets a successor, so no
            // module sizes a pool of its own (each did before R1d).
            constexpr uint32_t kSets = 256;
            const std::array<VkDescriptorPoolSize, 3> sizes{ { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kSets },
                                                               { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4 * kSets },
                                                               { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * kSets } } };
            VkDescriptorPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
            info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; // releaseBindGroup
            info.maxSets = kSets;
            info.poolSizeCount = static_cast<uint32_t>(sizes.size());
            info.pPoolSizes = sizes.data();
            VkDescriptorPool pool = VK_NULL_HANDLE;
            if (vkCreateDescriptorPool(m_device.device(), &info, nullptr, &pool) != VK_SUCCESS) return {};
            m_pools.push_back(pool);
        }
        VkDescriptorSetAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = m_pools.back();
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &vkLayout;
        VkDescriptorSet set = VK_NULL_HANDLE;
        if (vkAllocateDescriptorSets(m_device.device(), &alloc, &set) == VK_SUCCESS) {
            const BindGroup group = VulkanCommandList::group(set);
            m_poolOf[group.handle] = m_pools.back();
            return group;
        }
    }
    return {};
}

void VulkanGpuDevice::writeBindGroup(BindGroup group, const BindGroupLayout& layout, std::span<const BindingWrite> writes) {
    const auto& vkLayout = static_cast<const VulkanBindGroupLayout&>(layout);
    std::vector<VkDescriptorBufferInfo> buffers(writes.size());
    std::vector<VkDescriptorImageInfo> images(writes.size());
    std::vector<VkWriteDescriptorSet> vk(writes.size());
    for (size_t i = 0; i < writes.size(); ++i) {
        const BindingWrite& w = writes[i];
        const BindingType type = vkLayout.type(w.binding);
        vk[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        vk[i].dstSet = set(group);
        vk[i].dstBinding = w.binding;
        vk[i].descriptorCount = 1;
        vk[i].descriptorType = descriptorType(type);
        if (type == BindingType::Texture) {
            images[i] = { VulkanCommandList::fromHandle<VkSampler>(w.texture.sampler), VulkanCommandList::fromHandle<VkImageView>(w.texture.view),
                          w.texture.computeWritten ? VK_IMAGE_LAYOUT_GENERAL
                          : w.texture.depth        ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
                                                   : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            vk[i].pImageInfo = &images[i];
        } else {
            buffers[i] = { VulkanCommandList::fromHandle<VkBuffer>(w.buffer.handle), w.offset, w.range ? w.range : VK_WHOLE_SIZE };
            vk[i].pBufferInfo = &buffers[i];
        }
    }
    vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(vk.size()), vk.data(), 0, nullptr);
}

void VulkanGpuDevice::releaseBindGroup(BindGroup group) {
    auto it = m_poolOf.find(group.handle);
    if (it == m_poolOf.end()) return;
    // A frame in flight, or the one being recorded, may have it bound: it goes a few frames on, or with its pool.
    m_device.deferDestroy([alive = std::weak_ptr<bool>(m_poolsAlive), dev = m_device.device(), pool = it->second, vkSet = set(group)] {
        if (!alive.expired()) vkFreeDescriptorSets(dev, pool, 1, &vkSet);
    });
    m_poolOf.erase(it);
}

TextureRef VulkanGpuDevice::texture(const khy::Texture& texture) { return texture.ref(); }

std::unique_ptr<Texture> VulkanGpuDevice::createTexture(const TextureDesc& desc, const void* pixels) {
    return std::make_unique<VulkanTexture>(m_device, desc, pixels);
}

std::unique_ptr<Texture> VulkanGpuDevice::createTexture(const TextureDesc& desc, const void* pixels, CommandList& record,
                                                        std::unique_ptr<Buffer>& staging) {
    std::unique_ptr<khy::Buffer> vkStaging;
    auto texture = std::make_unique<VulkanTexture>(m_device, desc, pixels, VulkanCommandList::vk(record), vkStaging);
    staging.reset();
    if (vkStaging) {
        const uint64_t size = vkStaging->size();
        staging = std::make_unique<VulkanBuffer>(std::move(*vkStaging), size);
    }
    return texture;
}

bool VulkanGpuDevice::bc7Supported() const { return m_device.bc7Supported(); }
bool VulkanGpuDevice::astcSupported() const { return m_device.astcSupported(); }

namespace {

VkFormat formatOf(TextureFormat format) {
    switch (format) {
    case TextureFormat::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
    case TextureFormat::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case TextureFormat::BC7Srgb: return VK_FORMAT_BC7_SRGB_BLOCK;
    case TextureFormat::BC7: return VK_FORMAT_BC7_UNORM_BLOCK;
    case TextureFormat::ASTC4x4Srgb: return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
    case TextureFormat::ASTC4x4: return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
    case TextureFormat::ASTC6x6Srgb: return VK_FORMAT_ASTC_6x6_SRGB_BLOCK;
    case TextureFormat::ASTC6x6: return VK_FORMAT_ASTC_6x6_UNORM_BLOCK;
    case TextureFormat::RGBA8Srgb: break;
    }
    return VK_FORMAT_R8G8B8A8_SRGB;
}

// Bytes in one level: texels, or 16-byte blocks (4x4 for BC7 and ASTC 4x4, 6x6 for ASTC 6x6).
size_t levelBytes(TextureFormat format, uint32_t w, uint32_t h) {
    if (format == TextureFormat::BC7Srgb || format == TextureFormat::BC7 || format == TextureFormat::ASTC4x4Srgb || format == TextureFormat::ASTC4x4)
        return static_cast<size_t>((w + 3) / 4) * ((h + 3) / 4) * 16;
    if (format == TextureFormat::ASTC6x6Srgb || format == TextureFormat::ASTC6x6) return static_cast<size_t>((w + 5) / 6) * ((h + 5) / 6) * 16;
    return static_cast<size_t>(w) * h * (format == TextureFormat::RGBA16F ? 8 : 4);
}

} // namespace

size_t VulkanTexture::byteSize(const TextureDesc& desc) {
    size_t bytes = 0;
    for (uint32_t level = 0; level < desc.levels; ++level)
        bytes += levelBytes(desc.format, std::max(1u, desc.width >> level), std::max(1u, desc.height >> level));
    return bytes;
}

VulkanTexture::VulkanTexture(khy::VulkanDevice& device, const TextureDesc& desc, const void* pixels) : m_device(device) {
    create(desc, pixels, VK_NULL_HANDLE, nullptr);
}

VulkanTexture::VulkanTexture(khy::VulkanDevice& device, const TextureDesc& desc, const void* pixels, VkCommandBuffer record,
                             std::unique_ptr<khy::Buffer>& staging)
    : m_device(device) {
    create(desc, pixels, record, &staging);
}

void VulkanTexture::create(const TextureDesc& desc, const void* pixels, VkCommandBuffer record, std::unique_ptr<khy::Buffer>* stagingOut) {
    const VkFormat format = formatOf(desc.format);
    // Every level in one staging buffer, one copy region per level.
    std::vector<VkBufferImageCopy> regions;
    size_t offset = 0;
    for (uint32_t level = 0; level < desc.levels; ++level) {
        const uint32_t w = std::max(1u, desc.width >> level), h = std::max(1u, desc.height >> level);
        VkBufferImageCopy r{};
        r.bufferOffset = offset;
        r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
        r.imageExtent = { w, h, 1 };
        regions.push_back(r);
        offset += levelBytes(desc.format, w, h);
    }
    auto stagingBuffer = std::make_unique<khy::Buffer>(m_device, offset, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::Staging);
    khy::Buffer& staging = *stagingBuffer;
    staging.upload(pixels, offset);

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent = { desc.width, desc.height, 1 };
    imageInfo.mipLevels = desc.levels;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &imageInfo, &allocInfo, &m_image, &m_allocation, nullptr));

    // Staging buffer to image: transfer-dst, copy, shader-read. Into `record` (a frame's commands: the
    // caller keeps the staging buffer until that frame is done), or on the upload queue (task 217b:
    // no wait; it keeps the staging buffer until the GPU has copied it).
    const VkImage image = m_image;
    const VkBuffer src = staging.handle();
    auto recordCopy = [&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier toTransferDst{};
        toTransferDst.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toTransferDst.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toTransferDst.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransferDst.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransferDst.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransferDst.image = image;
        toTransferDst.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, desc.levels, 0, 1 };
        toTransferDst.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toTransferDst);
        vkCmdCopyBufferToImage(cmd, src, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
        VkImageMemoryBarrier toShaderRead = toTransferDst;
        toShaderRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toShaderRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toShaderRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toShaderRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toShaderRead);
    };
    if (record) {
        recordCopy(record);
        if (stagingOut) *stagingOut = std::move(stagingBuffer);
    } else {
        m_uploadTicket = m_device.uploads().submit(recordCopy, std::shared_ptr<khy::Buffer>(std::move(stagingBuffer)));
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = m_image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, desc.levels, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &viewInfo, nullptr, &m_view));

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = desc.nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    samplerInfo.minFilter = desc.nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = desc.blendLevels && !desc.nearest ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = desc.wrap == Wrap::Clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = samplerInfo.addressModeW =
        desc.wrap == Wrap::Repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    // 8x anisotropy is near free on any GPU with the feature; 16x adds little more.
    if (desc.anisotropic && !desc.nearest && m_device.maxSamplerAnisotropy() > 1.0f) {
        samplerInfo.anisotropyEnable = VK_TRUE;
        samplerInfo.maxAnisotropy = std::min(rhi::maxAnisotropy(), m_device.maxSamplerAnisotropy());
    }
    samplerInfo.maxLod = desc.nearest ? 0.0f : static_cast<float>(desc.levels - 1);
    VK_CHECK(vkCreateSampler(m_device.device(), &samplerInfo, nullptr, &m_sampler));
}

VulkanTexture::~VulkanTexture() {
    if (m_uploadTicket && !m_device.uploads().done(m_uploadTicket)) m_device.uploads().wait(m_uploadTicket);
    // A frame may still be drawing with it (the caller dropped it between recording and the fence): destroyed a few
    // frames later, not at once (G51 hardening, [theory] until the PC run).
    m_device.deferDestroy([dev = m_device.device(), allocator = m_device.allocator(), sampler = m_sampler, view = m_view,
                           image = m_image, allocation = m_allocation] {
        if (sampler) vkDestroySampler(dev, sampler, nullptr);
        if (view) vkDestroyImageView(dev, view, nullptr);
        if (image) vmaDestroyImage(allocator, image, allocation);
    });
}

VulkanGpuJob::VulkanGpuJob(VkDevice device, VkQueue queue, uint32_t family) : m_device(device), m_queue(queue) {
    VkCommandPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pi.queueFamilyIndex = family;
    VK_CHECK(vkCreateCommandPool(m_device, &pi, nullptr, &m_pool));
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = m_pool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = 1;
    VK_CHECK(vkAllocateCommandBuffers(m_device, &ai, &m_cmd));
    // Made signalled: the destructor waits on it, and a job never submitted
    // must not hang quitting.
    VkFenceCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    VK_CHECK(vkCreateFence(m_device, &fi, nullptr, &m_fence));
    m_list.reset(m_cmd);
}

VulkanGpuJob::~VulkanGpuJob() {
    if (m_fence) {
        vkWaitForFences(m_device, 1, &m_fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(m_device, m_fence, nullptr);
    }
    if (m_pool) vkDestroyCommandPool(m_device, m_pool, nullptr);
}

CommandList& VulkanGpuJob::begin() {
    VK_CHECK(vkResetCommandBuffer(m_cmd, 0));
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(m_cmd, &bi));
    return m_list;
}

void VulkanGpuJob::submit() {
    VK_CHECK(vkEndCommandBuffer(m_cmd));
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &m_cmd;
    VK_CHECK(vkResetFences(m_device, 1, &m_fence));
    VK_CHECK(vkQueueSubmit(m_queue, 1, &si, m_fence));
}

bool VulkanGpuJob::wait(uint64_t timeoutNs) {
    const VkResult r = vkWaitForFences(m_device, 1, &m_fence, VK_TRUE, timeoutNs);
    if (r == VK_TIMEOUT) return false;
    VK_CHECK(r);
    return true;
}

bool VulkanGpuDevice::softwareGpu() const { return m_device.isSoftwareRasterizer(); }
bool VulkanGpuDevice::multiDrawIndirect() const { return m_device.multiDrawIndirect(); }

std::string VulkanGpuDevice::name() const {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_device.physicalDevice(), &props);
    return props.deviceName;
}

double VulkanGpuDevice::usedMemoryMb() const {
    VkPhysicalDeviceMemoryProperties props{};
    vkGetPhysicalDeviceMemoryProperties(m_device.physicalDevice(), &props);
    std::vector<VmaBudget> budgets(props.memoryHeapCount);
    vmaGetHeapBudgets(m_device.allocator(), budgets.data());
    double local = 0.0;
    for (uint32_t i = 0; i < props.memoryHeapCount; ++i)
        if (props.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local += static_cast<double>(budgets[i].statistics.allocationBytes);
    return local / (1024.0 * 1024.0);
}

void VulkanGpuDevice::collectUploads() { m_device.uploads().collect(); }

void VulkanGpuDevice::savePipelineCache() { pipelinecache::save(); }

Device::PipelineStats VulkanGpuDevice::pipelineStats() const {
    const pipelinecache::Stats s = pipelinecache::stats();
    return { s.built, s.buildMs, s.loadedBytes };
}

std::unique_ptr<GpuJob> VulkanGpuDevice::createJob(Queue queue) {
    if (queue == Queue::Compute) {
        const std::optional<uint32_t> family = m_device.queueFamilies().compute;
        if (!family || m_device.computeQueue() == VK_NULL_HANDLE) return nullptr;
        return std::make_unique<VulkanGpuJob>(m_device.device(), m_device.computeQueue(), *family);
    }
    return std::make_unique<VulkanGpuJob>(m_device.device(), m_device.graphicsQueue(), m_device.queueFamilies().graphicsFamily());
}

} // namespace khy::rhi
