#pragma once

// Pipelines kept on disk between runs (docs/OPTIMIZATION.md #57). Building a
// Vulkan pipeline compiles its shaders for this GPU; a game the size of an
// MMO or a tactical shooter has thousands, and building them is the stutter
// a player sees the first time an effect, a weapon or a material shows up.
// Most desktop drivers keep their own cache, but not all of them, it is
// thrown away with every driver update, and phones mostly have none. So the
// engine keeps its own: one VkPipelineCache for the device, read at start
// from <user cache>/khymera-engine/pipelines and written back after loading and
// at exit.
//
// Every pipeline in the engine goes through createGraphics / createCompute
// below, which pass the cache and count how long building took (the log
// line after loading, and the benchmark's events).
//
// KHY_PIPELINE_CACHE=0 turns it off; KHY_PIPELINE_CACHE=<dir> puts it there.
//
// Safe from several threads: Vulkan locks a pipeline cache itself.

#include <volk.h>

#include <cstdint>
#include <string>
#include <vector>

namespace khy::pipelinecache {

// The folder ("" when off).
std::string folder();
// The file for this GPU and driver ("" when off). Each GPU and driver
// version keeps its own file, so switching between two GPUs keeps both.
std::string pathFor(const VkPhysicalDeviceProperties& gpu);

// Makes the device's cache, filled from disk when the file is there and
// was written by this GPU and driver. One device at a time: a second
// device builds without a cache.
void open(VkPhysicalDevice gpu, VkDevice device);
// Writes it to disk when pipelines were added since the last save.
void save();
// save(), then destroys it. Before the device is destroyed.
void close(VkDevice device);
// The cache for `device`, VK_NULL_HANDLE when there is none.
VkPipelineCache handle(VkDevice device);

// Variable-rate shading (ENG-F06): when on (khy::VulkanDevice sets it at
// start), createGraphics gives every graphics pipeline the shading rate of
// the pass's shading-rate image (VkPipelineFragmentShadingRateStateCreateInfoKHR,
// pipeline rate 1x1, attachment rate REPLACE). In a pass without that image
// the rate stays 1x1. A pipeline that brings its own such struct keeps it.
void setShadingRateImage(bool on);
bool shadingRateImage();

// vkCreate*Pipelines for one pipeline, through the cache.
VkResult createGraphics(VkDevice device, const VkGraphicsPipelineCreateInfo* info, VkPipeline* pipeline);
VkResult createCompute(VkDevice device, const VkComputePipelineCreateInfo* info, VkPipeline* pipeline);

// Counts of pipelines built and found in the cache.
struct Stats {
    uint32_t built = 0;       // pipelines created since open()
    double buildMs = 0.0;     // time inside vkCreate*Pipelines, all threads together
    size_t loadedBytes = 0;   // cache data read at open()
};
// The counts.
Stats stats();

// The file's bytes: our header, then the driver's data. Exposed for tests.
// wrap() adds the header; unwrap() gives the driver's data back when the
// header is ours, the data is whole and the driver's own header names
// `gpu` (vendor, device and pipeline cache UUID), else nothing.
std::vector<uint8_t> wrap(const std::vector<uint8_t>& driverData);
std::vector<uint8_t> unwrap(const std::vector<uint8_t>& file, const VkPhysicalDeviceProperties& gpu);

} // namespace khy::pipelinecache
