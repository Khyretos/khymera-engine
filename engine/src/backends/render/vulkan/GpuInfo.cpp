// GpuInfo.cpp: the GPU lines of collectSystemInfo, read from Vulkan.
#include "GpuInfo.h"

#include <volk.h>

#include <cstdio>
#include <string>

namespace kke {

namespace {

std::string versionString(uint32_t v) {
    return std::to_string(VK_API_VERSION_MAJOR(v)) + "." + std::to_string(VK_API_VERSION_MINOR(v)) + "." + std::to_string(VK_API_VERSION_PATCH(v));
}

} // namespace

void appendGpuInfo(std::vector<BenchmarkReport::KeyValue>& info, void* gpu) {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(static_cast<VkPhysicalDevice>(gpu), &props);
    const char* type = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? "discrete"
                     : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? "integrated"
                     : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? "cpu (software)"
                     : props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? "virtual" : "other";
    info.emplace_back("gpu", props.deviceName);
    info.emplace_back("gpu_type", type);
    info.emplace_back("gpu_driver_version", std::to_string(props.driverVersion));
    info.emplace_back("vulkan_api_version", versionString(props.apiVersion));
    char ids[32];
    std::snprintf(ids, sizeof(ids), "%04x:%04x", props.vendorID, props.deviceID);
    info.emplace_back("gpu_pci_id", ids);
    // The driver's own name and version string ("NVIDIA 560.35.03",
    // "Mesa 24.2.8"): driverVersion alone is vendor-encoded.
    if (props.apiVersion >= VK_API_VERSION_1_2 && vkGetPhysicalDeviceProperties2) {
        VkPhysicalDeviceDriverProperties driver{};
        driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 props2{};
        props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        props2.pNext = &driver;
        vkGetPhysicalDeviceProperties2(static_cast<VkPhysicalDevice>(gpu), &props2);
        info.emplace_back("gpu_driver", std::string(driver.driverName) + " " + driver.driverInfo);
    }
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(static_cast<VkPhysicalDevice>(gpu), &mem);
    VkDeviceSize local = 0;
    for (uint32_t i = 0; i < mem.memoryHeapCount; ++i)
        if (mem.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) local += mem.memoryHeaps[i].size;
    info.emplace_back("gpu_memory_mb", std::to_string(local / (VkDeviceSize{1024} * 1024)));
}

} // namespace kke
