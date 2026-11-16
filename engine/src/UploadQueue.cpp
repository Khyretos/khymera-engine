#include "kke/UploadQueue.h"

#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <chrono>
#include <cstdint>
#include <limits>
#include <utility>

namespace kke {

UploadQueue::UploadQueue(VulkanDevice& device) : m_device(device) {
    VkCommandPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    info.queueFamilyIndex = device.queueFamilies().graphicsFamily();
    VK_CHECK(vkCreateCommandPool(device.device(), &info, nullptr, &m_pool));
}

UploadQueue::~UploadQueue() {
    waitAll();
    for (VkFence f : m_freeFences) vkDestroyFence(m_device.device(), f, nullptr);
    if (m_pool) vkDestroyCommandPool(m_device.device(), m_pool, nullptr);
}

void UploadQueue::release(Entry& e) {
    vkFreeCommandBuffers(m_device.device(), m_pool, 1, &e.cmd);
    VK_CHECK(vkResetFences(m_device.device(), 1, &e.fence));
    m_freeFences.push_back(e.fence);
    e.keep.reset();
}

void UploadQueue::collectLocked() {
    // The queue finishes them in order: stop at the first one still running.
    while (!m_pending.empty()) {
        Entry& e = m_pending.front();
        if (vkGetFenceStatus(m_device.device(), e.fence) != VK_SUCCESS) break;
        m_ledger.finished(e.ticket);
        release(e);
        m_pending.pop_front();
    }
}

uint64_t UploadQueue::submit(const std::function<void(VkCommandBuffer)>& record, std::shared_ptr<void> keepAlive) {
    std::lock_guard<std::mutex> lock(m_mutex);
    collectLocked();
    Entry e;
    e.keep = std::move(keepAlive);
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandPool = m_pool;
    ai.commandBufferCount = 1;
    VK_CHECK(vkAllocateCommandBuffers(m_device.device(), &ai, &e.cmd));
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(e.cmd, &bi));
    // Opening barrier: the copy runs after all earlier work on the queue (on the GPU; the CPU
    // goes on). Write-after-read needs only this execution order, no access masks.
    vkCmdPipelineBarrier(e.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 0, nullptr);
    record(e.cmd);
    // Closing barrier: the copies' writes are visible to everything later on the queue.
    VkMemoryBarrier after{};
    after.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    after.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    after.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(e.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &after, 0, nullptr, 0, nullptr);
    VK_CHECK(vkEndCommandBuffer(e.cmd));
    if (!m_freeFences.empty()) {
        e.fence = m_freeFences.back();
        m_freeFences.pop_back();
    } else {
        VkFenceCreateInfo fi{};
        fi.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VK_CHECK(vkCreateFence(m_device.device(), &fi, nullptr, &e.fence));
    }
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &e.cmd;
    VK_CHECK(vkQueueSubmit(m_device.graphicsQueue(), 1, &si, e.fence));
    e.ticket = m_ledger.issue();
    const uint64_t ticket = e.ticket;
    m_pending.push_back(std::move(e));
    return ticket;
}

bool UploadQueue::done(uint64_t ticket) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_ledger.done(ticket)) return true;
    collectLocked();
    return m_ledger.done(ticket);
}

void UploadQueue::wait(uint64_t ticket) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_ledger.done(ticket)) return;
    const auto start = std::chrono::steady_clock::now();
    for (Entry& e : m_pending) {
        if (e.ticket < ticket) continue;
        if (e.ticket == ticket) VK_CHECK(vkWaitForFences(m_device.device(), 1, &e.fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));
        break;
    }
    ++m_waited;
    m_waitedMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    collectLocked();
}

void UploadQueue::waitAll() {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (Entry& e : m_pending) {
        VK_CHECK(vkWaitForFences(m_device.device(), 1, &e.fence, VK_TRUE, std::numeric_limits<uint64_t>::max()));
        m_ledger.finished(e.ticket);
        release(e);
    }
    m_pending.clear();
}

void UploadQueue::collect() {
    std::lock_guard<std::mutex> lock(m_mutex);
    collectLocked();
}

UploadQueue::Stats UploadQueue::stats() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return { m_ledger.issued(), m_ledger.inFlight(), m_waited, m_waitedMs };
}

} // namespace kke
