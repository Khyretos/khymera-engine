#pragma once

#include "kke/QueueWait.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <source_location>

namespace kke {

// Records `record` into a one-time command buffer on the graphics queue and
// waits for it, and for whatever was on the queue before (load time, or a
// rare rebuild: never every frame). The waits are counted under the
// caller's file and line (kke/QueueWait.h).
template <typename F>
void submitNow(VulkanDevice& device, F&& record, std::source_location where = std::source_location::current()) {
    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandPool = device.commandPool();
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    VK_CHECK(vkAllocateCommandBuffers(device.device(), &ai, &cmd));
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &bi));
    record(cmd);
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_CHECK(waitQueueIdle(device.graphicsQueue(), where));
    VK_CHECK(vkQueueSubmit(device.graphicsQueue(), 1, &si, VK_NULL_HANDLE));
    VK_CHECK(waitQueueIdle(device.graphicsQueue(), where));
    vkFreeCommandBuffers(device.device(), device.commandPool(), 1, &cmd);
}

} // namespace kke
