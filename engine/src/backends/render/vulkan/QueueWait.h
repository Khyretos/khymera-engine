#pragma once

#include <volk.h>

#include "QueueWaits.h"

#include <cstdint>
#include <source_location>
#include <string>
#include <vector>

namespace kke {

// vkQueueWaitIdle, timed and counted (queuewait::note). `where` defaults to the caller.
VkResult waitQueueIdle(VkQueue queue, std::source_location where = std::source_location::current());
// vkDeviceWaitIdle, the same: every queue's work, waited for on the CPU.
VkResult waitDeviceIdle(VkDevice device, std::source_location where = std::source_location::current());

} // namespace kke
