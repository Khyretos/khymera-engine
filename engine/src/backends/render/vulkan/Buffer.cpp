#include "Buffer.h"
#include "UploadQueue.h"
#include "VulkanDevice.h"
#include "VulkanCheck.h"

#include <cstring>
#include <memory>

namespace kke {

Buffer::Buffer(VulkanDevice& device, VkDeviceSize size, VkBufferUsageFlags usage, BufferMemory memory)
    : m_device(device), m_size(size) {
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocInfo{};
    switch (memory) {
    case BufferMemory::Device:
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        break;
    case BufferMemory::Staging:
    case BufferMemory::Upload:
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        allocInfo.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT | VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
        break;
    case BufferMemory::Readback:
        // Random access so integrated GPUs give cached host memory.
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
        break;
    }

    VK_CHECK(vmaCreateBuffer(device.allocator(), &bufferInfo, &allocInfo, &m_buffer, &m_allocation, nullptr));
}

// A buffer freed before its copy ran (made and dropped within a frame): wait
// for that upload alone, so the copy never writes freed memory.
void Buffer::waitForUpload() {
    if (!m_uploadTicket) return;
    UploadQueue& q = m_device.uploads();
    if (!q.done(m_uploadTicket)) q.wait(m_uploadTicket);
    m_uploadTicket = 0;
}

Buffer::~Buffer() {
    waitForUpload();
    if (m_buffer) {
        vmaDestroyBuffer(m_device.allocator(), m_buffer, m_allocation);
    }
}

Buffer::Buffer(Buffer&& other) noexcept
    : m_device(other.m_device), m_buffer(other.m_buffer), m_allocation(other.m_allocation), m_size(other.m_size), m_uploadTicket(other.m_uploadTicket) {
    other.m_buffer = VK_NULL_HANDLE;
    other.m_allocation = VK_NULL_HANDLE;
    other.m_uploadTicket = 0;
}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this != &other) {
        waitForUpload();
        if (m_buffer) {
            vmaDestroyBuffer(m_device.allocator(), m_buffer, m_allocation);
        }
        m_buffer = other.m_buffer;
        m_allocation = other.m_allocation;
        m_size = other.m_size;
        m_uploadTicket = other.m_uploadTicket;
        other.m_buffer = VK_NULL_HANDLE;
        other.m_allocation = VK_NULL_HANDLE;
        other.m_uploadTicket = 0;
    }
    return *this;
}

void Buffer::upload(const void* data, VkDeviceSize size) {
    void* mapped = nullptr;
    VK_CHECK(vmaMapMemory(m_device.allocator(), m_allocation, &mapped));
    std::memcpy(mapped, data, static_cast<size_t>(size));
    // Non-coherent memory needs the write made visible to the GPU.
    VK_CHECK(vmaFlushAllocation(m_device.allocator(), m_allocation, 0, size));
    vmaUnmapMemory(m_device.allocator(), m_allocation);
}

void Buffer::uploadAt(VkDeviceSize offset, const void* data, VkDeviceSize size) {
    void* mapped = nullptr;
    VK_CHECK(vmaMapMemory(m_device.allocator(), m_allocation, &mapped));
    std::memcpy(static_cast<char*>(mapped) + offset, data, static_cast<size_t>(size));
    VK_CHECK(vmaFlushAllocation(m_device.allocator(), m_allocation, offset, size));
    vmaUnmapMemory(m_device.allocator(), m_allocation);
}

VkDeviceAddress Buffer::deviceAddress() const {
    VkBufferDeviceAddressInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
    info.buffer = m_buffer;
    return vkGetBufferDeviceAddress(m_device.device(), &info);
}

void Buffer::download(void* out, VkDeviceSize size) const {
    void* mapped = nullptr;
    VK_CHECK(vmaMapMemory(m_device.allocator(), m_allocation, &mapped));
    // Non-coherent memory needs the CPU's view refreshed first.
    VK_CHECK(vmaInvalidateAllocation(m_device.allocator(), m_allocation, 0, size));
    std::memcpy(out, mapped, static_cast<size_t>(size));
    vmaUnmapMemory(m_device.allocator(), m_allocation);
}

void Buffer::downloadAt(VkDeviceSize offset, void* out, VkDeviceSize size) const {
    void* mapped = nullptr;
    VK_CHECK(vmaMapMemory(m_device.allocator(), m_allocation, &mapped));
    VK_CHECK(vmaInvalidateAllocation(m_device.allocator(), m_allocation, offset, size));
    std::memcpy(out, static_cast<const char*>(mapped) + offset, static_cast<size_t>(size));
    vmaUnmapMemory(m_device.allocator(), m_allocation);
}

const void* Buffer::mapRead(VkDeviceSize size) const {
    void* mapped = nullptr;
    VK_CHECK(vmaMapMemory(m_device.allocator(), m_allocation, &mapped));
    VK_CHECK(vmaInvalidateAllocation(m_device.allocator(), m_allocation, 0, size));
    return mapped;
}

void Buffer::unmapRead() const { vmaUnmapMemory(m_device.allocator(), m_allocation); }

Buffer Buffer::createDeviceLocal(VulkanDevice& device, const void* data, VkDeviceSize size, VkBufferUsageFlags usage, std::source_location /*where*/) {
    auto staging = std::make_shared<Buffer>(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::Staging);
    staging->upload(data, size);

    Buffer deviceLocal(device, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device);
    const VkBuffer src = staging->handle(), dst = deviceLocal.handle();
    // No queue waits (task 217b): before, two waits for the whole queue per buffer stalled every
    // streamed frame. The upload queue orders the copy after earlier work and before later work
    // on the GPU, and keeps the staging buffer until the copy is done.
    deviceLocal.m_uploadTicket = device.uploads().submit(
        [&](VkCommandBuffer cmd) {
            VkBufferCopy copyRegion{};
            copyRegion.size = size;
            vkCmdCopyBuffer(cmd, src, dst, 1, &copyRegion);
        },
        staging);
    return deviceLocal;
}

} // namespace kke
