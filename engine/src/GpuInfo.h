// GpuInfo.h: the render backend adds the GPU's lines to a system report
// (name, type, driver, API version, PCI id, memory). `gpu` is the backend's
// own adapter handle (Vulkan: VkPhysicalDevice). Used by collectSystemInfo.
#pragma once

#include "kke/BenchmarkReport.h"

#include <vector>

namespace kke {

void appendGpuInfo(std::vector<BenchmarkReport::KeyValue>& info, void* gpu);

} // namespace kke
